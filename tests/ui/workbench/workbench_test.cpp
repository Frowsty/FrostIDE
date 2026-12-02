// SPDX-License-Identifier: Apache-2.0
//
/*
 * Functional tests of frost::ui_workbench (ADR 0042), offscreen, over a MemFs (POSIX paths on every
 * platform) and fake editors: the File System view (listing, speed search, activation, refresh from
 * a watcher batch), Find Action (finds and runs an action, shows its shortcut, greys disabled ones),
 * Go to File ("mcpp" finds main.cpp, "main.cpp:3" jumps to line 3), Search Everywhere's sections,
 * Recent Files order, back/forward and the mouse buttons, the session round trip and the last
 * project at start-up, the hot-exit restore prompt calling SaveManager::restore, the merge view's
 * per-chunk choices, the large-file guard's notification on every open path, the banners, autosave on
 * focus loss, and (Windows) case variants opening one document.
 */

#include "frost/core/clock.hpp"
#include "frost/document/autosave.hpp"
#include "frost/document/load_service.hpp"
#include "frost/document/save_manager.hpp"
#include "frost/io/file_system.hpp"
#include "frost/io/mem_fs.hpp"
#include "frost/sched/sim_executor.hpp"
#include "frost/storage/hot_exit_journal.hpp"
#include "frost/ui/nav/document_registry.hpp"
#include "frost/ui/nav/session.hpp"
#include "frost/ui/shell/editor_tabs.hpp"
#include "frost/ui/shell/notifications.hpp"
#include "frost/ui/shell/popup.hpp"
#include "frost/ui/shell/tool_window_manager.hpp"
#include "frost/ui/workbench/document_editor.hpp"
#include "frost/ui/workbench/file_system_view.hpp"
#include "frost/ui/workbench/merge_view.hpp"
#include "frost/ui/workbench/workbench.hpp"

#include "../../../src/ui/workbench/src/file_tree_filter.hpp"
#include "../../../src/ui/workbench/src/workbench_internal.hpp"
#include "shell/shell_rig.hpp"
#include "support/scratch_dir.hpp"
#include <QApplication>
#include <QKeyEvent>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMouseEvent>
#include <QObject>
#include <QPushButton>
#include <QScrollBar>
#include <QStandardItemModel>
#include <QTimer>
#include <QTreeView>
#include <gtest/gtest.h>

#include <chrono>
#include <memory>
#include <ranges>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace frost::ui::test {
namespace {

using namespace std::chrono_literals;

// A MemFs whose status() reports kMaxOpenFileBytes for the paths in `huge`, so the large-file guard
// refuses them from their status alone (nothing that large is ever allocated).
class HugeFileFs final : public io::IFileSystem {
public:
    explicit HugeFileFs(io::MemFs& inner) noexcept : m_inner(inner) {}
    ~HugeFileFs() = default;
    HugeFileFs(const HugeFileFs&) = delete ("wraps one MemFs");
    HugeFileFs& operator=(const HugeFileFs&) = delete ("wraps one MemFs");

    Result<std::string> readFile(std::string_view path) override { return m_inner.readFile(path); }
    Result<void> writeFileAtomic(std::string_view path, std::string_view data) override {
        return m_inner.writeFileAtomic(path, data);
    }
    Result<io::SafeWriteResult> safeWrite(std::string_view path, std::string_view data,
                                          const io::SafeWriteOptions& options) override {
        auto result = m_inner.safeWrite(path, data, options);
        if (result && warnOnSave)
            result->warning = Error(ErrorCode::IoError, "recovery metadata needs attention");
        return result;
    }
    Result<io::FileStatus> status(std::string_view path) override {
        auto status = m_inner.status(path);
        if (status && huge.contains(std::string(path))) {
            status->size = document::kMaxOpenFileBytes;
        }
        return status;
    }
    Result<std::vector<io::DirEntry>> listDirectory(std::string_view path) override {
        return m_inner.listDirectory(path);
    }
    Result<io::DirListing> listDirectoryWithDiagnostics(std::string_view path) override {
        return m_inner.listDirectoryWithDiagnostics(path);
    }
    Result<void> createDirectories(std::string_view path) override { return m_inner.createDirectories(path); }
    Result<void> removeFile(std::string_view path) override { return m_inner.removeFile(path); }
    Result<void> removeDirectory(std::string_view path) override { return m_inner.removeDirectory(path); }
    Result<void> rename(std::string_view from, std::string_view to) override { return m_inner.rename(from, to); }
    Result<bool> exists(std::string_view path) override { return m_inner.exists(path); }
    Result<std::string> canonicalPath(std::string_view path) override { return m_inner.canonicalPath(path); }
    Result<std::string> physicalPath(std::string_view path) override { return m_inner.physicalPath(path); }

    std::set<std::string> huge;
    bool warnOnSave = false;

private:
    io::MemFs& m_inner;
};

// One IDE instance: shell, documents and workbench over a shared file system.
struct Ide {
    Ide(io::IFileSystem& fs, ManualClock& clock, io::PathStyle style, nav::SessionStore* sessions,
        storage::HotExitJournal* journal = nullptr, document::SaveManagerOptions options = {},
        sched::IScheduler* scheduler = nullptr) {
        document::SaveManagerServices services;
        services.fs = &fs;
        services.clock = &clock;
        services.journal = journal;
        options.style = style;
        manager = std::make_unique<document::SaveManager>(services, options);
        documents = std::make_unique<nav::DocumentRegistry>(*manager, fs);
        editors = std::make_unique<DocumentEditorFactory>(rig.editors, *documents);
        ShellEnvironment environment{rig.registry, *rig.keymap, rig.settings, *editors};
        environment.followActiveLayout = false;
        window = std::make_unique<ShellWindow>(environment);
        autosave = std::make_unique<document::AutosaveController>(*manager, clock);
        WorkbenchServices workbenchServices{fs, *manager, *documents, *editors, clock};
        workbenchServices.scheduler = scheduler;
        workbenchServices.sessions = sessions;
        workbenchServices.autosave = autosave.get();
        workbench = std::make_unique<Workbench>(*window, std::move(workbenchServices));
    }
    Ide(const Ide&) = delete ("owns a window");
    Ide& operator=(const Ide&) = delete ("owns a window");
    ~Ide() {
        workbench.reset();
        window.reset();
    }

    [[nodiscard]] std::vector<std::string> tabPaths() const {
        std::vector<std::string> paths;
        for (int i = 0; i < window->tabs().count(); ++i) {
            paths.push_back(window->tabs().editor(i)->path());
        }
        return paths;
    }
    [[nodiscard]] std::string activePath() const {
        const IEditorView* editor = window->tabs().currentEditor();
        return editor != nullptr ? editor->path() : std::string();
    }
    [[nodiscard]] int notificationsTitled(const QString& part) const {
        int count = 0;
        for (const NotificationEntry& entry : window->notifications().log()) {
            count += entry.notification.title.contains(part) ? 1 : 0;
        }
        return count;
    }
    [[nodiscard]] const Notification* lastNotificationTitled(const QString& part) const {
        const auto& log = window->notifications().log();
        for (const auto& entry : std::views::reverse(log)) {
            if (entry.notification.title.contains(part)) {
                return &entry.notification;
            }
        }
        return nullptr;
    }

