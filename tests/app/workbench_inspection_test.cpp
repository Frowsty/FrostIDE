// SPDX-License-Identifier: Apache-2.0
//
// CPP-10 application integration: Inspect Code runs the pinned clang-tidy against the current
// module, publishes only its reported findings to the dedicated Problems source, and exports valid
// SARIF on explicit request. This real-tool journey runs off the GUI thread; no result is seeded.

#include "frost/io/path.hpp"
#include "frost/io/process.hpp"
#include "frost/io/scripted_process_launcher.hpp"
#include "frost/lang/clangd.hpp"
#include "frost/lang/compile_commands.hpp"
#include "frost/lang/inspection.hpp"
#include "frost/lang/uri.hpp"
#include "frost/rpc/json.hpp"
#include "frost/settings/keys.hpp"
#include "frost/ui/shell/notifications.hpp"
#include "frost/ui/toolwindows/problems.hpp"
#include "frost/ui/toolwindows/trust_dialog.hpp"

#include "clang/pinned_compiler_arguments.hpp"
#include "support/crash_dialogs.hpp"
#include "trusted_project_launcher.hpp"
#include "workbench_rig.hpp"
#include <QPushButton>
#include <QThread>

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace {

namespace fio = frost::io;
namespace fl = frost::lang;
using frost::app::test::waitFor;
using frost::app::test::WorkbenchRig;
using frost::app::test::WorkDir;
using namespace std::chrono_literals;

TEST(WorkbenchInspection, DelayedToolLaunchRequiresTheOriginalTrustAdmission) {
    WorkDir dir("cpp10-trust-admission");
    WorkbenchRig rig(dir);
    ASSERT_TRUE(rig.trust->trust(dir.path()).has_value());
    frost::io::ScriptedProcessLauncher launcher;
    const auto admission = rig.trust->snapshot(dir.path());
    frost::app::TrustedProjectLauncher admitted(launcher, *rig.trust, dir.path(), admission.revision);
    frost::io::ProcessSpec spec;
    spec.executable = dir.join("clang-tidy");
    launcher.expect(frost::io::ScriptedProcess{.expectExecutable = spec.executable});
    {
        auto child = admitted.launch(spec);
        ASSERT_TRUE(child.has_value()) << child.error().describe();
    }
    ASSERT_EQ(launcher.launches().size(), 1u);

    ASSERT_TRUE(rig.trust->untrust(dir.path()).has_value());
    auto revoked = admitted.launch(spec);
    ASSERT_FALSE(revoked.has_value());
    EXPECT_EQ(revoked.error().code(), frost::ErrorCode::Untrusted);
    ASSERT_TRUE(rig.trust->trust(dir.path()).has_value());
    auto regranted = admitted.launch(spec);
    ASSERT_FALSE(regranted.has_value());
    EXPECT_EQ(regranted.error().code(), frost::ErrorCode::Untrusted);
    EXPECT_EQ(launcher.launches().size(), 1u) << "neither stale admission reached the underlying launcher";

    std::stop_source stop;
    frost::app::TrustedProjectLauncher cancelled(launcher, *rig.trust, dir.path(),
                                                 rig.trust->snapshot(dir.path()).revision, stop.get_token());
    stop.request_stop();
    auto stopped = cancelled.launch(spec);
    ASSERT_FALSE(stopped.has_value());
    EXPECT_EQ(stopped.error().code(), frost::ErrorCode::Cancelled);
    EXPECT_EQ(launcher.launches().size(), 1u);
}

TEST(WorkbenchInspection, InspectCppModulePublishesRealClangTidyFindingsAndExportsSarif) {
    frost::test::disableCrashDialogs();
    fio::IFileSystem& fs = fio::realFileSystem();
    fio::IProcessLauncher& launcher = fio::realProcessLauncher();
    auto tidy = fl::findClangTidy(fs, launcher);
    ASSERT_TRUE(tidy.has_value()) << tidy.error().describe();
    ASSERT_TRUE(fio::isAbsolutePath(tidy->path));

    WorkDir dir("cpp10-workbench-inspection");
    dir.write(".clang-tidy", "Checks: '-*,modernize-use-nullptr,modernize-use-using'\n"
                             "WarningsAsErrors: ''\n");
    constexpr std::string_view source = "typedef int LegacyInt;\n"
                                        "int* makeNull() {\n"
                                        "    int* value = 0;\n"
                                        "    return value;\n"
                                        "}\n";
    dir.write("src/sample.cpp", source);
    const std::string sourcePath = dir.join("src/sample.cpp");
    const std::vector<fl::CompileCommand> compileCommands = {fl::CompileCommand{
        .directory = dir.path(), .file = sourcePath, .arguments = {"clang++", "-std=c++20", "-c", sourcePath}}};
    ASSERT_TRUE(fl::writeCompileCommands(fs, dir.join("build"), compileCommands).has_value());

    WorkbenchRig rig(dir);
    ASSERT_TRUE(rig.trust->trust(dir.path()).has_value());
    ASSERT_TRUE(
        rig.settings->set(frost::settings::Scope::Application, frost::settings::key::toolsClangTidyPath, tidy->path)
            .has_value());
    rig.show();
    ASSERT_TRUE(rig.workbench->openPath(dir.path()).has_value());
    ASSERT_TRUE(rig.workbench->openPath(sourcePath).has_value());
    ASSERT_NE(rig.view(), nullptr);

    const auto action = rig.workbench->registry().find("code.inspectCpp");
    ASSERT_TRUE(action.has_value());
    EXPECT_TRUE(rig.workbench->registry().info(*action).hasHandler);

    EXPECT_EQ(rig.workbench->registry().tryInvoke(*action, {}), frost::input::InvokeResult::Ran);

    ASSERT_NE(rig.workbench->problems(), nullptr);
    ASSERT_TRUE(waitFor(
        [&] {
            const auto& problems = rig.workbench->problems()->model()->problems();
            return std::ranges::count(problems, frost::ui::DiagnosticSource::Inspection, &frost::ui::Problem::source) >=
                   2;
        },
        120s));
    const auto& rows = rig.workbench->problems()->model()->problems();
    std::vector<const frost::ui::Problem*> inspectionRows;
    for (const frost::ui::Problem& problem : rows)
        if (problem.source == frost::ui::DiagnosticSource::Inspection)
            inspectionRows.push_back(&problem);
    EXPECT_TRUE(std::ranges::any_of(inspectionRows, [](const frost::ui::Problem* row) {
        return row->diagnostic.diagnostic.code == "modernize-use-nullptr" && row->diagnostic.diagnostic.line == 3;
    }));
    EXPECT_TRUE(std::ranges::any_of(inspectionRows, [](const frost::ui::Problem* row) {
        return row->diagnostic.diagnostic.code == "modernize-use-using" && row->diagnostic.diagnostic.line == 1;
    }));

    const std::string sarifPath = dir.join("inspection.sarif");
    ASSERT_TRUE(rig.workbench->exportCppInspectionSarif(sarifPath).has_value());
    auto bytes = fs.readFile(sarifPath);
    ASSERT_TRUE(bytes.has_value());
    auto sarif = frost::rpc::parseJson(*bytes);
    ASSERT_TRUE(sarif.has_value());
    EXPECT_TRUE(fl::validateSarifSchema(*sarif).has_value());

    ASSERT_TRUE(rig.trust->untrust(dir.path()).has_value());
    EXPECT_FALSE(rig.workbench->exportCppInspectionSarif(dir.join("revoked.sarif")).has_value());
    ASSERT_TRUE(rig.trust->trust(dir.path()).has_value());
    EXPECT_FALSE(rig.workbench->exportCppInspectionSarif(dir.join("regranted.sarif")).has_value())
        << "a later trust grant does not revive an earlier inspection report";
    ASSERT_TRUE(waitFor([&] {
        const auto& problems = rig.workbench->problems()->model()->problems();
        return std::ranges::none_of(
            problems, [](const auto& row) { return row.source == frost::ui::DiagnosticSource::Inspection; });
    }));
}

TEST(WorkbenchInspection, NativeAnalyzerPublishesActualCfgFindingsAndRefusesStaleExport) {
    frost::test::disableCrashDialogs();
    WorkDir dir("r13-native-problems");
    auto& fs = fio::realFileSystem();
    constexpr auto headerBytes = "inline constexpr int guard=0;\n";
#ifdef _WIN32
    dir.write("guard.hpp", headerBytes);
#else
    dir.write("first.hpp", headerBytes);
    dir.write("second.hpp", headerBytes);
    std::filesystem::create_symlink("first.hpp", dir.join("guard.hpp"));
#endif
    dir.write("sample.cpp", "#include \"guard.hpp\"\nint f(){int* p=nullptr;return *p;}\n");
    const auto source = dir.join("sample.cpp");
    const auto compiler = fio::normalizePath(FROST_TEST_CXX_COMPILER).value();
    std::vector<std::string> args = {compiler};
#ifdef _WIN32
    args.insert(args.end(), {"/std:c++20", "/c", source});
#else
    args.insert(args.end(), {"-std=c++20", "-c", source});
#endif
    frost::test::appendPinnedCompilerArguments(args);
    ASSERT_TRUE(
        fl::writeCompileCommands(fs, dir.join("build"), std::vector<fl::CompileCommand>{{dir.path(), source, args}}));
    frost::app::test::RigOptions options;
    options.workbench.clangd = true;
    options.workbench.clangdJobs = 1;
    WorkbenchRig rig(dir, options);
    ASSERT_TRUE(rig.trust->trust(dir.path()));
    ASSERT_TRUE(
        rig.settings->set(frost::settings::Scope::Application, frost::settings::key::cppAnalyzerEnabled, false));
    ASSERT_TRUE(rig.settings->set(frost::settings::Scope::Application, frost::settings::key::analysisPowerSave, true));
    rig.show();
    ASSERT_TRUE(rig.workbench->openPath(dir.path()));
    ASSERT_TRUE(rig.workbench->openPath(source));
    ASSERT_TRUE(waitFor(
        [&] { return rig.workbench->clangd() && rig.workbench->clangd()->compileCommands().has_value(); }, 60s));
    // Apply the settings queued by project opening before invoking the UI action.
    QCoreApplication::sendPostedEvents(rig.workbench.get(), QEvent::MetaCall);
    const auto action = rig.workbench->registry().find("code.inspectNativeCpp");
    ASSERT_TRUE(action);
    EXPECT_EQ(rig.workbench->registry().tryInvoke(*action, {}), frost::input::InvokeResult::Ran);
    const auto outcome = [&]() -> std::optional<QString> {
        for (const auto& entry : rig.window->notifications().log())
            if (entry.notification.title == QStringLiteral("Native C++ analysis unavailable") ||
                entry.notification.title == QStringLiteral("Native C++ analysis"))
                return entry.notification.text;
        return {};
    };
    const auto hasFinding = [&] {
        const auto& rows = rig.workbench->problems()->model()->problems();
        return std::ranges::any_of(rows, [](const auto& row) {
            return row.source == frost::ui::DiagnosticSource::Inspection &&
                   row.diagnostic.diagnostic.code == "frost-null-dereference";
        });
    };
    ASSERT_TRUE(waitFor([&] { return hasFinding() || outcome().has_value(); }, 120s));
    ASSERT_TRUE(hasFinding()) << outcome().value_or(QString()).toStdString();
    const auto report = dir.join("native.sarif");
    const auto exported = rig.workbench->exportCppInspectionSarif(report);
    ASSERT_TRUE(exported) << exported.error().describe();
    auto bytes = fs.readFile(report);
    ASSERT_TRUE(bytes);
    auto json = frost::rpc::parseJson(*bytes);
    ASSERT_TRUE(json);
    ASSERT_TRUE(fl::validateSarifSchema(*json));
    ASSERT_TRUE(rig.settings->set(frost::settings::Scope::Application, frost::settings::key::cppAnalyzerRules,
                                  frost::settings::StringList{"frost-null-dereference=off"}));
    const auto changedRules = rig.workbench->exportCppInspectionSarif(dir.join("changed-rules.sarif"));
    ASSERT_FALSE(changedRules);
    EXPECT_EQ(changedRules.error().code(), frost::ErrorCode::Busy);
    ASSERT_TRUE(rig.settings->set(frost::settings::Scope::Application, frost::settings::key::cppAnalyzerRules,
                                  frost::settings::StringList{}));
    ASSERT_TRUE(rig.workbench->exportCppInspectionSarif(report));
#ifdef _WIN32
    dir.write("guard.hpp", "inline constexpr int guard=1;\n");
#else
    ASSERT_TRUE(std::filesystem::remove(dir.join("guard.hpp")));
    std::filesystem::create_symlink("second.hpp", dir.join("guard.hpp"));
#endif
    const auto stale = rig.workbench->exportCppInspectionSarif(dir.join("stale.sarif"));
    ASSERT_FALSE(stale);
    EXPECT_EQ(stale.error().code(), frost::ErrorCode::Busy);
}

TEST(WorkbenchInspection, UntrustedProjectCannotStartCppInspection) {
    WorkDir dir("cpp10-workbench-untrusted");
    const std::string sourcePath = dir.join("sample.cpp");
    dir.write("sample.cpp", "int main() { return 0; }\n");
    frost::io::ScriptedProcessLauncher launcher;
    frost::app::test::RigOptions options;
    options.launcher = &launcher;
    WorkbenchRig rig(dir, options);
    ASSERT_TRUE(rig.workbench->openPath(dir.path()).has_value());
    ASSERT_TRUE(rig.workbench->openPath(sourcePath).has_value());
    auto* trust = rig.window->findChild<frost::ui::TrustDialog*>(QStringLiteral("trustDialog"));
    ASSERT_NE(trust, nullptr);
    EXPECT_TRUE(trust->isVisible());
    EXPECT_EQ(trust->purpose(), frost::ui::TrustPurpose::ProjectOpen);
    EXPECT_FALSE(rig.trust->isTrusted(dir.path()));

    // The menu action uses the same project trust prompt as opening/building. It must not spawn
    // clang-tidy while the user has not granted trust, and cancelling the prompt keeps the project
    // untrusted.
    const auto action = rig.workbench->registry().find("code.inspectCpp");
    ASSERT_TRUE(action.has_value());
    EXPECT_EQ(rig.workbench->registry().tryInvoke(*action, {}), frost::input::InvokeResult::Ran);
    EXPECT_TRUE(launcher.launches().empty());
    trust->cancelButton()->click();
    QApplication::processEvents();
    EXPECT_FALSE(rig.trust->isTrusted(dir.path()));

    std::optional<frost::Error> failure;
    rig.workbench->inspectCppCodeAsync(dir.path(), [&](frost::Result<fl::InspectionReport> result) {
        if (!result)
            failure = result.error();
        else
            ADD_FAILURE() << "untrusted project inspection unexpectedly ran clang-tidy";
    });
    ASSERT_TRUE(failure.has_value());
    EXPECT_EQ(failure->code(), frost::ErrorCode::Untrusted);
    EXPECT_TRUE(launcher.launches().empty());
}

TEST(WorkbenchInspection, SwitchingProjectsCancelsAnInspectionWaitingForResources) {
    frost::test::disableCrashDialogs();
    fio::IFileSystem& fs = fio::realFileSystem();
    WorkDir dir("cpp10-workbench-cancel");
    WorkDir next("cpp10-workbench-next");
    const std::string sourcePath = dir.join("sample.cpp");
    const std::string tidyPath = dir.join("clang-tidy.exe");
    dir.write("sample.cpp", "int main() { return 0; }\n");
    dir.write("clang-tidy.exe", "scripted process path\n");
    const std::vector<fl::CompileCommand> compileCommands = {fl::CompileCommand{
        .directory = dir.path(), .file = sourcePath, .arguments = {"clang++", "-std=c++20", "-c", sourcePath}}};
    ASSERT_TRUE(fl::writeCompileCommands(fs, dir.join("build"), compileCommands).has_value());

    frost::io::ScriptedProcessLauncher launcher;
    launcher.expect(frost::io::ScriptedProcess{.expectExecutable = tidyPath, .stdoutBytes = "LLVM version 23.1.4\n"});
    frost::app::test::RigOptions options;
    options.launcher = &launcher;
    WorkbenchRig rig(dir, options);
    ASSERT_TRUE(rig.trust->trust(dir.path()).has_value());
    ASSERT_TRUE(rig.trust->trust(next.path()).has_value());
    ASSERT_TRUE(
        rig.settings->set(frost::settings::Scope::Application, frost::settings::key::toolsClangTidyPath, tidyPath)
            .has_value());
    ASSERT_TRUE(rig.workbench->openPath(dir.path()).has_value());

    ASSERT_NE(rig.workbench->resourceGovernor(), nullptr);
    const auto tidyLaunches = [&] {
        return std::ranges::count_if(launcher.launches(),
                                     [&](const auto& launch) { return launch.spec.executable == tidyPath; });
    };
    bool completionCalled = false;
    {
        auto heldInspectionSlot =
            rig.workbench->resourceGovernor()->tryAcquireHeavyLeg(frost::sched::HeavyLegKind::Inspection);
        ASSERT_TRUE(heldInspectionSlot.has_value());
        rig.workbench->inspectCppCodeAsync(dir.path(),
                                           [&](frost::Result<fl::InspectionReport>) { completionCalled = true; });
        ASSERT_TRUE(waitFor([&] { return tidyLaunches() == 1 && launcher.pendingScripts() == 0; }));
        ASSERT_TRUE(rig.workbench->openPath(next.path()).has_value());
    }
    const QDeadlineTimer cancelDeadline(250);
    while (!cancelDeadline.hasExpired()) {
        QApplication::processEvents(QEventLoop::AllEvents, 10);
        QThread::msleep(5);
    }
    EXPECT_FALSE(completionCalled);
    EXPECT_EQ(tidyLaunches(), 1);
    EXPECT_EQ(launcher.pendingScripts(), 0u);
}

TEST(WorkbenchInspection, ExportedScopeFixPreviewRefusesStaleHeaderThenAppliesAndUndoesOneTransaction) {
    frost::test::disableCrashDialogs();
    auto& fs = fio::realFileSystem();
    auto tidy = fl::findClangTidy(fs, fio::realProcessLauncher());
    ASSERT_TRUE(tidy) << tidy.error().describe();
    WorkDir dir("ref10-exported-module-fix"), recovery("ref10-private-recovery");
    const std::string includes = "#include \"header.hpp\"\n#include \"context.hpp\"\n";
    const std::string before = includes + "int* sourcePointer = 0;\n";
    const std::string headerBefore = "inline int* headerPointer = 0;\n";
    const std::string contextBefore = "inline constexpr int version = 1;\n";
    dir.write("src/input.cpp", before);
    dir.write("src/header.hpp", headerBefore);
    dir.write("src/context.hpp", contextBefore);
    dir.write(".clang-tidy", "Checks: '-*,modernize-use-nullptr'\nWarningsAsErrors: ''\n");
    const auto source = dir.join("src/input.cpp");
    ASSERT_TRUE(fl::writeCompileCommands(
        fs, dir.join("build"),
        std::vector<fl::CompileCommand>{{dir.path(), source, {"clang++", "-std=c++20", "-c", source}}}));
    frost::app::test::RigOptions options;
    options.workbench.clangd = true;
    options.workbench.clangdJobs = 1;
    options.workbench.refactoringStateDirectory = recovery.join("transactions");
    WorkbenchRig rig(dir, options);
    ASSERT_TRUE(rig.trust->trust(dir.path()));
    ASSERT_TRUE(
        rig.settings->set(frost::settings::Scope::Application, frost::settings::key::toolsClangTidyPath, tidy->path));
    ASSERT_TRUE(rig.workbench->openPath(dir.path()));
    ASSERT_TRUE(rig.workbench->openPath(source));
    ASSERT_TRUE(waitFor(
        [&] { return rig.workbench->clangd() && rig.workbench->clangd()->compileCommands().has_value(); }, 60s));
    const auto action = rig.workbench->registry().find("code.fixInScope");
    ASSERT_TRUE(action);
    EXPECT_TRUE(rig.workbench->registry().info(*action).hasHandler);
    using Plan = frost::document::RefactoringPlan;
    using Completion = std::optional<frost::Result<Plan>>;
    auto prepare = [&] {
        auto completed = std::make_shared<Completion>();
        fl::InspectionScope scope;
        scope.kind = fl::InspectionScopeKind::Project;
        rig.workbench->prepareCppInspectionScopeFixes(
            scope, {}, {}, [completed](frost::Result<Plan> plan) { completed->emplace(std::move(plan)); });
        return completed;
    };
    auto first = prepare();
    ASSERT_TRUE(waitFor([&] { return first->has_value(); }, 120s));
    ASSERT_TRUE(first->value()) << first->value().error().describe();
    EXPECT_EQ(first->value()->disk.size(), 1U);
    EXPECT_EQ(first->value()->buffers.size(), 1U);
    EXPECT_EQ(dir.read("src/input.cpp"), before);
    EXPECT_EQ(dir.read("src/header.hpp"), headerBefore);
    dir.write("src/header.hpp", "// external change\n" + headerBefore);
    EXPECT_FALSE(rig.workbench->applyRefactoring(*first->value()));
    EXPECT_EQ(rig.view()->editor().document().text().text(), before);
    EXPECT_FALSE(rig.workbench->canUndoRefactoring());
    auto second = prepare();
    ASSERT_TRUE(waitFor([&] { return second->has_value(); }, 120s));
    ASSERT_TRUE(second->value()) << second->value().error().describe();
    dir.write("src/context.hpp", "// external dependency change\n" + contextBefore);
    const auto changedDependency = rig.workbench->applyRefactoring(*second->value());
    ASSERT_FALSE(changedDependency);
    EXPECT_EQ(changedDependency.error().code(), frost::ErrorCode::Busy);
    EXPECT_EQ(rig.view()->editor().document().text().text(), before);
    EXPECT_EQ(dir.read("src/header.hpp"), "// external change\n" + headerBefore);
    dir.write("src/context.hpp", contextBefore);
    auto applied = rig.workbench->applyRefactoring(*second->value());
    ASSERT_TRUE(applied) << applied.error().describe();
    EXPECT_EQ(applied->status, frost::document::RefactoringStatus::Applied);
    EXPECT_EQ(rig.view()->editor().document().text().text(), includes + "int* sourcePointer = nullptr;\n");
    EXPECT_EQ(dir.read("src/header.hpp"), "// external change\ninline int* headerPointer = nullptr;\n");
    auto undone = rig.workbench->undoRefactoring();
    ASSERT_TRUE(undone) << undone.error().describe();
    EXPECT_EQ(rig.view()->editor().document().text().text(), before);
    EXPECT_EQ(dir.read("src/header.hpp"), "// external change\n" + headerBefore);
}

TEST(WorkbenchInspection, NativeAnalyzerOverlaysFilterToDirtyInRootCppWithinEightMiBBudget) {
    frost::test::disableCrashDialogs();
    auto& fs = fio::realFileSystem();
    WorkDir dir("analyzer-overlay-filter");
    WorkDir externalDir("analyzer-overlay-external");
    dir.write("src/dirty.cpp", "int dirty() { return 1; }\n");
    dir.write("src/clean.cpp", "int clean() { return 2; }\n");
    dir.write("src/notes.txt", "plain text\n");
    dir.write("src/huge.cpp", "int huge() { return 3; }\n");
    externalDir.write("ext.hpp", "inline int extVal = 4;\n");

    const std::string dirtyPath = dir.join("src/dirty.cpp");
    const std::string cleanPath = dir.join("src/clean.cpp");
    const std::string notesPath = dir.join("src/notes.txt");
    const std::string hugePath = dir.join("src/huge.cpp");
    const std::string extPath = externalDir.join("ext.hpp");
    const std::string fakeAnalyzer = dir.join("fake-analyzer.exe");
    dir.write("fake-analyzer.exe", "stub");

    const auto compiler = fio::normalizePath(FROST_TEST_CXX_COMPILER).value();
    std::vector<std::string> args = {compiler};
#ifdef _WIN32
    args.insert(args.end(), {"/std:c++20", "/c", dirtyPath});
#else
    args.insert(args.end(), {"-std=c++20", "-c", dirtyPath});
#endif
    frost::test::appendPinnedCompilerArguments(args);
    ASSERT_TRUE(fl::writeCompileCommands(fs, dir.join("build"),
                                         std::vector<fl::CompileCommand>{{dir.path(), dirtyPath, args}}));

    class CapturingAnalyzerLauncher final : public fio::IProcessLauncher {
    public:
        explicit CapturingAnalyzerLauncher(std::string targetExe) : m_targetExe(std::move(targetExe)) {}
        frost::Result<std::unique_ptr<fio::IProcess>> launch(const fio::ProcessSpec& spec) override {
            if (fl::documentKey(spec.executable) == fl::documentKey(m_targetExe)) {
                struct CaptureProcess final : fio::IProcess {
                    std::shared_ptr<std::mutex> mutex;
                    std::shared_ptr<std::string> captured;
                    std::shared_ptr<std::atomic<bool>> seen;
                    fio::ProcessId pid() const noexcept override { return 9999; }
                    frost::Result<void> writeStdin(std::string_view bytes) override {
                        std::lock_guard lock(*mutex);
                        captured->append(bytes.data(), bytes.size());
                        return {};
                    }
                    void closeStdin() noexcept override {}
                    frost::Result<std::size_t> readStdout(std::span<char>) override { return std::size_t{0}; }
                    frost::Result<std::size_t> readStderr(std::span<char>) override { return std::size_t{0}; }
                    frost::Result<fio::ExitStatus> wait(std::optional<frost::IClock::Duration>) override {
                        return fio::ExitStatus{1, 0};
                    }
                    frost::Result<void> terminate() override { return {}; }
                    frost::Result<fio::ProcessResult> communicate(std::string_view stdinData,
                                                                  frost::IClock::Duration) override {
                        {
                            std::lock_guard lock(*mutex);
                            *captured = std::string(stdinData);
                        }
                        seen->store(true);
                        return fio::ProcessResult{1, 0, {}, "captured"};
                    }
                };
                auto proc = std::make_unique<CaptureProcess>();
                proc->mutex = m_mutex;
                proc->captured = m_stdin;
                proc->seen = m_seen;
                return proc;
            }
            return fio::realProcessLauncher().launch(spec);
        }
        frost::Result<std::unique_ptr<fio::IAsyncProcess>> launchAsync(const fio::ProcessSpec& spec,
                                                                       const fio::AsyncContext& context) override {
            return fio::realProcessLauncher().launchAsync(spec, context);
        }
        bool seen() const { return m_seen->load(); }
        std::string stdinBytes() const {
            std::lock_guard lock(*m_mutex);
            return *m_stdin;
        }

    private:
        std::string m_targetExe;
        std::shared_ptr<std::mutex> m_mutex = std::make_shared<std::mutex>();
        std::shared_ptr<std::string> m_stdin = std::make_shared<std::string>();
        std::shared_ptr<std::atomic<bool>> m_seen = std::make_shared<std::atomic<bool>>(false);
    };

    CapturingAnalyzerLauncher launcher(fakeAnalyzer);
    frost::app::test::RigOptions options;
    options.launcher = &launcher;
    options.workbench.clangd = true;
    options.workbench.clangdJobs = 1;
    WorkbenchRig rig(dir, options);
    ASSERT_TRUE(rig.trust->trust(dir.path()));
    ASSERT_TRUE(
        rig.settings->set(frost::settings::Scope::Application, frost::settings::key::cppAnalyzerEnabled, false));
    ASSERT_TRUE(rig.settings->set(frost::settings::Scope::Application, frost::settings::key::analysisPowerSave, true));
    ASSERT_TRUE(rig.settings->set(frost::settings::Scope::Application, frost::settings::key::toolsFrostAnalyzerPath,
                                  fakeAnalyzer));
    rig.show();
    ASSERT_TRUE(rig.workbench->openPath(dir.path()));
    ASSERT_TRUE(rig.workbench->openPath(cleanPath));
    ASSERT_TRUE(rig.workbench->openPath(notesPath));
    ASSERT_TRUE(rig.workbench->openPath(extPath));
    ASSERT_TRUE(rig.workbench->openPath(hugePath));
    ASSERT_TRUE(rig.workbench->openPath(dirtyPath));
    ASSERT_TRUE(waitFor(
        [&] { return rig.workbench->clangd() && rig.workbench->clangd()->compileCommands().has_value(); }, 60s));

    const auto makeDirty = [&](const std::string& filePath, std::string_view insertText) {
        auto* view = rig.workbench->editors().find(filePath);
        ASSERT_NE(view, nullptr) << filePath;
        ASSERT_TRUE(view->editor().pasteText(insertText));
        ASSERT_TRUE(view->document().dirty());
    };
    makeDirty(dirtyPath, "// dirty cpp\n");
    makeDirty(notesPath, "dirty txt\n");
    makeDirty(extPath, "// dirty external\n");
    makeDirty(hugePath, "// " + std::string(8U * 1024U * 1024U + 128U, 'x') + "\n");

    QCoreApplication::sendPostedEvents(rig.workbench.get(), QEvent::MetaCall);
    const auto action = rig.workbench->registry().find("code.inspectNativeCpp");
    ASSERT_TRUE(action);
    EXPECT_EQ(rig.workbench->registry().tryInvoke(*action, {}), frost::input::InvokeResult::Ran);
    ASSERT_TRUE(waitFor([&] { return launcher.seen(); }, 30s));

    const auto parsed = frost::rpc::parseJson(launcher.stdinBytes());
    ASSERT_TRUE(parsed.has_value()) << launcher.stdinBytes();
    const auto* overlays = parsed->find("overlays");
    ASSERT_NE(overlays, nullptr);
    ASSERT_TRUE(overlays->isArray());
    ASSERT_EQ(overlays->items().size(), 1U) << overlays->dump();
    EXPECT_EQ(fl::documentKey(overlays->items()[0].stringAt("path")), fl::documentKey(dirtyPath));
}

} // namespace