    ShellRig rig;
    std::unique_ptr<document::SaveManager> manager;
    std::unique_ptr<nav::DocumentRegistry> documents;
    std::unique_ptr<DocumentEditorFactory> editors;
    std::unique_ptr<ShellWindow> window;
    std::unique_ptr<document::AutosaveController> autosave;
    std::unique_ptr<Workbench> workbench;
};

// The index of the first item whose text is `text`, or -1.
int itemIndex(const ListPopup& popup, const QString& text) {
    const auto& items = popup.items();
    for (std::size_t i = 0; i < items.size(); ++i) {
        if (items[i].text == text) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

class WorkbenchTest : public ::testing::Test {
protected:
    WorkbenchTest() : memFs(clock, io::PathStyle::Posix), fs(memFs) {
        file("/proj/.gitignore", "*.log\n");
        file("/proj/src/main.cpp", "int a;\nint b;\nint c;\nint d;\n");
        file("/proj/src/util.cpp", "// util\n");
        file("/proj/README.md", "# proj\n");
        file("/proj/debug.log", "ignored\n");
        file("/proj/build/out.o", "ignored\n");
        file("/proj/.git/HEAD", "ref\n");
    }

    void file(const std::string& path, std::string_view content) {
        ASSERT_TRUE(memFs.createDirectories(path.substr(0, path.rfind('/'))).has_value()) << path;
        ASSERT_TRUE(memFs.writeFileAtomic(path, content).has_value()) << path;
    }
    // Another program changes `path`, one tick later.
    void writeExternally(const std::string& path, std::string_view content) {
        clock.advance(10ms);
        file(path, content);
    }

    Ide& ide(nav::SessionStore* sessions = nullptr, document::SaveManagerOptions options = {}) {
        m_ide = std::make_unique<Ide>(fs, clock, io::PathStyle::Posix, sessions, nullptr, options);
        return *m_ide;
    }
    void openProject(Ide& target) {
        auto opened = target.workbench->openProject("/proj");
        ASSERT_TRUE(opened.has_value()) << opened.error().describe();
    }

    static io::FileChangeBatch modified(const std::string& path) {
        io::FileChangeBatch batch;
        batch.changes.push_back(io::FileChange{io::FileChangeKind::Modified, path, {}, io::FileType::Regular});
        batch.sequence = 1;
        return batch;
    }

    static void edit(document::FileDocument& document, std::uint64_t begin, std::uint64_t end, std::string_view text) {
        auto changed =
            document.document().replace(text::ByteRange{ByteOffset{begin}, ByteOffset{end}}, text, text::EditContext{});
        ASSERT_TRUE(changed) << changed.error().describe();
        document.document().breakCoalescing();
    }

    ManualClock clock{IClock::SteadyTime{std::chrono::hours(1)}, IClock::SystemTime{std::chrono::hours(24 * 365 * 50)}};
    io::MemFs memFs;
    HugeFileFs fs;
    std::unique_ptr<Ide> m_ide;

    void TearDown() override { m_ide.reset(); }
};

TEST_F(WorkbenchTest, FileSystemViewListsSpeedSearchesOpensAndRefreshes) {
    Ide& app = ide();
    openProject(app);
    app.window->toolWindows().show(kFileSystemToolWindow, false);
    FileSystemView* view = app.workbench->fileSystemView();
    ASSERT_NE(view, nullptr);
    EXPECT_EQ(qobject_cast<QStandardItemModel*>(view->tree()->model()), nullptr);
    // .gitignore'd debug.log and the skipped .git/ are not listed, nor is anything below build/. Where
    // "/proj" is a native absolute root (POSIX) the directory roles load (UX-23): build/ is Generated,
    // listed (so it can be marked) but never descended. On Windows this POSIX-style MemFs root gets no
    // roles, so the default excludes hide build/ itself.
    const QStringList expectedNames = io::kNativePathStyle == io::PathStyle::Posix
                                          ? QStringList{"proj", "build", "src", ".gitignore", "README.md"}
                                          : QStringList{"proj", "src", ".gitignore", "README.md"};
    EXPECT_EQ(view->visibleNames(), expectedNames);
    EXPECT_FALSE(view->visibleNames().contains(QStringLiteral("out.o")));
    EXPECT_EQ(view->setSpeedSearch(QStringLiteral("util")), 1);
    EXPECT_EQ(view->selectedPath(), "/proj/src/util.cpp");
    EXPECT_EQ(view->visibleNames(), (QStringList{"proj", "src", "util.cpp"}));
    view->activateSelected();
    EXPECT_EQ(app.activePath(), "/proj/src/util.cpp");
    view->setSpeedSearch(QString());
    // A watcher batch for a new file rescans the folder.
    file("/proj/notes.txt", "new\n");
    io::FileChangeBatch batch;
    batch.changes.push_back(io::FileChange{io::FileChangeKind::Created, "/proj/notes.txt", {}, io::FileType::Regular});
    app.workbench->applyFileChanges(batch);
    EXPECT_TRUE(view->visibleNames().contains(QStringLiteral("notes.txt")));
}

TEST_F(WorkbenchTest, UnchangedWatcherScansDoNotResetProjectNavigation) {
    for (int i = 0; i < 100; ++i)
        file("/proj/file" + std::to_string(i) + ".cpp", "");
    Ide& app = ide();
    openProject(app);
    app.window->toolWindows().show(kFileSystemToolWindow, false);
    auto* view = app.workbench->fileSystemView();
    ASSERT_NE(view, nullptr);
    view->resize(320, 200);
    view->show();
    QApplication::processEvents();
    ASSERT_TRUE(view->select("/proj/src/main.cpp"));
    view->tree()->collapse(view->indexOfPath("/proj/src"));
    view->tree()->verticalScrollBar()->setValue(30);
    const int scroll = view->tree()->verticalScrollBar()->value();
    ASSERT_GT(scroll, 0);
    int resets = 0;
    QObject counterLifetime;
    QObject::connect(view->tree()->model(), &QAbstractItemModel::modelReset, &counterLifetime, [&] { ++resets; });
    for (int i = 0; i < 3; ++i) {
        writeExternally("/proj/debug.log", std::to_string(i));
        app.workbench->applyFileChanges(modified("/proj/debug.log"));
    }
    EXPECT_EQ(resets, 0);
    EXPECT_FALSE(view->tree()->isExpanded(view->indexOfPath("/proj/src")));
    EXPECT_EQ(view->tree()->verticalScrollBar()->value(), scroll);
    file("/proj/added.cpp", "");
    app.workbench->applyFileChanges({{{io::FileChangeKind::Created, "/proj/added.cpp", {}, io::FileType::Regular}}});
    EXPECT_EQ(resets, 1);
    EXPECT_TRUE(view->indexOfPath("/proj/added.cpp").isValid());
    EXPECT_FALSE(view->tree()->isExpanded(view->indexOfPath("/proj/src")));
    EXPECT_EQ(view->tree()->verticalScrollBar()->value(), scroll);
}

TEST_F(WorkbenchTest, UserCollapseOverridesPendingExpansionRestore) {
    sched::SimExecutor sim;
    auto scan = sim.spawn(sched::Lane::Background, nav::scanProject(fs, sim, "/proj")).join();
    ASSERT_TRUE(scan);
    auto files = std::make_shared<nav::ProjectFiles>("/proj");
    files->setScan(*scan);
    FileSystemView view(nullptr, &sim);
    view.setFiles(files);
    ASSERT_TRUE(view.select("/proj/src/main.cpp"));
    view.setFiles(files);
    const auto src = view.indexOfPath("/proj/src");
    view.tree()->expand(src);
    view.tree()->collapse(src);
    auto* timer = view.findChild<QTimer*>(QStringLiteral("projectFilterTimer"));
    ASSERT_NE(timer, nullptr);
    ASSERT_TRUE(QMetaObject::invokeMethod(timer, "timeout", Qt::DirectConnection));
    EXPECT_FALSE(view.tree()->isExpanded(src));
}

TEST_F(WorkbenchTest, UserNavigationOverridesPendingScrollRestore) {
    for (int i = 0; i < 150; ++i)
        file("/proj/d" + std::to_string(i) + "/leaf", "");
    sched::SimExecutor sim;
    auto scan = sim.spawn(sched::Lane::Background, nav::scanProject(fs, sim, "/proj")).join();
    ASSERT_TRUE(scan);
    auto files = std::make_shared<nav::ProjectFiles>("/proj");
    files->setScan(*scan);
    FileSystemView view(nullptr, &sim);
    view.resize(320, 200);
    view.setFiles(files);
    view.show();
    QApplication::processEvents();
    auto* timer = view.findChild<QTimer*>(QStringLiteral("projectFilterTimer"));
    ASSERT_NE(timer, nullptr);
    auto* scroll = view.tree()->verticalScrollBar();
    for (bool explicitSelection : {true, false}) {
        for (int i = 0; i < 150; ++i)
            ASSERT_TRUE(view.select("/proj/d" + std::to_string(i) + "/leaf"));
        scroll->setValue(100);
        ASSERT_EQ(scroll->value(), 100);
        view.setFiles(files);
        ASSERT_TRUE(QMetaObject::invokeMethod(timer, "timeout", Qt::DirectConnection));
        if (explicitSelection)
            ASSERT_TRUE(view.select("/proj/d0/leaf"));
        else
            scroll->triggerAction(QAbstractSlider::SliderToMinimum);
        const auto chosen = scroll->value();
        ASSERT_LT(chosen, 100);
        for (int i = 0; i < 3; ++i)
            ASSERT_TRUE(QMetaObject::invokeMethod(timer, "timeout", Qt::DirectConnection));
        EXPECT_EQ(scroll->value(), chosen);
    }
}

TEST_F(WorkbenchTest, UnchangedBackgroundScanKeepsTheDisplayedModel) {
    sched::SimExecutor sim;
    Ide app(fs, clock, io::PathStyle::Posix, nullptr, nullptr, {}, &sim);
    openProject(app);
    app.window->toolWindows().show(kFileSystemToolWindow, false);
    auto* timer = app.workbench->findChild<QTimer*>(QStringLiteral("projectScanTimer"));
    ASSERT_NE(timer, nullptr);
    sim.runUntilIdle();
    ASSERT_TRUE(QMetaObject::invokeMethod(timer, "timeout", Qt::DirectConnection));
    auto* view = app.workbench->fileSystemView();
    ASSERT_NE(view, nullptr);
    int resets = 0;
    QObject counterLifetime;
    QObject::connect(view->tree()->model(), &QAbstractItemModel::modelReset, &counterLifetime, [&] { ++resets; });
    app.workbench->applyFileChanges(modified("/proj/debug.log"));
    sim.runUntilIdle();
    ASSERT_TRUE(QMetaObject::invokeMethod(timer, "timeout", Qt::DirectConnection));
    EXPECT_EQ(resets, 0);
    file("/proj/added.cpp", "");
    app.workbench->applyFileChanges({{{io::FileChangeKind::Created, "/proj/added.cpp", {}, io::FileType::Regular}}});
    sim.runUntilIdle();
    ASSERT_TRUE(QMetaObject::invokeMethod(timer, "timeout", Qt::DirectConnection));
    EXPECT_EQ(resets, 1);
    EXPECT_TRUE(view->indexOfPath("/proj/added.cpp").isValid());
}

TEST_F(WorkbenchTest, OldScanIsDiscardedAfterReopeningTheSameRoot) {
    sched::SimExecutor sim;
    Ide app(fs, clock, io::PathStyle::Posix, nullptr, nullptr, {}, &sim);
    openProject(app);
    sim.runUntilIdle(); // The first scan has completed, but its GUI timer has not published it.
    ASSERT_TRUE(app.workbench->closeProject());
    file("/proj/new.cpp", "new");
    openProject(app);
    QTimer* timer = app.workbench->findChild<QTimer*>(QStringLiteral("projectScanTimer"));
    ASSERT_NE(timer, nullptr);
    ASSERT_TRUE(QMetaObject::invokeMethod(timer, "timeout", Qt::DirectConnection));
    EXPECT_EQ(app.workbench->projectFiles().fileCount(), 0U);
    sim.runUntilIdle(); // The queued scan belongs to the new project generation.
    ASSERT_TRUE(QMetaObject::invokeMethod(timer, "timeout", Qt::DirectConnection));
    EXPECT_TRUE(app.workbench->projectFiles().find("/proj/new.cpp").has_value());
}

TEST_F(WorkbenchTest, SolutionOnlyCandidatesArriveBeforeTheScanFinishes) {
    const bool windows = io::kNativePathStyle == io::PathStyle::Windows;
    const std::string root = windows ? "C:\\proj" : "/proj";
    const std::string solution = root + (windows ? "\\demo.sln" : "/demo.sln");
    const std::string outside = windows ? "C:\\outside\\shared.h" : "/outside/shared.h";
    io::MemFs nativeFs(clock, io::kNativePathStyle);
    HugeFileFs wrapped(nativeFs);
    ASSERT_TRUE(nativeFs.createDirectories(root).has_value());
    ASSERT_TRUE(
        nativeFs
            .writeFileAtomic(solution,
                             "Microsoft Visual Studio Solution File, Format Version 12.00\n"
                             "Project(\"{2150E333-8FDC-42A3-9474-1A3956D46DE8}\") = \"Items\", \"Items\", "
                             "\"{00000000-0000-4000-8000-000000000001}\"\n"
                             "ProjectSection(SolutionItems) = preProject\n../outside/shared.h = ../outside/shared.h\n"
                             "EndProjectSection\nEndProject\nGlobal\nEndGlobal\n")
            .has_value());
    sched::SimExecutor sim(sched::SimOptions{.seed = 1});
    Ide app(wrapped, clock, io::kNativePathStyle, nullptr, nullptr, {}, &sim);
    auto opened = app.workbench->openProject(solution);
    ASSERT_TRUE(opened.has_value()) << opened.error().describe();
    EXPECT_TRUE(app.workbench->projectFiles().candidates().empty());
    QTimer* timer = app.workbench->findChild<QTimer*>(QStringLiteral("projectScanTimer"));
    ASSERT_NE(timer, nullptr);
    for (int i = 0; i < 100 && app.workbench->projectFiles().candidates().empty(); ++i) {
        ASSERT_TRUE(sim.step());
        ASSERT_TRUE(QMetaObject::invokeMethod(timer, "timeout", Qt::DirectConnection));
    }
    const auto& candidates = app.workbench->projectFiles().candidates();
    EXPECT_NE(std::find(candidates.begin(), candidates.end(), outside), candidates.end());
    EXPECT_TRUE(app.workbench->scanPending());
    sim.runUntilIdle();
    ASSERT_TRUE(QMetaObject::invokeMethod(timer, "timeout", Qt::DirectConnection));
    EXPECT_NE(std::find(app.workbench->projectFiles().candidates().begin(),
                        app.workbench->projectFiles().candidates().end(), outside),
              app.workbench->projectFiles().candidates().end());
}

TEST_F(WorkbenchTest, RefreshSolutionKeepsDirtyTabsAndNavigation) {
    const bool windows = io::kNativePathStyle == io::PathStyle::Windows;
    const std::string root = windows ? "C:\\proj" : "/proj";
    const std::string solutionPath = root + (windows ? "\\demo.sln" : "/demo.sln");
    const std::string sourcePath = root + (windows ? "\\main.cpp" : "/main.cpp");
    io::MemFs nativeFs(clock, io::kNativePathStyle);
    ASSERT_TRUE(nativeFs.createDirectories(root));
    ASSERT_TRUE(nativeFs.writeFileAtomic(
        solutionPath, "Microsoft Visual Studio Solution File, Format Version 12.00\nGlobal\nEndGlobal\n"));
    ASSERT_TRUE(nativeFs.writeFileAtomic(sourcePath, "int main() {}\n"));
    Ide app(nativeFs, clock, io::kNativePathStyle, nullptr);
    auto model = project::SolutionModel::load(nativeFs, solutionPath);
    ASSERT_TRUE(model);
    ASSERT_TRUE(app.workbench->openSolution(*model));
    ASSERT_TRUE(app.workbench->openFile(sourcePath));
    auto* document = app.documents->find(sourcePath);
    ASSERT_NE(document, nullptr);
    edit(*document, 0, 0, "// unsaved\n");
    app.workbench->history().recordJump(nav::Place{sourcePath, 1, 1});
    const auto history = std::vector<nav::Place>(app.workbench->history().backStack().begin(),
                                                 app.workbench->history().backStack().end());
    const auto tabs = app.tabPaths();
    const auto recent = std::vector<std::string>(app.workbench->recentFiles().paths().begin(),
                                                 app.workbench->recentFiles().paths().end());
    ASSERT_TRUE(app.workbench->refreshSolution(*model));
    EXPECT_EQ(app.tabPaths(), tabs);
    EXPECT_EQ(app.activePath(), sourcePath);
    EXPECT_TRUE(document->dirty());
    const auto disk = nativeFs.readFile(sourcePath);
    ASSERT_TRUE(disk);
    EXPECT_EQ(*disk, "int main() {}\n");
    EXPECT_EQ(std::vector<std::string>(app.workbench->recentFiles().paths().begin(),
                                       app.workbench->recentFiles().paths().end()),
              recent);
    EXPECT_EQ(std::vector<nav::Place>(app.workbench->history().backStack().begin(),
                                      app.workbench->history().backStack().end()),
              history);
    EXPECT_EQ(app.workbench->projectRoot(), root);
}

TEST_F(WorkbenchTest, FileTreeFilterKeepsMatchingAncestorsAndSortedRows) {
    sched::SimExecutor sim;
    auto scan = sim.spawn(sched::Lane::Background, nav::scanProject(fs, sim, "/proj")).join();
    ASSERT_TRUE(scan.has_value());
    nav::ProjectFiles files("/proj");
    files.setScan(*scan);
    auto filter = workbench_detail::filterFileTree(files, "util", {});
    ASSERT_TRUE(filter.has_value());
    EXPECT_EQ(filter->matches, 1);
    const auto util = files.find("/proj/src/util.cpp");
    const auto src = files.find("/proj/src");
    ASSERT_TRUE(util.has_value());
    ASSERT_TRUE(src.has_value());
    EXPECT_TRUE(filter->visible[0]);
    EXPECT_TRUE(filter->visible[*src]);
    EXPECT_TRUE(filter->visible[*util]);
    EXPECT_EQ(filter->first, *util);
    EXPECT_EQ(filter->rows[*util], 0U);
    std::stop_source stop;
    stop.request_stop();
    EXPECT_FALSE(workbench_detail::filterFileTree(files, "util", stop.get_token()).has_value());
}

TEST_F(WorkbenchTest, TypingQueuesSearchAndPublishesItsResult) {
    sched::SimExecutor sim;
    auto scan = sim.spawn(sched::Lane::Background, nav::scanProject(fs, sim, "/proj")).join();
    ASSERT_TRUE(scan.has_value());
    auto files = std::make_shared<nav::ProjectFiles>("/proj");
    files->setScan(*scan);
    FileSystemView view(nullptr, &sim);
    view.setFiles(files);
    view.searchField()->setText(QStringLiteral("util"));
    EXPECT_GT(sim.readyCount(), 0U);
    EXPECT_TRUE(view.tree()->isHidden());
    sim.runUntilIdle();
    QTimer* timer = view.findChild<QTimer*>(QStringLiteral("projectFilterTimer"));
    ASSERT_NE(timer, nullptr);
    ASSERT_TRUE(QMetaObject::invokeMethod(timer, "timeout", Qt::DirectConnection));
    EXPECT_EQ(view.selectedPath(), "/proj/src/util.cpp");
    EXPECT_EQ(view.visibleNames(), (QStringList{"proj", "src", "util.cpp"}));
}

TEST_F(WorkbenchTest, PendingQueryAndProjectCannotActivateOrNavigateOldSelection) {
    file("/other/main.cpp", "other");
    sched::SimExecutor sim;
    auto oldScan = sim.spawn(sched::Lane::Background, nav::scanProject(fs, sim, "/proj")).join();
    auto newScan = sim.spawn(sched::Lane::Background, nav::scanProject(fs, sim, "/other")).join();
    ASSERT_TRUE(oldScan && newScan);
    auto oldFiles = std::make_shared<nav::ProjectFiles>("/proj");
    auto newFiles = std::make_shared<nav::ProjectFiles>("/other");
    oldFiles->setScan(*oldScan);
    newFiles->setScan(*newScan);
    FileSystemView view(nullptr, &sim);
    view.setFiles(oldFiles);
    ASSERT_TRUE(view.select("/proj/src/main.cpp"));
    int activations = 0;
    QObject::connect(&view, &FileSystemView::fileActivated, &view, [&](const QString&) { ++activations; });
    view.searchField()->setText(QStringLiteral("util"));
    QKeyEvent enter(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier);
    QCoreApplication::sendEvent(view.searchField(), &enter);
    QKeyEvent down(QEvent::KeyPress, Qt::Key_Down, Qt::NoModifier);
    QCoreApplication::sendEvent(view.searchField(), &down);
    EXPECT_EQ(activations, 0);
    EXPECT_EQ(view.selectedPath(), "/proj/src/main.cpp");
    view.setFiles(newFiles);
    QCoreApplication::sendEvent(view.searchField(), &enter);
    EXPECT_EQ(activations, 0);
}

TEST_F(WorkbenchTest, ExpansionRestorationIsBatched) {
    for (int i = 0; i < 150; ++i)
        file("/proj/d" + std::to_string(i) + "/leaf", "");
    sched::SimExecutor sim;
    auto scan = sim.spawn(sched::Lane::Background, nav::scanProject(fs, sim, "/proj")).join();
    ASSERT_TRUE(scan.has_value());
    auto files = std::make_shared<nav::ProjectFiles>("/proj");
    files->setScan(*scan);
    FileSystemView view(nullptr, &sim);
    view.setFiles(files);
    for (int i = 0; i < 150; ++i)
        ASSERT_TRUE(view.select("/proj/d" + std::to_string(i) + "/leaf"));
    view.setFiles(files);
    EXPECT_LT(view.visibleNames().count(QStringLiteral("leaf")), 150);
    QTimer* timer = view.findChild<QTimer*>(QStringLiteral("projectFilterTimer"));
    ASSERT_NE(timer, nullptr);
    const auto before = view.visibleNames().count(QStringLiteral("leaf"));
    ASSERT_TRUE(QMetaObject::invokeMethod(timer, "timeout", Qt::DirectConnection));
    EXPECT_LE(view.visibleNames().count(QStringLiteral("leaf")) - before, 64);
    for (int i = 0; i < 3; ++i)
        ASSERT_TRUE(QMetaObject::invokeMethod(timer, "timeout", Qt::DirectConnection));
    EXPECT_EQ(view.visibleNames().count(QStringLiteral("leaf")), 150);
}

TEST_F(WorkbenchTest, ReplacedUnpublishedSnapshotIsRetiredOnTheScheduler) {
    sched::SimExecutor sim;
    auto scan = sim.spawn(sched::Lane::Background, nav::scanProject(fs, sim, "/proj")).join();
    ASSERT_TRUE(scan.has_value());
    auto base = std::make_shared<nav::ProjectFiles>("/proj");
    base->setScan(*scan);
    bool retired = false;
    auto unpublished =
        std::shared_ptr<nav::ProjectFiles>(new nav::ProjectFiles("/proj"), [&](nav::ProjectFiles* files) {
            retired = true;
            delete files;
        });
    unpublished->setScan(*scan);
    auto replacement = std::make_shared<nav::ProjectFiles>("/proj");
    replacement->setScan(*scan);
    FileSystemView view(nullptr, &sim);
    view.setFiles(base);
    view.searchField()->setText(QStringLiteral("main"));
    view.setFiles(unpublished);
    unpublished.reset();
    view.setFiles(replacement);
    EXPECT_FALSE(retired);
    sim.runUntilIdle();
    EXPECT_TRUE(retired);
}

TEST_F(WorkbenchTest, FilteredPublicationDiscardsAnObsoleteQuery) {
    sched::SimExecutor sim;
    auto scan = sim.spawn(sched::Lane::Background, nav::scanProject(fs, sim, "/proj")).join();
    ASSERT_TRUE(scan.has_value());
    auto files = std::make_shared<nav::ProjectFiles>("/proj");
    files->setScan(*scan);
    FileSystemView view(nullptr, &sim);
    view.setFiles(files);
    EXPECT_EQ(view.setSpeedSearch(QStringLiteral("util")), 1);
    sim.runUntilIdle();
    EXPECT_EQ(view.setSpeedSearch(QStringLiteral("main")), 1);
    QTimer* timer = view.findChild<QTimer*>(QStringLiteral("projectFilterTimer"));
    ASSERT_NE(timer, nullptr);
    ASSERT_TRUE(QMetaObject::invokeMethod(timer, "timeout", Qt::DirectConnection));
    sim.runUntilIdle();
    ASSERT_TRUE(QMetaObject::invokeMethod(timer, "timeout", Qt::DirectConnection));
    EXPECT_EQ(view.selectedPath(), "/proj/src/main.cpp");
    EXPECT_EQ(view.visibleNames(), (QStringList{"proj", "src", "main.cpp"}));
    view.setSpeedSearch(QString());
    EXPECT_EQ(view.selectedPath(), "/proj/src/main.cpp");
}

TEST_F(WorkbenchTest, FilteredPublicationDropsOldProjectAndClose) {
    file("/other/main.cpp", "other");
    sched::SimExecutor sim;
    auto oldScan = sim.spawn(sched::Lane::Background, nav::scanProject(fs, sim, "/proj")).join();
    auto newScan = sim.spawn(sched::Lane::Background, nav::scanProject(fs, sim, "/other")).join();
    ASSERT_TRUE(oldScan.has_value());
    ASSERT_TRUE(newScan.has_value());
    auto oldFiles = std::make_shared<nav::ProjectFiles>("/proj");
    auto newFiles = std::make_shared<nav::ProjectFiles>("/other");
    oldFiles->setScan(*oldScan);
    newFiles->setScan(*newScan);
    FileSystemView view(nullptr, &sim);
    view.setFiles(oldFiles);
    EXPECT_EQ(view.setSpeedSearch(QStringLiteral("main")), 1);
    sim.runUntilIdle(); // Old query is complete but not yet published.
    view.setFiles(newFiles);
    EXPECT_TRUE(view.tree()->isHidden());
    QTimer* timer = view.findChild<QTimer*>(QStringLiteral("projectFilterTimer"));
    ASSERT_NE(timer, nullptr);
    ASSERT_TRUE(QMetaObject::invokeMethod(timer, "timeout", Qt::DirectConnection));
    sim.runUntilIdle();
    ASSERT_TRUE(QMetaObject::invokeMethod(timer, "timeout", Qt::DirectConnection));
    EXPECT_EQ(view.selectedPath(), "/other/main.cpp");
    view.setFiles(oldFiles);
    sim.runUntilIdle();
    view.setFiles(std::make_shared<nav::ProjectFiles>());
    ASSERT_TRUE(QMetaObject::invokeMethod(timer, "timeout", Qt::DirectConnection));
    sim.runUntilIdle();
    ASSERT_TRUE(view.visibleNames().isEmpty());
    EXPECT_TRUE(view.tree()->isHidden());
}

TEST_F(WorkbenchTest, FileTreePublicationDoesNotColorEveryNode) {
    for (int i = 0; i < 300; ++i) {
        file("/proj/hidden/file" + std::to_string(i) + ".cpp", "");
    }
    sched::SimExecutor sim;
    auto scan = sim.spawn(sched::Lane::Background, nav::scanProject(fs, sim, "/proj")).join();
    ASSERT_TRUE(scan.has_value());
    auto files = std::make_shared<nav::ProjectFiles>("/proj");
    files->setScan(*scan);
    FileSystemView view;
    int colorQueries = 0;
    view.setFileColorProvider([&](std::string_view) -> std::optional<QColor> {
        ++colorQueries;
        return std::nullopt;
    });
    view.setFiles(files);
    EXPECT_LT(colorQueries, 300);
    EXPECT_TRUE(view.select("/proj/hidden/file299.cpp"));
    EXPECT_EQ(view.selectedPath(), "/proj/hidden/file299.cpp");
}

TEST_F(WorkbenchTest, FindActionFindsRunsShowsShortcutsAndGreysDisabledActions) {
    Ide& app = ide();
    int runs = 0;
    app.rig.addCounted("test.sayHello", "Say Hello", runs);
    ListPopup* popup = app.workbench->showFindAction(QStringLiteral("say hello"));
    ASSERT_NE(popup, nullptr);
    const int hello = itemIndex(*popup, QStringLiteral("Say Hello"));
    ASSERT_GE(hello, 0);
    popup->setCurrentItem(hello);
    popup->acceptCurrent();
    EXPECT_EQ(runs, 1);

    ListPopup* shortcuts = app.workbench->showFindAction(QStringLiteral("go to file"));
    const int gotoFile = itemIndex(*shortcuts, QStringLiteral("Go to File..."));
    ASSERT_GE(gotoFile, 0);
    EXPECT_TRUE(shortcuts->items()[static_cast<std::size_t>(gotoFile)].detail.contains(QStringLiteral("Ctrl+Shift+N")))
        << shortcuts->items()[static_cast<std::size_t>(gotoFile)].detail.toStdString();
    // Running it opens Go to File.
    shortcuts->setCurrentItem(gotoFile);
    shortcuts->acceptCurrent();
    ASSERT_NE(app.window->activePopup(), nullptr);
    EXPECT_EQ(app.window->activePopup()->objectName(), QStringLiteral("goToFilePopup"));

    // Without an editor, Save Document is listed greyed and does not run.
    ListPopup* disabled = app.workbench->showFindAction(QStringLiteral("save document"));
    const int save = itemIndex(*disabled, QStringLiteral("Save Document"));
    ASSERT_GE(save, 0);
    EXPECT_FALSE(disabled->items()[static_cast<std::size_t>(save)].enabled);
}

TEST_F(WorkbenchTest, FindActionOffersTheSettingsFiles) {
    Ide& app = ide();
    openProject(app);
    ListPopup* popup = app.workbench->showFindAction(QStringLiteral("project settings file"));
    const int shared = itemIndex(*popup, QStringLiteral("Open Project Settings File"));
    ASSERT_GE(shared, 0);
    popup->setCurrentItem(shared);
    popup->acceptCurrent();
    EXPECT_EQ(app.activePath(), "/proj/.frost/settings.json");
    EXPECT_EQ(memFs.readFile("/proj/.frost/settings.json").value_or(""), "{}\n");
    EXPECT_TRUE(memFs.exists("/proj/.frost/.gitignore").value_or(false));
    ListPopup* personal = app.workbench->showFindAction(QStringLiteral("personal project settings"));
    EXPECT_GE(itemIndex(*personal, QStringLiteral("Open Personal Project Settings File")), 0);
    ListPopup* application = app.workbench->showFindAction(QStringLiteral("application settings"));
    EXPECT_GE(itemIndex(*application, QStringLiteral("Open Application Settings File")), 0);
}

TEST_F(WorkbenchTest, GoToFileMatchesCamelHumpsAndJumpsToALine) {
    file("/proj/docs/manual.md", "m\n");
    Ide& app = ide();
    openProject(app);
    ListPopup* popup = app.workbench->showGoToFile();
    ASSERT_NE(popup, nullptr);
    popup->setFilterText(QStringLiteral("mcpp"));
    ASSERT_FALSE(popup->items().empty());
    EXPECT_EQ(popup->items().front().text, QStringLiteral("main.cpp"));
    popup->setFilterText(QStringLiteral("main.cpp:3"));
    ASSERT_FALSE(popup->items().empty());
    EXPECT_EQ(popup->items()[static_cast<std::size_t>(popup->currentItem())].text, QStringLiteral("main.cpp"));
    popup->acceptCurrent();
    EXPECT_EQ(app.activePath(), "/proj/src/main.cpp");
    ASSERT_NE(app.rig.editors.last, nullptr);
    EXPECT_EQ(app.window->tabs().currentEditor()->status().line, 3);
    // A path segment narrows by folder.
    ListPopup* segments = app.workbench->showGoToFile(QStringLiteral("src/u"));
    ASSERT_FALSE(segments->items().empty());
    EXPECT_EQ(segments->items().front().text, QStringLiteral("util.cpp"));
}

TEST_F(WorkbenchTest, SearchEverywhereShowsFilesAndActions) {
    file("/proj/save_notes.txt", "s\n");
    Ide& app = ide();
    openProject(app);
    ListPopup* popup = app.workbench->showSearchEverywhere(QStringLiteral("save"));
    ASSERT_NE(popup, nullptr);
    const auto& items = popup->items();
    ASSERT_GE(items.size(), 4U);
    EXPECT_TRUE(items[0].header);
    EXPECT_EQ(items[0].text, QStringLiteral("Files"));
    EXPECT_EQ(items[1].text, QStringLiteral("save_notes.txt"));
    EXPECT_GE(itemIndex(*popup, QStringLiteral("Actions")), 2);
    EXPECT_GE(itemIndex(*popup, QStringLiteral("Save All")), 3);
    EXPECT_EQ(popup->currentItem(), 1); // The header is skipped.
    popup->acceptCurrent();
    EXPECT_EQ(app.activePath(), "/proj/save_notes.txt");
}

TEST_F(WorkbenchTest, RecentFilesListsTheMostRecentFirst) {
    Ide& app = ide();
    openProject(app);
    ASSERT_TRUE(app.workbench->openFile("/proj/README.md").has_value());
    ASSERT_TRUE(app.workbench->openFile("/proj/src/util.cpp").has_value());
    ASSERT_TRUE(app.workbench->openFile("/proj/src/main.cpp").has_value());
    ListPopup* popup = app.workbench->showRecentFiles();
    ASSERT_NE(popup, nullptr);
    ASSERT_EQ(popup->items().size(), 3U);
    EXPECT_EQ(popup->items()[0].text, QStringLiteral("main.cpp"));
    EXPECT_EQ(popup->items()[1].text, QStringLiteral("util.cpp"));
    EXPECT_EQ(popup->items()[2].text, QStringLiteral("README.md"));
    EXPECT_EQ(popup->currentItem(), 1); // The file before the current one.
    popup->acceptCurrent();
    EXPECT_EQ(app.activePath(), "/proj/src/util.cpp");
}

TEST_F(WorkbenchTest, BackAndForwardRestorePlaces) {
    Ide& app = ide();
    openProject(app);
    ASSERT_TRUE(app.workbench->openFile("/proj/README.md").has_value());
    ASSERT_TRUE(app.workbench->openFile("/proj/src/main.cpp", LinePosition{4, 2}).has_value());
    EXPECT_TRUE(app.workbench->goBack());
    EXPECT_EQ(app.activePath(), "/proj/README.md");
    EXPECT_TRUE(app.workbench->goForward());
    EXPECT_EQ(app.activePath(), "/proj/src/main.cpp");
    EXPECT_EQ(app.window->tabs().currentEditor()->status().line, 4);
    // A big caret move inside a file is a place too.
    app.rig.editors.last->goToLine(40, 1);
    EXPECT_TRUE(app.workbench->goBack());
    EXPECT_EQ(app.window->tabs().currentEditor()->status().line, 4);
    // The mouse's back button.
    QMouseEvent back(QEvent::MouseButtonPress, QPointF(5, 5), QPointF(5, 5), Qt::BackButton, Qt::BackButton,
                     Qt::NoModifier);
    QApplication::sendEvent(&app.window->tabs(), &back);
    EXPECT_EQ(app.activePath(), "/proj/README.md");
    // Ctrl+Shift+E lists the places.
    ListPopup* locations = app.workbench->showRecentLocations();
    ASSERT_NE(locations, nullptr);
    EXPECT_FALSE(locations->items().empty());
}

TEST_F(WorkbenchTest, SessionRoundTripAndTheLastProjectAtStartUp) {
    nav::SessionStore store(fs, "/data/sessions");
    {
        Ide& app = ide(&store);
        openProject(app);
        ASSERT_TRUE(app.workbench->openFile("/proj/README.md").has_value());
        ASSERT_TRUE(app.workbench->openFile("/proj/src/util.cpp").has_value());
        ASSERT_TRUE(app.workbench->openFile("/proj/src/main.cpp", LinePosition{3, 1}).has_value());
        EditorTabs& tabs = app.window->tabs();
        tabs.setPinned(tabs.indexOf("/proj/src/util.cpp"), true);
        tabs.activate(tabs.indexOf("/proj/src/util.cpp"));
        app.window->toolWindows().show(kFileSystemToolWindow, false);
        const std::vector<std::string> before = app.tabPaths();
        app.workbench->closeProject();
        EXPECT_EQ(tabs.count(), 0);
        // Reopening the project restores it.
        openProject(app);
        EXPECT_EQ(app.tabPaths(), before);
        EXPECT_EQ(app.activePath(), "/proj/src/util.cpp");
        EXPECT_TRUE(tabs.isPinned(tabs.indexOf("/proj/src/util.cpp")));
        EXPECT_EQ(tabs.editor(tabs.indexOf("/proj/src/main.cpp"))->status().line, 3);
        EXPECT_TRUE(app.window->toolWindows().isVisible(kFileSystemToolWindow));
        EXPECT_EQ(app.workbench->recentFiles().paths().front(), "/proj/src/util.cpp");
    }
    // A new start opens the last project with its session.
    m_ide.reset();
    Ide& next = ide(&store);
    EXPECT_TRUE(next.workbench->restoreLastProject());
    EXPECT_EQ(next.workbench->projectRoot(), "/proj");
    EXPECT_EQ(next.window->tabs().count(), 3);
    EXPECT_EQ(next.activePath(), "/proj/src/util.cpp");
    m_ide.reset(); // Before the store.
}

TEST_F(WorkbenchTest, SplitSessionRestoresGroupsAndEmptyActiveGroup) {
    nav::SessionStore store(fs, "/data/sessions");
    Ide& app = ide(&store);
    openProject(app);
    ASSERT_TRUE(app.workbench->openFile("/proj/README.md").has_value());
    EditorTabs& tabs = app.window->tabs();
    tabs.currentEditor()->goToLine(2, 1);
    ASSERT_TRUE(tabs.split(Qt::Horizontal));
    tabs.currentEditor()->goToLine(3, 1);
    ASSERT_TRUE(app.workbench->openFile("/proj/src/util.cpp").has_value());
    ASSERT_TRUE(tabs.split(Qt::Vertical));
    ASSERT_TRUE(tabs.close(tabs.currentIndex()));
    ASSERT_EQ(tabs.groupCount(), 3);
    ASSERT_EQ(tabs.count(), 0);
    app.workbench->closeProject();
    openProject(app);
    EXPECT_EQ(tabs.groupCount(), 3);
    EXPECT_EQ(tabs.count(), 0);
    const auto groups = tabs.groups();
    ASSERT_EQ(groups.size(), 3U);
    EXPECT_EQ(groups[0]->editor(0)->path(), "/proj/README.md");
    EXPECT_EQ(groups[0]->editor(0)->status().line, 2);
    EXPECT_EQ(groups[1]->editor(groups[1]->indexOf("/proj/README.md"))->status().line, 3);
    EXPECT_GE(groups[1]->indexOf("/proj/src/util.cpp"), 0);
    m_ide.reset(); // Before the local session store.
}

TEST_F(WorkbenchTest, RestorePromptCallsSaveManagerRestore) {
    frost::test::ScratchDir scratch("workbench-hot-exit");
    const std::string journals = scratch.join("journals");
    {
        auto journal = storage::HotExitJournal::create(journals, clock);
        ASSERT_TRUE(journal.has_value()) << journal.error().describe();
        auto first = std::make_unique<Ide>(fs, clock, io::PathStyle::Posix, nullptr, &*journal);
        ASSERT_TRUE(first->workbench->openFile("/proj/README.md").has_value());
        document::FileDocument* document = first->documents->find("/proj/README.md");
        ASSERT_NE(document, nullptr);
        edit(*document, 0, 0, "unsaved ");
        EXPECT_EQ(first->manager->journalDirty().written, 1U);
        first.reset(); // The process dies: no closeJournal().
    }
    auto journal = storage::HotExitJournal::create(journals, clock);
    ASSERT_TRUE(journal.has_value());
    auto scan = storage::findRecoverableJournals(journals, 500ms, journal->path());
    ASSERT_TRUE(scan.has_value()) << scan.error().describe();
    auto second = std::make_unique<Ide>(fs, clock, io::PathStyle::Posix, nullptr, &*journal);
    EXPECT_EQ(second->workbench->offerRestore(std::move(*scan)), 1U);
    const Notification* prompt = second->lastNotificationTitled(QStringLiteral("Restore 1 unsaved files?"));
    ASSERT_NE(prompt, nullptr);
    EXPECT_TRUE(prompt->title.startsWith(QStringLiteral("FrostIDE closed unexpectedly.")));
    ASSERT_EQ(prompt->actions.size(), 2U);
    EXPECT_EQ(prompt->actions[0].label, QStringLiteral("Restore"));
    prompt->actions[0].run();
    EXPECT_FALSE(second->workbench->restorePending());
    document::FileDocument* restored = second->documents->find("/proj/README.md");
    ASSERT_NE(restored, nullptr);
    EXPECT_TRUE(restored->dirty());
    EXPECT_EQ(restored->document().committedText().text(), "unsaved # proj\n");
    EXPECT_EQ(second->activePath(), "/proj/README.md");
    second.reset();
}

TEST_F(WorkbenchTest, MergeViewAppliesPerChunkChoicesAndResolves) {
    file("/proj/merge.txt", "a\nb\nc\n");
    Ide& app = ide();
    openProject(app);
    ASSERT_TRUE(app.workbench->openFile("/proj/merge.txt").has_value());
    document::FileDocument* document = app.documents->find("/proj/merge.txt");
    ASSERT_NE(document, nullptr);
    edit(*document, 0, 1, "X");
    writeExternally("/proj/merge.txt", "Y\nb\nC\n");
    app.workbench->applyFileChanges(modified("/proj/merge.txt"));
    ASSERT_NE(document->pendingMerge(), nullptr);
    const auto banners = app.editors->banners("/proj/merge.txt");
    ASSERT_EQ(banners.size(), 1U);
    EXPECT_EQ(banners[0]->kind(), BannerKind::MergePending);
    // The one external-change prompt: Keep my version, Take disk version, Compare... (the merge view).
    const Notification* changed = app.lastNotificationTitled(QStringLiteral("changed on disk"));
    ASSERT_NE(changed, nullptr);
    ASSERT_EQ(changed->actions.size(), 3U);
    EXPECT_EQ(changed->actions[0].label, QStringLiteral("Keep my version"));
    EXPECT_EQ(changed->actions[1].label, QStringLiteral("Take disk version"));
    EXPECT_EQ(changed->actions[2].label, QStringLiteral("Compare..."));
    changed->actions[2].run();
    MergeView* view = app.window->findChild<MergeView*>(QStringLiteral("mergeView"));
    ASSERT_NE(view, nullptr);
    // Three aligned panes: every pane has the same rows.
    EXPECT_EQ(view->mergePanes().map(nav::MergePane::Yours).rowCount(),
              view->mergePanes().map(nav::MergePane::Disk).rowCount());
    ASSERT_EQ(view->changes().size(), 2U); // The conflict on line 1, the disk's change on line 3.
    EXPECT_EQ(view->unresolvedCount(), 1U);
    ASSERT_TRUE(view->acceptRight(view->changes()[0]).has_value());
    ASSERT_TRUE(view->acceptLeft(view->changes()[1]).has_value());
    EXPECT_EQ(view->unresolvedCount(), 0U);
    ASSERT_TRUE(view->apply().has_value());
    EXPECT_EQ(document->document().committedText().text(), "Y\nb\nc\n");
    EXPECT_EQ(document->pendingMerge(), nullptr);
    EXPECT_EQ(document->diskState(), document::DiskState::InSync);
    EXPECT_TRUE(app.editors->banners("/proj/merge.txt").empty());
}

TEST_F(WorkbenchTest, LargeFileUsesReadOnlyTabOnEveryOpenPath) {
    file("/proj/huge.bin", "tiny on disk, huge by status\n");
    fs.huge.insert("/proj/huge.bin");
    Ide& app = ide();
    openProject(app);
    const QString tooLarge = QStringLiteral("is too large to open");
    // The File System view.
    app.window->toolWindows().show(kFileSystemToolWindow, false);
    ASSERT_TRUE(app.workbench->fileSystemView()->select("/proj/huge.bin"));
    app.workbench->fileSystemView()->activateSelected();
    EXPECT_EQ(app.notificationsTitled(tooLarge), 0);
    ASSERT_EQ(app.window->tabs().count(), 1);
    EXPECT_EQ(app.window->tabs().currentEditor()->widget()->objectName(), QStringLiteral("largeFileView"));
    EXPECT_TRUE(app.window->tabs().currentEditor()->status().readOnly);
    // Go to File.
    ListPopup* gotoFile = app.workbench->showGoToFile(QStringLiteral("huge"));
    ASSERT_FALSE(gotoFile->items().empty());
    gotoFile->acceptCurrent();
    EXPECT_EQ(app.notificationsTitled(tooLarge), 0);
    // Ctrl+E (the file was recent when it was smaller).
    app.workbench->recentFiles().touch("/proj/huge.bin");
    ListPopup* recent = app.workbench->showRecentFiles();
    ASSERT_NE(recent, nullptr);
    recent->setCurrentItem(0);
    recent->acceptCurrent();
    EXPECT_EQ(app.notificationsTitled(tooLarge), 0);
    // Session restore.
    nav::SessionState state;
    state.root = "/proj";
    state.tabs.push_back(nav::SessionTab{"/proj/huge.bin", false, 1, 1, 0});
    state.active = 0;
    app.workbench->applySession(state);
    EXPECT_EQ(app.notificationsTitled(tooLarge), 0);
    EXPECT_EQ(app.window->tabs().count(), 1);
    EXPECT_EQ(app.manager->documents().size(), 0U);
}

TEST_F(WorkbenchTest, BannersShowLongLinesAndOutOfDateFiles) {
    file("/proj/long.txt", std::string(50, 'x') + "\n");
    file("/proj/grow.txt", "small\n");
    document::SaveManagerOptions options;
    options.load.maxEditableLineBytes = 10;
    Ide& app = ide(nullptr, options);
    openProject(app);
    ASSERT_TRUE(app.workbench->openFile("/proj/long.txt").has_value());
    auto banners = app.editors->banners("/proj/long.txt");
    ASSERT_EQ(banners.size(), 1U);
    EXPECT_EQ(banners[0]->kind(), BannerKind::LongLine);
    EXPECT_TRUE(app.window->tabs().currentEditor()->status().readOnly);

    ASSERT_TRUE(app.workbench->openFile("/proj/grow.txt").has_value());
    EXPECT_TRUE(app.editors->banners("/proj/grow.txt").empty());
    writeExternally("/proj/grow.txt", "bigger now\n");
    fs.huge.insert("/proj/grow.txt");
    app.workbench->applyFileChanges(modified("/proj/grow.txt"));
    banners = app.editors->banners("/proj/grow.txt");
    ASSERT_EQ(banners.size(), 1U);
    EXPECT_EQ(banners[0]->kind(), BannerKind::OutOfDate);
    QStringList actions;
    for (const QPushButton* button : banners[0]->findChildren<QPushButton*>(QStringLiteral("bannerAction"))) {
        actions.push_back(button->text());
    }
    EXPECT_EQ(actions, (QStringList{"Reload", "Overwrite"}));
    EXPECT_EQ(app.notificationsTitled(QStringLiteral("is too large to reload")), 1);
}

TEST_F(WorkbenchTest, FocusLossAutosavesAndSaveAllSaves) {
    Ide& app = ide();
    openProject(app);
    ASSERT_TRUE(app.workbench->openFile("/proj/README.md").has_value());
    document::FileDocument* document = app.documents->find("/proj/README.md");
    ASSERT_NE(document, nullptr);
    edit(*document, 0, 0, "A ");
    QEvent deactivate(QEvent::WindowDeactivate);
    QApplication::sendEvent(app.window.get(), &deactivate);
    EXPECT_FALSE(document->dirty());
    EXPECT_EQ(memFs.readFile("/proj/README.md").value_or(""), "A # proj\n");
    edit(*document, 0, 0, "B ");
    const document::SaveAllResult saved = app.workbench->saveAll();
    EXPECT_EQ(saved.saved.size(), 1U);
    EXPECT_EQ(memFs.readFile("/proj/README.md").value_or(""), "B A # proj\n");
    // Save All is Ctrl+S.
    EXPECT_EQ(app.window->invoke(workbench_actions::kSaveAll), input::InvokeResult::Ran);
}

TEST_F(WorkbenchTest, CommittedSaveWarningsAreVisibleForExplicitSaveAllAndAutosave) {
    Ide& app = ide();
    openProject(app);
    ASSERT_TRUE(app.workbench->openFile("/proj/README.md"));
    auto* document = app.documents->find("/proj/README.md");
    ASSERT_NE(document, nullptr);
    fs.warnOnSave = true;
    const auto checkWarning = [&] {
        const auto* warning = app.lastNotificationTitled(QStringLiteral("Saved"));
        ASSERT_NE(warning, nullptr);
        EXPECT_EQ(warning->kind, NotificationKind::Warning);
        EXPECT_TRUE(warning->text.contains(QStringLiteral("recovery metadata needs attention")));
        EXPECT_FALSE(document->dirty());
    };
    edit(*document, 0, 0, "manual ");
    ASSERT_TRUE(app.workbench->saveDocument());
    EXPECT_EQ(memFs.readFile("/proj/README.md").value_or(""), "manual # proj\n");
    checkWarning();
    const int afterManual = app.notificationsTitled(QStringLiteral("Saved"));
    edit(*document, 0, 0, "all ");
    const auto saved = app.workbench->saveAll();
    ASSERT_TRUE(saved.failed.empty());
    ASSERT_EQ(saved.saved.size(), 1U);
    ASSERT_EQ(saved.warnings.size(), 1U);
    EXPECT_EQ(app.notificationsTitled(QStringLiteral("Saved")), afterManual + 1);
    checkWarning();
    edit(*document, 0, 0, "auto ");
    QEvent deactivate(QEvent::WindowDeactivate);
    QApplication::sendEvent(app.window.get(), &deactivate);
    EXPECT_EQ(memFs.readFile("/proj/README.md").value_or(""), "auto all manual # proj\n");
    EXPECT_EQ(app.notificationsTitled(QStringLiteral("Saved")), afterManual + 2);
    checkWarning();
}

TEST_F(WorkbenchTest, CloseKeepsWindowOpenToReviewAutosaveWarning) {
    Ide& app = ide();
    openProject(app);
    ASSERT_TRUE(app.workbench->openFile("/proj/README.md"));
    auto* document = app.documents->find("/proj/README.md");
    ASSERT_NE(document, nullptr);
    edit(*document, 0, 0, "closing ");
    fs.warnOnSave = true;
    app.window->show();
    EXPECT_FALSE(app.window->close());
    EXPECT_TRUE(app.window->isVisible());
    EXPECT_FALSE(document->dirty());
    EXPECT_EQ(memFs.readFile("/proj/README.md").value_or(""), "closing # proj\n");
    const auto* warning = app.lastNotificationTitled(QStringLiteral("Saved"));
    ASSERT_NE(warning, nullptr);
    EXPECT_TRUE(warning->text.contains(QStringLiteral("recovery metadata needs attention")));
    const auto* review = app.lastNotificationTitled(QStringLiteral("Review save warnings"));
    ASSERT_NE(review, nullptr);
    EXPECT_TRUE(review->sticky.value_or(false));
    EXPECT_TRUE(app.window->close());
}

TEST_F(WorkbenchTest, CloseWithoutSaveWarningsProceedsNormally) {
    Ide& app = ide();
    openProject(app);
    ASSERT_TRUE(app.workbench->openFile("/proj/README.md"));
    auto* document = app.documents->find("/proj/README.md");
    ASSERT_NE(document, nullptr);
    edit(*document, 0, 0, "closing ");
    app.window->show();
    EXPECT_TRUE(app.window->close());
    EXPECT_FALSE(document->dirty());
    EXPECT_EQ(memFs.readFile("/proj/README.md").value_or(""), "closing # proj\n");
    EXPECT_EQ(app.notificationsTitled(QStringLiteral("Review save warnings")), 0);
}

TEST_F(WorkbenchTest, CloseDoesNotAutosaveWhenFrameAutosaveIsDisabled) {
    Ide& app = ide();
    openProject(app);
    ASSERT_TRUE(app.workbench->openFile("/proj/README.md"));
    auto* document = app.documents->find("/proj/README.md");
    ASSERT_NE(document, nullptr);
    auto policies = app.manager->policies();
    policies.autosave.onFrameDeactivation = false;
    app.manager->setPolicies(policies);
    edit(*document, 0, 0, "unsaved ");
    fs.warnOnSave = true;
    app.window->show();
    EXPECT_TRUE(app.window->close());
    EXPECT_TRUE(document->dirty());
    EXPECT_EQ(memFs.readFile("/proj/README.md").value_or(""), "# proj\n");
    EXPECT_EQ(app.notificationsTitled(QStringLiteral("Saved")), 0);
}

TEST_F(WorkbenchTest, CreateNewFileAndFolderSelectsInTreeAndPreservesNavigation) {
    Ide& app = ide();
    openProject(app);
    FileSystemView* tree = app.workbench->fileSystemView();
    ASSERT_NE(tree, nullptr);

    // Existing navigation works before creating items.
    ASSERT_TRUE(tree->select("/proj/src/main.cpp"));
    EXPECT_EQ(tree->selectedDirectory(), "/proj/src");
    tree->activateSelected();
    EXPECT_EQ(app.activePath(), "/proj/src/main.cpp");

    // Context menu on a file node offers New File... and New Folder....
    {
        std::unique_ptr<QMenu> menu(tree->createContextMenu(tree->indexOfPath("/proj/src/main.cpp")));
        ASSERT_NE(menu, nullptr);
        QAction* newFileAct = nullptr;
        QAction* newFolderAct = nullptr;
        for (QAction* act : menu->actions()) {
            if (act->objectName() == QStringLiteral("newFile"))
                newFileAct = act;
            if (act->objectName() == QStringLiteral("newFolder"))
                newFolderAct = act;
        }
        EXPECT_NE(newFileAct, nullptr);
        EXPECT_NE(newFolderAct, nullptr);
    }

    // Create a new file in /proj/src: writes to disk, opens in editor, and selects in the tree.
    auto createdFile = app.workbench->createNewFile("/proj/src", "new_unit.cpp");
    ASSERT_TRUE(createdFile.has_value()) << createdFile.error().describe();
    EXPECT_EQ(*createdFile, "/proj/src/new_unit.cpp");
    EXPECT_TRUE(memFs.exists("/proj/src/new_unit.cpp").value_or(false));
    EXPECT_EQ(app.activePath(), "/proj/src/new_unit.cpp");
    EXPECT_EQ(tree->selectedPath(), "/proj/src/new_unit.cpp");

    // Create a new folder in /proj: creates directory on disk and selects it in the tree.
    auto createdFolder = app.workbench->createNewFolder("/proj", "include/detail");
    ASSERT_TRUE(createdFolder.has_value()) << createdFolder.error().describe();
    EXPECT_EQ(*createdFolder, "/proj/include/detail");
    const auto folderStatus = memFs.status("/proj/include/detail");
    ASSERT_TRUE(folderStatus.has_value());
    EXPECT_EQ(folderStatus->type, io::FileType::Directory);
    EXPECT_EQ(tree->selectedPath(), "/proj/include/detail");

    // Refuses to overwrite an existing file or folder, and refuses traversal names.
    ASSERT_TRUE(memFs.writeFileAtomic("/proj/src/main.cpp", "keep me\n").has_value());
    const auto duplicateFile = app.workbench->createNewFile("/proj/src", "main.cpp");
    ASSERT_FALSE(duplicateFile.has_value());
    EXPECT_EQ(duplicateFile.error().code(), ErrorCode::AlreadyExists);
    EXPECT_EQ(memFs.readFile("/proj/src/main.cpp").value_or(""), "keep me\n");

    const auto traversal = app.workbench->createNewFile("/proj/src", "../outside.cpp");
    ASSERT_FALSE(traversal.has_value());
    EXPECT_EQ(traversal.error().code(), ErrorCode::InvalidArgument);

    // Existing tree navigation continues to work after creating files and folders.
    ASSERT_TRUE(tree->select("/proj/src/util.cpp"));
    tree->activateSelected();
    EXPECT_EQ(app.activePath(), "/proj/src/util.cpp");
}

TEST_F(WorkbenchTest, SaveDocumentAsUpdatesIdentityWithoutDuplicateTab) {
    Ide& app = ide();
    openProject(app);
    ASSERT_TRUE(app.workbench->openFile("/proj/src/util.cpp").has_value());
    ASSERT_TRUE(app.workbench->openFile("/proj/src/main.cpp").has_value());
    document::FileDocument* doc = app.documents->find("/proj/src/main.cpp");
    ASSERT_NE(doc, nullptr);
    edit(*doc, 0, 0, "// saved-as\n");
    ASSERT_TRUE(doc->dirty());
    EXPECT_EQ(app.window->tabs().count(), 2);

    // Save As to another already-open document's path is refused; original buffer stays dirty and bound to old path.
    const auto collision = app.workbench->saveDocumentAs("/proj/src/util.cpp");
    ASSERT_FALSE(collision.has_value());
    EXPECT_EQ(collision.error().code(), ErrorCode::AlreadyExists);
    EXPECT_TRUE(doc->dirty());
    EXPECT_EQ(app.activePath(), "/proj/src/main.cpp");
    EXPECT_EQ(app.window->tabs().count(), 2);

    // Save As to a new path writes the new file, clears dirty state, and updates tab + registry identity.
    const auto savedAs = app.workbench->saveDocumentAs("/proj/src/renamed_main.cpp");
    ASSERT_TRUE(savedAs.has_value()) << savedAs.error().describe();
    EXPECT_FALSE(doc->dirty());
    EXPECT_EQ(doc->path(), "/proj/src/renamed_main.cpp");
    EXPECT_EQ(app.window->tabs().count(), 2);
    EXPECT_EQ(app.activePath(), "/proj/src/renamed_main.cpp");
    EXPECT_EQ(app.documents->viewCount("/proj/src/main.cpp"), 0U);
    EXPECT_EQ(app.documents->viewCount("/proj/src/renamed_main.cpp"), 1U);
    EXPECT_EQ(memFs.readFile("/proj/src/main.cpp").value_or(""), "int a;\nint b;\nint c;\nint d;\n");
    EXPECT_EQ(memFs.readFile("/proj/src/renamed_main.cpp").value_or(""),
              "// saved-as\nint a;\nint b;\nint c;\nint d;\n");
    EXPECT_EQ(app.workbench->recentFiles().paths().front(), "/proj/src/renamed_main.cpp");
}

TEST_F(WorkbenchTest, SearchEverywhereCategoryTabsCycleAndFilterWorkspaceSymbols) {
    Ide& app = ide();
    openProject(app);
    ListPopup* popup = app.workbench->showSearchEverywhere(QStringLiteral("main"));
    ASSERT_NE(popup, nullptr);

    // Initially on [All]: shows both Files and Actions.
    EXPECT_GE(itemIndex(*popup, QStringLiteral("Files")), 0);
    EXPECT_GE(itemIndex(*popup, QStringLiteral("main.cpp")), 0);

    // Tab cycles All -> Classes -> Files -> Symbols -> Actions -> All.
    QKeyEvent tabDown(QEvent::KeyPress, Qt::Key_Tab, Qt::NoModifier);
    QCoreApplication::sendEvent(popup->filterField(), &tabDown); // Classes
    QCoreApplication::sendEvent(popup->filterField(), &tabDown); // Files
    EXPECT_GE(itemIndex(*popup, QStringLiteral("Files")), 0);
    EXPECT_EQ(itemIndex(*popup, QStringLiteral("Actions")), -1);

    QCoreApplication::sendEvent(popup->filterField(), &tabDown); // Symbols
    QCoreApplication::sendEvent(popup->filterField(), &tabDown); // Actions
    popup->setFilterText(QStringLiteral("save"));
    EXPECT_EQ(itemIndex(*popup, QStringLiteral("Files")), -1);
    EXPECT_GE(itemIndex(*popup, QStringLiteral("Actions")), 0);
    EXPECT_GE(itemIndex(*popup, QStringLiteral("Save All")), 0);

    // Shift+Tab cycles backward from Actions -> Symbols -> Files -> Classes -> All.
    QKeyEvent shiftTab(QEvent::KeyPress, Qt::Key_Backtab, Qt::ShiftModifier);
    QCoreApplication::sendEvent(popup->filterField(), &shiftTab); // Symbols
    QCoreApplication::sendEvent(popup->filterField(), &shiftTab); // Files
    QCoreApplication::sendEvent(popup->filterField(), &shiftTab); // Classes
    QCoreApplication::sendEvent(popup->filterField(), &shiftTab); // All
    popup->setFilterText(QStringLiteral("main"));
    EXPECT_GE(itemIndex(*popup, QStringLiteral("Files")), 0);
}

TEST_F(WorkbenchTest, LastEditLocationBookmarksAndTodoToolWindow) {
    file("/proj/src/todo_sample.cpp", "// TODO: implement fast path\nint x = 0;\n// FIXME: handle edge case\n");
    Ide& app = ide();
    openProject(app);

    // 1. Last Edit Location
    ASSERT_TRUE(app.workbench->openFile("/proj/src/main.cpp", LinePosition{2, 3}).has_value());
    app.workbench->recordEditLocation("/proj/src/main.cpp", 2, 3);
    ASSERT_TRUE(app.workbench->openFile("/proj/README.md").has_value());
    EXPECT_EQ(app.activePath(), "/proj/README.md");
    EXPECT_TRUE(app.workbench->goToLastEditLocation());
    EXPECT_EQ(app.activePath(), "/proj/src/main.cpp");

    // 2. Bookmarks: toggle, next/previous navigation, and popup
    ASSERT_TRUE(app.workbench->openFile("/proj/src/main.cpp", LinePosition{1, 1}).has_value());
    app.workbench->toggleBookmark();
    ASSERT_TRUE(app.workbench->openFile("/proj/src/util.cpp", LinePosition{1, 1}).has_value());
    app.workbench->toggleBookmark();
    ASSERT_EQ(app.workbench->bookmarks().size(), 2U);

    EXPECT_TRUE(app.workbench->goToPreviousBookmark());
    EXPECT_EQ(app.activePath(), "/proj/src/main.cpp");
    EXPECT_TRUE(app.workbench->goToNextBookmark());
    EXPECT_EQ(app.activePath(), "/proj/src/util.cpp");

    ListPopup* bmPopup = app.workbench->showBookmarksPopup();
    ASSERT_NE(bmPopup, nullptr);
    EXPECT_EQ(bmPopup->items().size(), 2U);
    bmPopup->setCurrentItem(0);
    bmPopup->acceptCurrent();
    EXPECT_EQ(app.activePath(), "/proj/src/main.cpp");

    // Toggling again on the same line removes the bookmark.
    app.workbench->toggleBookmark();
    EXPECT_EQ(app.workbench->bookmarks().size(), 1U);

    // 3. TODO tool window scans project files for TODO / FIXME (including when shown via ToolWindowManager)
    // and navigates on click or activation.
    app.window->toolWindows().show(kTodoToolWindow);
    auto* todoList = app.window->findChild<QListWidget*>(QStringLiteral("todoToolWindowList"));
    ASSERT_NE(todoList, nullptr);
    ASSERT_EQ(todoList->count(), 2);
    EXPECT_TRUE(todoList->item(0)->text().contains(QStringLiteral("TODO")));
    EXPECT_TRUE(todoList->item(1)->text().contains(QStringLiteral("FIXME")));
    emit todoList->itemClicked(todoList->item(1));
    EXPECT_EQ(app.activePath(), "/proj/src/todo_sample.cpp");
    EXPECT_EQ(app.window->tabs().currentEditor()->status().line, 3);
}

TEST_F(WorkbenchTest, NumberedBookmarksMnemonicPopupAndSelectInProjectView) {
    Ide& app = ide();
    openProject(app);

    ASSERT_TRUE(app.workbench->openFile("/proj/src/main.cpp", LinePosition{3, 1}).has_value());
    EXPECT_FALSE(app.workbench->numberedBookmark(1).has_value());
    EXPECT_TRUE(app.workbench->toggleNumberedBookmark(1));
    ASSERT_TRUE(app.workbench->numberedBookmark(1).has_value());
    EXPECT_EQ(app.workbench->numberedBookmark(1)->path, "/proj/src/main.cpp");
    EXPECT_EQ(app.workbench->numberedBookmark(1)->line, 3);

    // Move to another file, toggle bookmark 2 via the mnemonic popup, then jump back to bookmark 1.
    ASSERT_TRUE(app.workbench->openFile("/proj/src/util.cpp", LinePosition{2, 1}).has_value());
    ListPopup* mnemonic = app.workbench->showMnemonicBookmarkPopup();
    ASSERT_NE(mnemonic, nullptr);
    ASSERT_EQ(mnemonic->items().size(), 9U);
    mnemonic->setCurrentItem(1); // digit 2
    mnemonic->acceptCurrent();
    ASSERT_TRUE(app.workbench->numberedBookmark(2).has_value());
    EXPECT_EQ(app.workbench->numberedBookmark(2)->path, "/proj/src/util.cpp");
    EXPECT_EQ(app.workbench->numberedBookmark(2)->line, 2);

    EXPECT_TRUE(app.workbench->goToNumberedBookmark(1));
    EXPECT_EQ(app.activePath(), "/proj/src/main.cpp");
    EXPECT_EQ(app.window->tabs().currentEditor()->status().line, 3);

    // Select In reveals the active editor file in the File System tool window.
    ASSERT_TRUE(app.workbench->openFile("/proj/src/util.cpp").has_value());
    EXPECT_TRUE(app.workbench->selectInProjectView());
    EXPECT_TRUE(app.window->toolWindows().isVisible(kFileSystemToolWindow));
    EXPECT_EQ(app.workbench->fileSystemView()->selectedPath(), "/proj/src/util.cpp");
}

TEST_F(WorkbenchTest, RenameAndDeletePathRebindTabsDirtyDocumentsAndRecentFiles) {
    Ide& app = ide();
    openProject(app);
    ASSERT_TRUE(app.workbench->openFile("/proj/src/main.cpp").has_value());
    document::FileDocument* doc = app.documents->find("/proj/src/main.cpp");
    ASSERT_NE(doc, nullptr);
    edit(*doc, 0, 0, "// dirty buffer\n");
    ASSERT_TRUE(doc->dirty());

    // Rename dirty open file /proj/src/main.cpp -> /proj/src/app_main.cpp:
    // renames on disk, rebinds tab and SaveManager document without losing dirty buffer state.
    auto renamed = app.workbench->renamePath("/proj/src/main.cpp", "app_main.cpp");
    ASSERT_TRUE(renamed.has_value()) << renamed.error().describe();
    EXPECT_EQ(*renamed, "/proj/src/app_main.cpp");
    EXPECT_FALSE(memFs.exists("/proj/src/main.cpp").value_or(true));
    EXPECT_TRUE(memFs.exists("/proj/src/app_main.cpp").value_or(false));
    EXPECT_EQ(app.activePath(), "/proj/src/app_main.cpp");
    EXPECT_EQ(doc->path(), "/proj/src/app_main.cpp");
    EXPECT_TRUE(doc->dirty());
    EXPECT_EQ(doc->document().committedText().text(), "// dirty buffer\nint a;\nint b;\nint c;\nint d;\n");
    EXPECT_EQ(app.workbench->recentFiles().paths().front(), "/proj/src/app_main.cpp");

    // Delete dirty open file /proj/src/app_main.cpp:
    // removes from disk, closes tab without save prompt, and removes from recent files.
    auto deleted = app.workbench->deletePath("/proj/src/app_main.cpp");
    ASSERT_TRUE(deleted.has_value()) << deleted.error().describe();
    EXPECT_FALSE(memFs.exists("/proj/src/app_main.cpp").value_or(true));
    EXPECT_EQ(app.window->tabs().count(), 0);
    EXPECT_EQ(app.documents->find("/proj/src/app_main.cpp"), nullptr);
    EXPECT_TRUE(app.workbench->recentFiles().paths().empty());

    // Open and bookmark /proj/src/util.cpp, then close its tab and rename folder /proj/src -> /proj/source:
    // closed child files in recentFiles and bookmarks are remapped to /proj/source/util.cpp.
    ASSERT_TRUE(app.workbench->openFile("/proj/src/util.cpp").has_value());
    app.workbench->toggleBookmark();
    ASSERT_TRUE(app.window->tabs().close(app.window->tabs().indexOf("/proj/src/util.cpp")));
    auto renamedFolder = app.workbench->renamePath("/proj/src", "source");
    ASSERT_TRUE(renamedFolder.has_value()) << renamedFolder.error().describe();
    EXPECT_EQ(*renamedFolder, "/proj/source");
    EXPECT_EQ(app.workbench->recentFiles().paths().front(), "/proj/source/util.cpp");
    ASSERT_EQ(app.workbench->bookmarks().size(), 1U);
    EXPECT_EQ(app.workbench->bookmarks().front().path, "/proj/source/util.cpp");
}

TEST_F(WorkbenchTest, DeletePathAbortsBeforeDiskRemovalWhenTabCloseIsVetoed) {
    Ide& app = ide();
    openProject(app);
    ASSERT_TRUE(app.workbench->openFile("/proj/src/main.cpp").has_value());
    document::FileDocument* doc = app.documents->find("/proj/src/main.cpp");
    ASSERT_NE(doc, nullptr);
    edit(*doc, 0, 0, "// unsaved edit\n");
    ASSERT_TRUE(doc->dirty());
    ASSERT_NE(app.rig.editors.last, nullptr);
    app.rig.editors.last->allowClose = false;
    auto deleted = app.workbench->deletePath("/proj/src/main.cpp");
    ASSERT_FALSE(deleted.has_value());
    EXPECT_EQ(deleted.error().code(), ErrorCode::Cancelled);
    EXPECT_TRUE(memFs.exists("/proj/src/main.cpp").value_or(false));
    EXPECT_EQ(app.window->tabs().count(), 1);
    app.rig.editors.last->allowClose = true;
}

#ifdef _WIN32
TEST(WorkbenchWindows, CaseVariantsOpenOneDocument) {
    frost::test::ScratchDir scratch("workbench-case");
    const std::string file = scratch.join("Foo.cpp");
    ASSERT_TRUE(io::realFileSystem().writeFileAtomic(file, "int foo;\n").has_value());
    ManualClock clock;
    Ide app(io::realFileSystem(), clock, io::PathStyle::Windows, nullptr);
    ASSERT_TRUE(app.workbench->openFile(file).has_value());
    ASSERT_TRUE(app.workbench->openFile(scratch.join("foo.CPP")).has_value());
    EXPECT_EQ(app.window->tabs().count(), 1);
    EXPECT_EQ(app.manager->documents().size(), 1U);
    EXPECT_TRUE(app.activePath().ends_with("Foo.cpp")) << app.activePath();
}
#endif

TEST(WorkbenchInternal, PathExtensionUnderAndReservedDeviceValidation) {
    EXPECT_EQ(lowerExtension("/proj/App.SLNX"), QStringLiteral(".slnx"));
    EXPECT_EQ(lowerExtension("/proj/CMakeLists.txt"), QStringLiteral(".txt"));
    EXPECT_TRUE(lowerExtension("/proj/Makefile").isEmpty());

    EXPECT_TRUE(isUnder("/proj", "/proj/src/main.cpp"));
    EXPECT_TRUE(isUnder("/proj/", "/proj/src/main.cpp"));
    EXPECT_TRUE(isUnder(R"(C:\proj)", R"(C:\proj\src\main.cpp)"));
    EXPECT_FALSE(isUnder("", "/proj/a"));
    EXPECT_FALSE(isUnder("/proj", "/proj"));
    EXPECT_FALSE(isUnder("/proj", "/project/a"));

    EXPECT_TRUE(isReservedWindowsDeviceStem("CON"));
    EXPECT_TRUE(isReservedWindowsDeviceStem("prn"));
    EXPECT_TRUE(isReservedWindowsDeviceStem("Aux"));
    EXPECT_TRUE(isReservedWindowsDeviceStem("nul"));
    EXPECT_TRUE(isReservedWindowsDeviceStem("COM1"));
    EXPECT_TRUE(isReservedWindowsDeviceStem("lpt9"));
    EXPECT_FALSE(isReservedWindowsDeviceStem("COM10"));
    EXPECT_FALSE(isReservedWindowsDeviceStem("console"));
    EXPECT_FALSE(isReservedWindowsDeviceStem("main"));

    const QVariantMap withoutLine = fileData("/proj/src/main.cpp").toMap();
    EXPECT_EQ(withoutLine.value(QStringLiteral("kind")).toString(), QStringLiteral("file"));
    EXPECT_EQ(withoutLine.value(QStringLiteral("path")).toString(), QStringLiteral("/proj/src/main.cpp"));
    EXPECT_FALSE(withoutLine.contains(QStringLiteral("line")));

    const QVariantMap withLine = fileData("/proj/src/main.cpp", 12, 4).toMap();
    EXPECT_EQ(withLine.value(QStringLiteral("line")).toInt(), 12);
    EXPECT_EQ(withLine.value(QStringLiteral("column")).toInt(), 4);

    const QVariantMap defaultColumn = fileData("/proj/src/main.cpp", 7).toMap();
    EXPECT_EQ(defaultColumn.value(QStringLiteral("line")).toInt(), 7);
    EXPECT_EQ(defaultColumn.value(QStringLiteral("column")).toInt(), 1);
}

TEST_F(WorkbenchTest, ValidateNewItemTargetRejectsInvalidAndExistingNames) {
    Ide& app = ide();
    const nav::DocumentRegistry& docs = *app.documents;

    EXPECT_FALSE(validateNewItemTarget(memFs, docs, "", "file.cpp").has_value());
    EXPECT_FALSE(validateNewItemTarget(memFs, docs, "/proj/src", "").has_value());
    EXPECT_FALSE(validateNewItemTarget(memFs, docs, "/proj/src", " leading.cpp").has_value());
    EXPECT_FALSE(validateNewItemTarget(memFs, docs, "/proj/src", "trailing.cpp ").has_value());
    EXPECT_FALSE(validateNewItemTarget(memFs, docs, "/proj/src", "/abs.cpp").has_value());
    EXPECT_FALSE(validateNewItemTarget(memFs, docs, "/proj/src", "../escape.cpp").has_value());
    EXPECT_FALSE(validateNewItemTarget(memFs, docs, "/proj/src", "./dot.cpp").has_value());
    EXPECT_FALSE(validateNewItemTarget(memFs, docs, "/proj/src", "sub//file.cpp").has_value());
    EXPECT_FALSE(validateNewItemTarget(memFs, docs, "/proj/src", "badend.").has_value());
    EXPECT_FALSE(validateNewItemTarget(memFs, docs, "/proj/src", "bad<char>.cpp").has_value());
    EXPECT_FALSE(validateNewItemTarget(memFs, docs, "/proj/src", "CON.cpp").has_value());
    EXPECT_FALSE(validateNewItemTarget(memFs, docs, "/proj/src/main.cpp", "child.cpp").has_value());

    const auto existing = validateNewItemTarget(memFs, docs, "/proj/src", "main.cpp");
    ASSERT_FALSE(existing.has_value());
    EXPECT_EQ(existing.error().code(), ErrorCode::AlreadyExists);

    const auto valid = validateNewItemTarget(memFs, docs, "/proj/src", "sub/new_file.cpp");
    ASSERT_TRUE(valid.has_value()) << valid.error().describe();
    EXPECT_EQ(*valid, "/proj/src/sub/new_file.cpp");
}

TEST(WorkbenchInternal, ScannablePathsAndCommentTagsAreClassified) {
    EXPECT_FALSE(isTodoScannablePath(""));
    EXPECT_TRUE(isTodoScannablePath("/proj/CMakeLists.txt"));
    EXPECT_TRUE(isTodoScannablePath("/proj/Makefile"));
    EXPECT_TRUE(isTodoScannablePath("/proj/Dockerfile"));
    EXPECT_TRUE(isTodoScannablePath("/proj/src/main.cpp"));
    EXPECT_TRUE(isTodoScannablePath("/proj/src/header.HPP"));
    EXPECT_TRUE(isTodoScannablePath("/proj/scripts/run.ps1"));
    EXPECT_FALSE(isTodoScannablePath("/proj/build/main.cpp"));
    EXPECT_FALSE(isTodoScannablePath("/proj/node_modules/pkg/index.js"));
    EXPECT_FALSE(isTodoScannablePath("/proj/.git/config.txt"));
    EXPECT_FALSE(isTodoScannablePath("/proj/assets/icon.png"));
    EXPECT_FALSE(isTodoScannablePath("/proj/src/no_ext"));

    EXPECT_TRUE(hasCommentPrefixBefore("  // comment", 5));
    EXPECT_TRUE(hasCommentPrefixBefore("  /* block", 5));
    EXPECT_TRUE(hasCommentPrefixBefore("  # script", 4));
    EXPECT_TRUE(hasCommentPrefixBefore("  -- lua", 5));
    EXPECT_TRUE(hasCommentPrefixBefore("  <!-- html", 7));
    EXPECT_TRUE(hasCommentPrefixBefore("   * doc line", 5));
    EXPECT_TRUE(hasCommentPrefixBefore("   ; ini line", 5));
    EXPECT_FALSE(hasCommentPrefixBefore("int x = 1;", 4));

    const std::string tagTodo = std::string("TO") + "DO";
    const std::string tagFixme = std::string("FIX") + "ME";
    const std::string tagHack = std::string("HA") + "CK";
    const std::string tagBug = std::string("B") + "UG";
    const std::string tagUndone = std::string("UND") + "ONE";

    EXPECT_TRUE(mayContainTodoTag("// " + tagTodo + ": wire up"));
    EXPECT_TRUE(mayContainTodoTag("// " + tagFixme + " later"));
    EXPECT_TRUE(mayContainTodoTag("// " + tagHack + " around driver"));
    EXPECT_TRUE(mayContainTodoTag("// " + tagBug + ": off by one"));
    EXPECT_TRUE(mayContainTodoTag("// " + tagUndone + ": restore"));
    EXPECT_FALSE(mayContainTodoTag("int normalCode = 42;"));

    const auto hit1 = findTodoTag("  // " + tagTodo + "(M1): implement");
    ASSERT_TRUE(hit1.has_value());
    EXPECT_EQ(hit1->first, 5U);
    EXPECT_EQ(hit1->second, tagTodo);

    const auto hit2 = findTodoTag("  /* " + tagFixme + ": handle edge case */");
    ASSERT_TRUE(hit2.has_value());
    EXPECT_EQ(hit2->second, tagFixme);

    // Embedded inside an identifier is ignored.
    EXPECT_FALSE(findTodoTag("int MY_" + tagTodo + "_VALUE = 1;").has_value());
    // Secondary tag without comment prefix or colon is ignored.
    EXPECT_FALSE(findTodoTag("int x = 0; " + tagBug + " in name").has_value());
    // Secondary tag with colon or inside comment is matched.
    const auto hit3 = findTodoTag("int x = 0; // " + tagBug + " in branch");
    ASSERT_TRUE(hit3.has_value());
    EXPECT_EQ(hit3->second, tagBug);
    const auto hit4 = findTodoTag(tagHack + ": temporary workaround");
    ASSERT_TRUE(hit4.has_value());
    EXPECT_EQ(hit4->second, tagHack);

    sched::SimExecutor sim;
    auto snapshot = std::make_shared<const nav::ProjectFiles>("/proj");
    auto solSnapshot = std::make_shared<const std::vector<std::string>>(std::vector<std::string>{"/proj/a.cpp"});
    retireSnapshot(nullptr, snapshot);
    retireSolutionSnapshot(nullptr, solSnapshot);
    retireSnapshot(&sim, std::move(snapshot));
    retireSolutionSnapshot(&sim, std::move(solSnapshot));
    sim.runUntilIdle();
}

} // namespace
} // namespace frost::ui::test
