// SPDX-License-Identifier: Apache-2.0
//
// Workbench (frost/app/workbench.hpp): clangd and the independent project evaluation, start on
// solutionCompileCommandsChain, one start per project open (FND-9a), restart on a configuration
// switch or a moved CMake database, document sync, live diagnostics in Problems and the editors and
// the "clangd: indexing" background task (split from workbench_project.cpp, FND-12a).

#include "frost/app/workbench.hpp"
#include "frost/build/msbuild_locator.hpp"
#include "frost/core/log.hpp"
#include "frost/io/path.hpp"
#include "frost/lang/cl_command_lines_provider.hpp"
#include "frost/lang/clangd_service.hpp"
#include "frost/lang/cmake_compile_commands.hpp"
#include "frost/lang/compile_commands.hpp"
#include "frost/lang/msbuild_compile_commands.hpp"
#include "frost/lang/msvc_environment.hpp"
#include "frost/lang/unreal_compile_commands.hpp"
#include "frost/lang/uri.hpp"
#include "frost/project/cmake_compile_database.hpp"
#include "frost/project/project_model_cache.hpp"
#include "frost/sched/lane.hpp"
#include "frost/settings/keys.hpp"
#include "frost/ui/lang/editor_insight_binding.hpp"
#include "frost/ui/lang/language_controller.hpp"
#include "frost/ui/lang/resolve_context.hpp"
#include "frost/ui/toolwindows/build_controller.hpp"
#include "frost/ui/toolwindows/problems.hpp"
#include "frost/ui/toolwindows/solution_explorer.hpp"
#include "frost/ui/toolwindows/trust_dialog.hpp"
#include "frost/ui/tr.hpp"

#include "cmake_integration.hpp"
#include "engine_binding_integration.hpp"
#include "engine_integration.hpp"
#include "git_integration.hpp"
#include "language_bridge.hpp"
#include "language_registry_integration.hpp"
#include "standalone_build_backend.hpp"
#include "unity_control.hpp"
#include "unreal_build_backend.hpp"
#include "workbench_project_helpers.hpp"
#include <QCoreApplication>
#include <QDir>
#include <QStatusBar>
#include <QTimer>

#include <algorithm>
#include <array>
#include <cctype>
#include <chrono>
#include <format>
#include <functional>
#include <iterator>
#include <limits>
#include <unordered_set>
#include <utility>

namespace frost::app {

namespace {

constexpr std::string_view kLog = "workbench";

// Retain the service until its supervisor and process have finished stopping.
sched::Task<void> stopOwnedClangd(std::shared_ptr<lang::ClangdService> service, sched::Task<void> stopped) {
    (void)service;
    co_await std::move(stopped);
}

// CPP-3: rewrites the owned database (blocking I/O, so on a worker); retained by the task.
sched::Task<void> refreshOwnedCommands(std::shared_ptr<lang::CMakeCompileCommandsProvider> provider,
                                       QPointer<Workbench> self, std::uint64_t generation,
                                       std::function<void(Workbench&, std::uint64_t)> onRefreshed) {
    if (auto located = provider->locate(); !located) {
        log::warn(kLog, "the owned compile commands were not rewritten: {}", located.error().describe());
        co_return;
    }
    if (QCoreApplication* app = QCoreApplication::instance()) {
        QMetaObject::invokeMethod(
            app,
            [self, generation, onRefreshed = std::move(onRefreshed)] {
                if (self && onRefreshed)
                    onRefreshed(*self, generation);
            },
            Qt::QueuedConnection);
    }
    co_return;
}

sched::Task<void> stopOwnedProjectEvaluation(std::shared_ptr<lang::IndependentProjectEvaluation> service) {
    service->stopAndJoin();
    co_return;
}

// Ends the explorer's evaluation (and its ProjectHost) off the GUI thread.
sched::Task<void> stopOwnedSolutionEvaluation(std::shared_ptr<project::SolutionEvaluation> evaluation) {
    evaluation->stopAndJoin();
    co_return;
}

QString text(const char* source) { return ui::qtr("frost::app::Workbench", source); }

QString qs(std::string_view utf8) { return QString::fromUtf8(utf8.data(), static_cast<qsizetype>(utf8.size())); }

// A database directory name for `root`: its last component and a hash of its document key.
std::string cacheNameFor(std::string_view root) {
    const std::size_t slash = root.find_last_of("/\\");
    std::string name(slash == std::string_view::npos ? root : root.substr(slash + 1));
    std::ranges::replace_if(name, [](char c) { return !std::isalnum(static_cast<unsigned char>(c)); }, '_');
    return std::format("{}-{:016x}", name.empty() ? std::string("root") : name,
                       std::hash<std::string>{}(lang::documentKey(root)));
}

std::vector<std::string> workspaceFallbackIncludes(io::IFileSystem& fs, std::string_view root) {
    std::vector<std::string> flags;
    if (root.empty())
        return flags;
    flags.push_back("-I" + std::string(root));
    for (const std::string_view sub : {"include", "src"}) {
        if (auto dir = io::joinPath(root, sub)) {
            auto status = fs.status(*dir);
            if (status && status->type == io::FileType::Directory)
                flags.push_back("-I" + std::move(*dir));
        }
    }
    return flags;
}

bool isUnambiguousCppExtension(std::string_view extension) noexcept {
    static constexpr std::array<std::string_view, 13> kCpp{".cc",  ".cpp", ".cxx", ".c++", ".cppm", ".ixx", ".hh",
                                                           ".hpp", ".hxx", ".h++", ".inl", ".ipp",  ".tpp"};
    return std::ranges::find(kCpp, extension) != kCpp.end();
}

[[maybe_unused]] bool isCppHeaderExtension(std::string_view extension) noexcept {
    static constexpr std::array<std::string_view, 8> kHeaders{".h",   ".hh",  ".hpp", ".hxx",
                                                              ".h++", ".inl", ".ipp", ".tpp"};
    return std::ranges::find(kHeaders, extension) != kHeaders.end();
}

constexpr std::uint64_t kHeaderFallbackProbeBytes = 4096U;

bool textLooksLikeCpp(std::string_view source) noexcept {
    for (const std::string_view marker : {"std::", "namespace ", "class ", "template<", "template <", "constexpr "}) {
        if (source.find(marker) != std::string_view::npos)
            return true;
    }
    return false;
}

bool snapshotLooksLikeCppHeader(const text::Snapshot& snapshot) {
    const ByteOffset end = std::min(snapshot.size(), ByteOffset{kHeaderFallbackProbeBytes});
    return textLooksLikeCpp(snapshot.text(text::ByteRange{ByteOffset{0}, end}));
}

lang::CompileCommand buildFallbackCompileCommand(io::IFileSystem& fs, std::string_view projectRoot,
                                                 std::string_view path, [[maybe_unused]] std::string_view ext) {
    lang::CompileCommand fallback;
    fallback.directory = projectRoot.empty() ? std::string(io::parentPath(path)) : std::string(projectRoot);
    fallback.file = std::string(path);
    if constexpr (io::kNativePathStyle == io::PathStyle::Windows) {
        fallback.arguments = {"clang-cl", "/std:c++20", "/TP"};
    } else {
        fallback.arguments = {"clang++", "-std=c++20"};
        if (isCppHeaderExtension(ext)) {
            fallback.arguments.emplace_back("-x");
            fallback.arguments.emplace_back("c++-header");
        }
    }
    for (std::string& includeFlag : workspaceFallbackIncludes(fs, projectRoot))
        fallback.arguments.push_back(std::move(includeFlag));
    fallback.arguments.emplace_back(path);
    return fallback;
}

// Tracks per-(clangd generation, restart count) fallback probes and OverlayCDB entries on Workbench.
class ClangdFallbackTracker final : public QObject {
public:
    explicit ClangdFallbackTracker(QObject* parent) : QObject(parent) {
        setObjectName(QStringLiteral("_frostClangdFallbackTracker"));
    }
    std::uint64_t generation = 0;
    unsigned restarts = 0;
    std::unordered_set<std::string> probedKeys;
    std::unordered_set<std::string> overlaidKeys;

    void syncGeneration(std::uint64_t currentGeneration, unsigned currentRestarts) {
        if (generation != currentGeneration || restarts != currentRestarts) {
            generation = currentGeneration;
            restarts = currentRestarts;
            probedKeys.clear();
            overlaidKeys.clear();
        }
    }
    void reset(std::uint64_t currentGeneration, unsigned currentRestarts = 0) {
        generation = currentGeneration;
        restarts = currentRestarts;
        probedKeys.clear();
        overlaidKeys.clear();
    }
};

ClangdFallbackTracker& fallbackTracker(Workbench& workbench, std::uint64_t generation, unsigned restarts = 0) {
    auto* tracker = static_cast<ClangdFallbackTracker*>(
        workbench.findChild<QObject*>(QStringLiteral("_frostClangdFallbackTracker"), Qt::FindDirectChildrenOnly));
    if (tracker == nullptr)
        tracker = new ClangdFallbackTracker(&workbench);
    tracker->syncGeneration(generation, restarts);
    return *tracker;
}

bool pushCppFallbackOnce(Workbench& workbench, io::IFileSystem& fs, std::string_view projectRoot,
                         lang::ClangdService& clangd, std::uint64_t generation, DocumentEditorView& view,
                         bool usesFallback) {
    auto& tracker = fallbackTracker(workbench, generation, clangd.restarts());
    const std::string key = lang::documentKey(view.path());
    if (!usesFallback) {
        tracker.probedKeys.insert(key);
        return false;
    }
    if (!tracker.probedKeys.insert(key).second)
        return false;
    const std::string ext = extensionOf(view.path());
    const bool cppFile = isUnambiguousCppExtension(ext) ||
                         (ext == ".h" && snapshotLooksLikeCppHeader(view.document().document().text()));
    if (!cppFile)
        return false;
    const lang::CompileCommand fallback = buildFallbackCompileCommand(fs, projectRoot, view.path(), ext);
    if (clangd.notify("workspace/didChangeConfiguration", lang::compilationDatabaseChange(fallback))) {
        tracker.overlaidKeys.insert(key);
        return true;
    }
    return false;
}

} // namespace

// --- clangd ---

void Workbench::stopProjectEvaluation() {
    if (m_streamedProjects) {
        m_streamedProjects->invalidate();
        m_streamedProjects.reset();
    }
    std::erase_if(m_retiredProjectEvaluations, [](auto& stopped) {
        if (!stopped.ready())
            return false;
        stopped.join();
        return true;
    });
    m_evaluatedSolution.reset();
    m_evaluatedFrom.reset();
    m_evaluatedGeneration = 0;
    if (m_explorer)
        m_explorer->setEvaluationBanner({});
    if (m_solutionEvaluation) {
        auto evaluation = std::move(m_solutionEvaluation);
        evaluation->requestStop();
        m_retiredProjectEvaluations.push_back(
            m_pool->spawn(sched::Lane::Background, stopOwnedSolutionEvaluation(std::move(evaluation))));
    }
    if (!m_projectEvaluation)
        return;
    auto old = std::move(m_projectEvaluation);
    old->requestStop();
    m_retiredProjectEvaluations.push_back(
        m_pool->spawn(sched::Lane::Background, stopOwnedProjectEvaluation(std::move(old))));
}

void Workbench::startProjectEvaluation(const std::string& root) {
    if (m_shutDown)
        return;
    if (m_buildService->projectEditInProgress()) {
        m_projectEvaluationDeferred = true;
        return;
    }
    m_projectEvaluationDeferred = false;
    if (m_explorer) {
        m_explorer->endSpeedSearch();
        if (m_solution)
            m_explorer->setSolution(m_solution);
    }
    stopProjectEvaluation();
    const auto admission = m_services.trust.snapshot(root);
    // The trust watcher must observe this revision even when the solution model stays static.
    m_projectTrustRevision = admission.revision;
    if (m_solution && m_solution->approximate())
        return; // Trust does not make Linux static parsing into an MSBuild evaluation.
    std::string configuration;
    if (const auto active = m_build->activeConfigurationIndex(); active && *active < m_build->configurations().size())
        configuration = m_build->configurations()[*active].name();
    const auto locateMsBuild = [launcher = &m_services.launcher, fs = &m_services.fs]() -> Result<std::string> {
        auto instance = build::findMsBuild(*launcher, *fs);
        if (!instance)
            return std::unexpected(std::move(instance.error()));
        if (instance->msbuildPath.empty())
            return fail(ErrorCode::NotFound, instance->displayName + " has no MSBuild.exe");
        return instance->msbuildPath;
    };
    const auto trustedNow = [trust = &m_services.trust, root, revision = admission.revision] {
        const auto current = trust->snapshot(root);
        return current.trusted && current.revision == revision;
    };
    // SLN-2: the Solution Explorer's items from ProjectHost (MSBuild.exe when it is unavailable).
    if (m_solution && admission.trusted && m_options.projectHost) {
        project::SolutionEvaluationOptions evaluation;
        evaluation.hostPath = m_options.projectEditHostPath;
        if (evaluation.hostPath.empty())
            evaluation.hostPath = QDir(QCoreApplication::applicationDirPath())
                                      .filePath(QStringLiteral("project-host/ProjectHostVsProbe.exe"))
                                      .toStdString();
        if (auto normalized = io::normalizePath(evaluation.hostPath))
            evaluation.hostPath = std::move(*normalized);
        const auto settings = m_services.settings.snapshot();
        evaluation.msbuildPath =
            !m_options.msbuildPath.empty() ? m_options.msbuildPath : settings->get(settings::key::toolsMsbuildPath);
        evaluation.locateMsBuild = locateMsBuild;
        evaluation.configuration = configuration;
        evaluation.trusted = trustedNow;
        // SLN-4: MSBuild's model of each project configuration kept between sessions, per solution.
        if (!m_options.compileCommandsCache.empty())
            if (auto directory = io::joinPath(m_options.compileCommandsCache, cacheNameFor(root) + "/project-model"))
                evaluation.cache = std::make_shared<project::ProjectModelCache>(m_services.fs, std::move(*directory));
        // SLN-5: clangd's commands from MSBuild's own GetClCommandLines (startClangd's provider).
        evaluation.clCommandLines = m_options.clangd;
        m_solutionEvaluation = std::make_shared<project::SolutionEvaluation>(m_services.launcher, m_services.fs,
                                                                             m_solution, std::move(evaluation));
    }
    /* The independent MSBuild.exe evaluation feeds clangd and the explorer only without ProjectHost's:
     * with it, clangd takes GetClCommandLines (SLN-5) and, should ProjectHost fail, the chain's own
     * MSBuild provider, so the solution's projects are not evaluated twice at once. */
    if (!m_solution || !admission.trusted || m_options.compileCommandsCache.empty() || m_solutionEvaluation)
        return;
    auto cache = io::joinPath(m_options.compileCommandsCache, cacheNameFor(root));
    if (!cache)
        return;
    m_streamedProjects = std::make_shared<lang::StreamedProjectContexts>(m_commandsRetirement, m_solution);
    lang::MsBuildProviderOptions options;
    options.retirement = m_commandsRetirement;
    options.streamedProjects = m_streamedProjects;
    options.configuration = configuration;
    const auto settings = m_services.settings.snapshot();
    options.msbuildPath =
        !m_options.msbuildPath.empty() ? m_options.msbuildPath : settings->get(settings::key::toolsMsbuildPath);
    options.locateMsBuild = locateMsBuild;
    options.trusted = trustedNow;
    options.fallback.configuration = options.configuration;
    m_projectEvaluation = std::make_shared<lang::IndependentProjectEvaluation>(m_services.launcher, m_services.fs,
                                                                               m_solution, *cache, std::move(options));
}

std::shared_ptr<const project::SolutionModel> Workbench::explorerSolutionModel() {
    const auto trust = m_services.trust.snapshot(m_projectRoot);
    if (!m_solution || !trust.trusted || trust.revision != m_projectTrustRevision)
        return m_solution;
    if (m_solutionEvaluation) {
        // Re-composed only when the evaluation published something new or the static model was
        // reloaded (an edit, a file-system change); otherwise the explorer keeps its model.
        const auto status = m_solutionEvaluation->status();
        if (m_evaluatedFrom != m_solution || m_evaluatedGeneration != status.generation) {
            m_evaluatedFrom = m_solution;
            m_evaluatedGeneration = status.generation;
            m_evaluatedSolution.reset();
            if (auto results = m_solutionEvaluation->results(); !results.empty()) {
                auto loaded = project::SolutionModel::load(m_services.fs, m_solution->path(),
                                                           {.cppHierarchy = m_cppHierarchyMode,
                                                            .unloadedProjectPaths = m_unloadedProjectPaths,
                                                            .evaluated = std::move(results)});
                if (loaded)
                    m_evaluatedSolution = std::make_shared<const project::SolutionModel>(std::move(*loaded));
                else
                    log::warn(kLog, "solution evaluation: {}", loaded.error().describe());
            }
        }
        if (m_evaluatedSolution)
            return m_evaluatedSolution;
    }
    if (m_streamedProjects) {
        if (auto evaluated = m_streamedProjects->modelSnapshot())
            return evaluated;
    }
    return m_solution;
}

QString Workbench::solutionEvaluationBanner() const {
    if (!m_solutionEvaluation)
        return {};
    const auto status = m_solutionEvaluation->status();
    // The truth rule: say which evaluator the items come from when it is not ProjectHost.
    if (!status.msbuildProblem.empty())
        return text("The projects are not evaluated (%1). The Solution Explorer shows the project files as written; "
                    "items that property sheets or conditions add are missing.")
            .arg(qs(status.msbuildProblem));
    if (!status.projectHostProblem.empty())
        return text("ProjectHost is unavailable (%1). MSBuild.exe evaluates the projects instead.")
            .arg(qs(status.projectHostProblem));
    return {};
}

void Workbench::startClangd(const std::string& root) {
    if (m_shutDown)
        return;
    const auto clangdAdmission = m_services.trust.snapshot(root);
    if (!clangdAdmission.trusted) {
        // The current database providers can forward workspace-controlled compile commands.
        // Keep syntax support without starting a compiler tool until the workspace is trusted.
        stopClangd();
        return;
    }
    if (m_buildService->projectEditInProgress()) {
        m_projectEvaluationDeferred = true;
        return;
    }
    stopClangd();
    if (!m_options.clangd) {
        return;
    }
    m_clangdTrusted = true;
    const auto snapshot = m_services.settings.snapshot();
    Result<lang::ClangdLocation> found =
        lang::findClangd(m_services.fs, lang::defaultClangdSearch(lang::configuredClangdPath(*snapshot)));
    if (!found) {
        log::info(kLog, "no clangd, code insight is off: {}", found.error().describe());
        // The truth rule (ADR 0078): no C++ results without clangd, and the user is told why, once
        // per project (as for LuaLS), not only in the log.
        if (m_clangdUnavailableNotifiedRoot != root) {
            m_clangdUnavailableNotifiedRoot = root;
            notify(text("C++ language server unavailable"),
                   qs(std::format("{}. C++ diagnostics, completion, navigation and the Structure view are off until "
                                  "clangd {} is installed (tools/bootstrap) or Settings > Tools names a clangd "
                                  "executable.",
                                  found.error().message(), lang::pinnedLlvmVersion())),
                   ui::NotificationKind::Warning);
        }
        return;
    }
    if (!m_reactor) {
        Result<std::unique_ptr<io::Reactor>> reactor = io::Reactor::create(io::ReactorOptions{1, "frost-clangd-io"});
        if (!reactor) {
            notify(text("clangd cannot start"), qs(reactor.error().message()), ui::NotificationKind::Warning);
            return;
        }
        m_reactor = std::move(*reactor);
    }

    // ADR 0041's order: an existing compile_commands.json, then MSBuild's evaluation (a trusted
    // solution, Windows), then the commands synthesized from the projects.
    std::optional<std::string> cache;
    if (!m_options.compileCommandsCache.empty()) {
        if (Result<std::string> joined = io::joinPath(m_options.compileCommandsCache, cacheNameFor(root)); joined) {
            cache = std::move(*joined);
        }
    }
    if (m_unreal) {
        if (m_unreal->compileDatabase().empty()) {
            notify(text("Unreal code insight"),
                   text("Select a generated compilation database for the current UBT profile from the Unreal menu. No "
                        "target flags are inferred."),
                   ui::NotificationKind::Info);
            return;
        }
        if (!cache) {
            notify(text("Unreal code insight"), text("An IDE compilation-database cache must be configured."),
                   ui::NotificationKind::Warning);
            return;
        }
        const auto trust = m_services.trust.snapshot(root);
        m_compileCommands = std::make_shared<lang::UnrealCompileCommandsProvider>(
            m_services.fs, m_services.trust,
            lang::UnrealCompileDatabaseSelection{m_unreal->model().projectFile, m_unreal->compileDatabase(),
                                                 m_unreal->configurationIdentity()},
            *cache, trust.revision);
    } else if (m_cmake) {
        m_clangdCMakeState = cmakeClangdState(m_services.fs, m_cmake->service());
        std::weak_ptr<build::CMakeService> service = m_cmake->sharedService();
        if (cache) {
            // CPP-3: one directory of the IDE's per configuration, never the build tree (shards).
            m_cmakeCommands = std::make_shared<lang::CMakeCompileCommandsProvider>(m_services.fs, *cache, [service] {
                const auto current = service.lock();
                return current ? cmakeCompileCommandsInput(*current) : lang::CMakeCompileCommandsInput{};
            });
            m_compileCommands = m_cmakeCommands;
        } else {
            m_compileCommands = std::make_shared<lang::BuildDirectoryCompileCommandsProvider>(m_services.fs, [service] {
                const auto current = service.lock();
                return current ? current->activeBuildDirectory() : std::string();
            });
        }
    } else if (m_standalone && m_standalone->model().database) {
        // An explicit standalone model pins clangd to the discovered database, rather than a
        // stale database in another conventional build directory. This provider rereads existence.
        m_compileCommands = std::make_shared<lang::BuildDirectoryCompileCommandsProvider>(
            m_services.fs,
            [directory = std::string(io::parentPath(*m_standalone->model().database))] { return directory; });
    } else if (m_solution && cache) {
        lang::MsBuildProviderOptions options;
        options.retirement = m_commandsRetirement;
        if (const std::optional<std::size_t> active = m_build->activeConfigurationIndex();
            active && *active < m_build->configurations().size()) {
            options.configuration = m_build->configurations()[*active].name();
        }
        options.msbuildPath =
            !m_options.msbuildPath.empty() ? m_options.msbuildPath : snapshot->get(settings::key::toolsMsbuildPath);
        options.locateMsBuild = [launcher = &m_services.launcher, fs = &m_services.fs]() -> Result<std::string> {
            Result<build::VsInstance> instance = build::findMsBuild(*launcher, *fs);
            if (!instance) {
                return std::unexpected(std::move(instance.error()));
            }
            if (instance->msbuildPath.empty()) {
                return fail(ErrorCode::NotFound, instance->displayName + " has no MSBuild.exe");
            }
            return instance->msbuildPath;
        };
        const auto admission = m_services.trust.snapshot(root);
        options.trusted = [trust = &m_services.trust, root, revision = admission.revision] {
            const auto current = trust->snapshot(root);
            return current.trusted && current.revision == revision;
        };
        options.fallback.configuration = options.configuration;
        if constexpr (io::kNativePathStyle == io::PathStyle::Windows) {
            options.msvc = [launcher = &m_services.launcher, fs = &m_services.fs] {
                return lang::findMsvcEnvironment(*launcher, *fs);
            };
        }
        // SLN-5: one owned database per solution configuration from GetClCommandLines, ahead of
        // the evaluated and synthesized ones (which still answer when ProjectHost is unavailable).
        std::shared_ptr<lang::ICompileCommandsProvider> clCommandLines;
        const std::string configurationName = options.configuration.empty() && !m_solution->configurations().empty()
                                                  ? m_solution->configurations().front().name()
                                                  : options.configuration;
        if (m_solutionEvaluation)
            if (auto directory =
                    io::joinPath(*cache, "clcommandlines/" + lang::configurationDirectoryName(configurationName)))
                clCommandLines = std::make_shared<lang::ClCommandLinesCompileCommandsProvider>(
                    m_services.fs, m_solutionEvaluation, std::move(*directory));
        m_compileCommands =
            lang::solutionCompileCommandsChain(m_services.launcher, m_services.fs, m_solution, root, *cache,
                                               std::move(options), m_projectEvaluation, std::move(clCommandLines));
    } else {
        m_compileCommands = std::make_shared<lang::ExistingCompileCommandsProvider>(m_services.fs, root);
    }

    if (!m_resourceGovernor) {
        m_resourceGovernor = std::make_shared<sched::ResourceGovernor>();
    }
    const bool buildActive = (m_buildService && m_buildService->state() == build::BuildState::Running) ||
                             (m_cmake && m_cmake->service().state() == build::BuildState::Running);
    m_resourceGovernor->setLegActive(sched::HeavyLegKind::Build, buildActive);

    lang::ClangdServiceOptions options;
    options.clangdPath = found->path;
    options.requireFrostPlatform = found->origin == lang::ClangdOrigin::BundledFrost;
    options.workspaceRoot = root;
    options.launch.jobs = m_options.clangdJobs;
    if (!m_options.clangdLogLevel.empty())
        options.launch.logLevel = m_options.clangdLogLevel;
    options.onLog = m_options.clangdLog;
    options.launch.trusted = true;
    options.launchAllowed = [trust = &m_services.trust, root, revision = clangdAdmission.revision] {
        const auto current = trust->snapshot(root);
        return current.trusted && current.revision == revision;
    };
    options.compileCommands = m_compileCommands;
    options.requireCompileCommands = m_unreal != nullptr;
    if (const auto includes = workspaceFallbackIncludes(m_services.fs, root); !includes.empty()) {
        lang::Json fallbackFlags = lang::Json::array();
        for (const std::string& flag : includes)
            fallbackFlags.push(flag);
        options.initializationOptions = lang::Json::object().set("fallbackFlags", std::move(fallbackFlags));
    }
    const auto generation = m_clangdGeneration;
    // The owned server supervisors are joined before Workbench's QObject base is destroyed;
    // this worker callback only posts, and the queued GUI callback rechecks the controller.
    options.onLifecycle = [self = QPointer<Workbench>(this), generation] {
        if (QCoreApplication* app = QCoreApplication::instance())
            QMetaObject::invokeMethod(
                app,
                [self, generation] {
                    if (!self || self->m_clangdGeneration != generation)
                        return;
                    if (self->m_engineBindings)
                        self->m_engineBindings->cancel();
                    if (self->m_language)
                        self->m_language->structureChanged();
                    // Reads the new server's database for languageReadiness before anyone asks, under
                    // the spelling clangdUsesFallbackFlags looks it up by (normalised <dir>/name).
                    if (!self->m_clangd || self->m_clangd->state() != lang::ClangdState::Running) {
                        const unsigned restarts = self->m_clangd ? self->m_clangd->restarts() : 0U;
                        fallbackTracker(*self, generation, restarts).reset(generation, restarts);
                        return;
                    }
                    if (const auto location = self->m_clangd->compileCommands()) {
                        auto joined = io::joinPath(location->directory, "compile_commands.json");
                        if (auto file = joined ? io::normalizePath(*joined) : joined)
                            (void)self->compileDatabaseState(*file);
                    }
                    auto& tracker = fallbackTracker(*self, generation, self->m_clangd->restarts());
                    for (const std::string& overlaid : tracker.overlaidKeys) {
                        if (self->clangdUsesFallbackFlags(overlaid) == false) {
                            log::info(kLog,
                                      "real compile commands appeared for fallback-overlaid file: restarting clangd");
                            self->restartClangd();
                            return;
                        }
                    }
                    for (DocumentEditorView* view : self->m_editors->uniqueDocumentViews()) {
                        if (!isCFamilySource(view->path()))
                            continue;
                        pushCppFallbackOnce(*self, self->m_services.fs, self->m_projectRoot, *self->m_clangd,
                                            generation, *view, self->clangdUsesFallbackFlags(view->path()) == true);
                    }
                },
                Qt::QueuedConnection);
    };
    // Called on clangd's threads; dispatch via QCoreApplication and re-check QPointer on the GUI thread.
    options.onProgress = [self = QPointer<Workbench>(this), generation](const lang::ClangdProgress& progress) {
        if (QCoreApplication* app = QCoreApplication::instance())
            QMetaObject::invokeMethod(
                app,
                [self, generation, progress] {
                    if (self && generation == self->m_clangdGeneration)
                        self->onClangdProgress(progress);
                },
                Qt::QueuedConnection);
    };
    m_clangd = std::make_shared<lang::ClangdService>(m_services.launcher, io::AsyncContext{*m_reactor, *m_pool},
                                                     std::move(options));
    lang::setResourceGovernor(*m_clangd, m_resourceGovernor);
    m_clangdListener = m_clangd->diagnostics().addListener(
        [self = QPointer<Workbench>(this), generation](const lang::FileDiagnostics& diagnostics) {
            if (QCoreApplication* app = QCoreApplication::instance())
                QMetaObject::invokeMethod(
                    app,
                    [self, generation, file = diagnostics.file] {
                        if (self && generation == self->m_clangdGeneration)
                            self->onLiveDiagnostics(file);
                    },
                    Qt::QueuedConnection);
        });
    if (auto started = m_clangd->start(); !started) {
        notify(text("clangd cannot start"), qs(started.error().message()), ui::NotificationKind::Warning);
        stopClangd();
        return;
    }
    m_bridge->setServer(m_clangd);
    for (DocumentEditorView* view : m_editors->uniqueDocumentViews())
        syncClangdDocument(*view);
    for (DocumentEditorView* view : m_editors->views()) {
        if (isCFamilySource(view->path()) && view == currentView()) {
            auto* binding = new ui::lang::EditorInsightBinding(view->editor(), {*m_bridge, *m_pool});
            configureUnityInsights(*binding);
            binding->setCodeVisionEnabled(true);
            binding->attach(*m_clangd);
        }
    }
    m_language->structureChanged();
    updateResolveContext();
}

void Workbench::restartClangd() {
    // A configuration switch: other flags, so another database (the chain regenerates it).
    if (hasProject()) {
        log::info(kLog, "the configuration or trust of the project changed: clangd restarts");
        startClangd(m_projectRoot);
    }
}

void Workbench::restartClangdIfCMakeStateChanged() {
    if (!m_cmake || !m_options.clangd)
        return;
    const bool trusted = m_services.trust.isTrusted(m_projectRoot);
    if (!m_clangd) {
        if (trusted && !m_clangdTrusted && m_clangdDeferredRoot.empty())
            restartClangd();
        return;
    }
    const std::string state = cmakeClangdState(m_services.fs, m_cmake->service());
    if (state == m_clangdCMakeState && trusted == m_clangdTrusted) {
        // Same build directory, database present or absent as before, same trust: clangd already
        // reads it with the right launch flags.
        log::info(kLog, "the CMake model changed; clangd's compile commands did not, so it keeps running");
        refreshOwnedCompileCommands(); // A reconfigure may have changed the commands in place.
        updateResolveContext();
        return;
    }
    /* R0 follow-up 10: a profile switch to a never-configured build directory starts its configure
     * before setActiveProfile returns, and its reply is read on the service thread afterwards
     * (modelLoading()). Restarting while either is pending would run clangd without a database
     * and once more when the configure writes it, so clangd keeps the old database until the read
     * and the configure end: the configure's publication restarts clangd once, and when it writes
     * no database the trust watch restarts it once the service is idle. modelLoading is read
     * first: the read may start the configure as it ends. A trust change does not wait (its launch
     * flags apply at once), and neither does a job held in NeedsTrust: it runs nothing until the
     * user answers, which may be never. */
    const bool loading = m_cmake->service().modelLoading();
    const build::BuildState job = m_cmake->service().state();
    if (trusted == m_clangdTrusted && !state.ends_with(kCMakeDatabasePresent) &&
        (loading || (job != build::BuildState::Idle && job != build::BuildState::NeedsTrust))) {
        log::info(kLog, "the CMake compile commands moved ({} -> {}); clangd waits for the running CMake job",
                  m_clangdCMakeState, state);
        return;
    }
    if (trusted != m_clangdTrusted)
        log::info(kLog, "the project's trust changed ({} -> {}): clangd restarts with the new launch flags",
                  m_clangdTrusted, trusted);
    else
        log::info(kLog, "the CMake compile commands moved ({} -> {}): clangd restarts", m_clangdCMakeState, state);
    restartClangd();
}

void Workbench::refreshOwnedCompileCommands() {
    if (!m_cmakeCommands || !m_clangd)
        return;
    std::erase_if(m_retiredClangd, [](auto& task) {
        if (!task.ready())
            return false;
        task.join();
        return true;
    });
    const auto generation = m_clangdGeneration;
    m_retiredClangd.push_back(m_pool->spawn(
        sched::Lane::Background,
        refreshOwnedCommands(
            m_cmakeCommands, QPointer<Workbench>(this), generation, [](Workbench& wb, std::uint64_t expectedGen) {
                if (!wb.m_clangd || wb.m_clangdGeneration != expectedGen)
                    return;
                auto& tracker = fallbackTracker(wb, expectedGen, wb.m_clangd->restarts());
                if (tracker.overlaidKeys.empty())
                    return;
                if (const auto location = wb.m_clangd->compileCommands()) {
                    auto joined = io::joinPath(location->directory, "compile_commands.json");
                    if (auto file = joined ? io::normalizePath(*joined) : joined)
                        (void)wb.compileDatabaseState(*file);
                }
                for (const std::string& overlaid : tracker.overlaidKeys) {
                    if (wb.clangdUsesFallbackFlags(overlaid) == false) {
                        log::info(kLog, "refreshed compile commands cover fallback-overlaid file: restarting "
                                        "clangd");
                        wb.restartClangd();
                        return;
                    }
                }
            })));
}

void Workbench::attachResolveContext() {
    if (!m_window)
        return;
    auto* button = new ui::lang::ResolveContextButton(m_window->statusBar());
    m_window->statusBar()->addPermanentWidget(button);
    m_resolveContext = button;
    connect(
        button, &ui::lang::ResolveContextButton::contextChosen, this, [this, button](const QString& file, int index) {
            const QStringList targets = button->targets();
            chooseResolveContext(file.toStdString(),
                                 index >= 0 && index < targets.size() ? targets[index].toStdString() : std::string());
        });
}

void Workbench::updateResolveContext() {
    auto* button = qobject_cast<ui::lang::ResolveContextButton*>(m_resolveContext.data());
    if (button == nullptr)
        return;
    DocumentEditorView* view = currentView();
    if (!view || !m_cmake || !m_cmakeCommands || !m_clangd || !isCFamilySource(view->path())) {
        button->hideContexts();
        return;
    }
    const lang::CMakeCompileCommandsInput input = cmakeCompileCommandsInput(m_cmake->service());
    if (!input.model || !lang::cmakeModelDescribes(*input.model, input.buildDirectory, input.configuration)) {
        button->hideContexts();
        return;
    }
    // A file only one target lists has one context; the selector is for shared headers and sources.
    const std::vector<std::size_t> owners = project::cmakeTargetsListing(*input.model, view->path());
    if (owners.size() < 2) {
        button->hideContexts();
        return;
    }
    const std::string chosen = m_cmakeCommands->context(view->path());
    QStringList names;
    int current = -1;
    for (const std::size_t owner : owners) {
        const std::string& name = input.model->targets[owner].name;
        if (name == chosen)
            current = static_cast<int>(names.size());
        names.push_back(qs(name));
    }
    button->showContexts(qs(view->path()), names, current);
}

void Workbench::chooseResolveContext(const std::string& file, const std::string& target) {
    if (!m_cmake || !m_cmakeCommands)
        return;
    if (auto saved = m_cmakeCommands->setContext(file, target); !saved)
        log::warn(kLog, "the resolve context of {} was not saved: {}", file, saved.error().describe());
    log::info(kLog, "resolve context of {}: {}", file, target.empty() ? std::string("automatic") : target);
    const auto model = m_cmake->service().model();
    const auto command = model && !target.empty() ? m_cmakeCommands->contextCommand(*model, file) : std::nullopt;
    /* A running clangd takes a chosen command at once (compilationDatabaseChanges reparses the open
     * file) and the owned database keeps it for the background index and later starts. clangd's
     * overlay cannot forget a command, so Automatic, or a choice clangd could not take, restarts
     * it on the rewritten database (its start rewrites it before launching). */
    if (command && m_clangd &&
        m_clangd->notify("workspace/didChangeConfiguration", lang::compilationDatabaseChange(*command))) {
        refreshOwnedCompileCommands();
        return;
    }
    restartClangd();
}

std::string Workbench::clangdCMakeStateNow() const {
    return m_cmake ? cmakeClangdState(m_services.fs, m_cmake->service()) : std::string();
}

void Workbench::resumeDeferredClangd(bool retryUntilIdle) {
    if (m_clangdDeferredRoot.empty())
        return;
    if (m_shutDown || !m_cmake || m_clangdDeferredRoot != m_projectRoot) {
        m_clangdDeferredRoot.clear();
        QObject::disconnect(m_clangdDeferral);
        return;
    }
    if (m_cmake->service().state() != build::BuildState::Idle) {
        // The controller can report Idle (or the model) just before the service's own state does.
        if (retryUntilIdle)
            QTimer::singleShot(std::chrono::milliseconds(50), this, [this] { resumeDeferredClangd(true); });
        return;
    }
    const std::string root = std::exchange(m_clangdDeferredRoot, {});
    QObject::disconnect(m_clangdDeferral);
    log::info(kLog, "the CMake configure of {} ended: clangd starts", root);
    startClangd(root);
}

void Workbench::stopClangd() {
    m_cppIndexStop.request_stop();
    ++m_cppIndexGeneration;
    if (m_engineBindings)
        m_engineBindings->cancel();
    m_clangdDeferredRoot.clear();
    QObject::disconnect(m_clangdDeferral);
    m_clangdCMakeState.clear();
    m_clangdTrusted = false;
    ++m_clangdGeneration;
    fallbackTracker(*this, m_clangdGeneration).reset(m_clangdGeneration);
    std::erase_if(m_retiredClangd, [](auto& stopped) {
        if (!stopped.ready())
            return false;
        stopped.join();
        return true;
    });
    if (!m_clangd) {
        return;
    }
    m_language->structureChanged();
    for (DocumentEditorView* view : m_editors->views()) {
        if (isCFamilySource(view->path()))
            delete view->editor().findChild<ui::lang::EditorInsightBinding*>();
    }
    m_bridge->setServer(nullptr);
    m_clangd->diagnostics().removeListener(m_clangdListener);
    m_clangdListener = 0;
    auto old = std::move(m_clangd);
    auto stopped = old->stop(); // Signal even when the only pool worker is inside evaluation.
    m_retiredClangd.push_back(
        m_pool->spawn(sched::Lane::Background, stopOwnedClangd(std::move(old), std::move(stopped))));
    m_compileCommands.reset();
    m_cmakeCommands.reset();
    updateResolveContext();
    if (m_indexing) {
        m_indexing->finish();
        m_indexing.reset();
    }
    m_indexToken.clear();
    m_clangdIndexing = false;
    if (m_resourceGovernor)
        m_resourceGovernor->setLegActive(sched::HeavyLegKind::BackgroundIndex, false);
    for (DocumentEditorView* view : m_editors->views()) {
        if (!isCFamilySource(view->path()))
            continue;
        m_liveMarkers.erase(lang::documentKey(view->path()));
        // Without clangd the editors show no live analysis: no squiggles, usages or inspection widget.
        view->editor().setDiagnostics(ui::EditorDiagnosticSource::Live, {});
        view->editor().setUsageHighlights({});
        const auto version = view->editor().editor().text().version();
        (void)view->editor().setSemanticTokens(version, {});
        (void)view->editor().setInactiveRanges(version, {});
        view->editor().setInsightEnabled(false);
        refreshMarkers(*view);
    }
    refreshLiveProblems();
}

void Workbench::syncClangdDocument(DocumentEditorView& view) {
    if (m_registeredLanguages)
        m_registeredLanguages->sync(view);
    if (!m_clangd || !isCFamilySource(view.path())) {
        return;
    }
    const text::Document& document = view.document().document();
    const auto maybeApplyFallback = [&] {
        if (m_clangd->state() != lang::ClangdState::Running)
            return;
        pushCppFallbackOnce(*this, m_services.fs, m_projectRoot, *m_clangd, m_clangdGeneration, view,
                            clangdUsesFallbackFlags(view.path()) == true);
    };
    if (auto opened = m_clangd->openDocument(view.path(), document.text()); opened) {
        maybeApplyFallback();
        return;
    }
    // Already open: never re-probe/push fallback on every edit unless this file was not probed yet
    // in the current clangd generation + restart count (e.g. opened before clangd reached Running).
    if (!fallbackTracker(*this, m_clangdGeneration, m_clangd->restarts())
             .probedKeys.contains(lang::documentKey(view.path())))
        maybeApplyFallback();
    // Already open: a ChangeSet that continues from no known version sends the whole text.
    text::ChangeSet whole;
    whole.baseVersion = std::numeric_limits<std::uint64_t>::max();
    whole.version = document.version();
    (void)m_clangd->changeDocument(view.path(), whole, document.text());
}

void Workbench::onLiveDiagnostics(const std::string& file) {
    if (!m_clangd) {
        return;
    }
    const std::optional<lang::FileDiagnostics> set = m_clangd->diagnostics().forFile(file);
    if (!set || !set->stale) {
        // A stale publish (for a text the user has typed past) waits for the next one.
        const std::string key = lang::documentKey(file);
        std::vector<ui::LineMarker> markers;
        if (set) {
            for (const lang::LiveDiagnostic& d : set->diagnostics) {
                if (d.severity != lang::DiagnosticSeverity::Error && d.severity != lang::DiagnosticSeverity::Warning) {
                    continue;
                }
                const ui::MarkerSeverity severity = d.severity == lang::DiagnosticSeverity::Error
                                                        ? ui::MarkerSeverity::Error
                                                        : ui::MarkerSeverity::Warning;
                if (d.line > 0) {
                    markers.push_back(
                        ui::LineMarker{LineIndex{static_cast<std::uint32_t>(d.line - 1)}, severity, d.message});
                }
            }
        }
        if (markers.empty()) {
            m_liveMarkers.erase(key);
        } else {
            m_liveMarkers[key] = std::move(markers);
        }
        for (DocumentEditorView* view : m_editors->views()) {
            if (lang::documentKey(view->path()) != key)
                continue;
            // The squiggles: every live diagnostic (editor-insight's translation; ranges of the
            // published text version, mapped by the view through the edits made since).
            view->editor().setDiagnostics(ui::EditorDiagnosticSource::Live, set ? ui::lang::toEditorDiagnostics(*set)
                                                                                : std::vector<ui::EditorDiagnostic>{});
            refreshMarkers(*view);
        }
        refreshLiveProblems();
    }
}

void Workbench::refreshLiveProblems() {
    if (!m_problems) {
        return;
    }
    std::vector<build::BuildDiagnostic> rows;
    std::vector<lang::LiveDiagnostic> live;
    if (m_clangd)
        live = m_clangd->diagnostics().problems();
    if (m_lua) {
        auto lua = m_lua->diagnostics().problems();
        live.insert(live.end(), std::make_move_iterator(lua.begin()), std::make_move_iterator(lua.end()));
    }
    for (lang::FileDiagnostics& set : luaInspectedDiagnostics()) {
        if (m_lua && m_lua->diagnostics().forFile(set.file))
            continue;
        live.insert(live.end(), std::make_move_iterator(set.diagnostics.begin()),
                    std::make_move_iterator(set.diagnostics.end()));
    }
    if (m_managed) {
        auto managed = m_managed->diagnostics().problems();
        live.insert(live.end(), std::make_move_iterator(managed.begin()), std::make_move_iterator(managed.end()));
    }
    if (m_bridge)
        for (const auto* view : m_editors->uniqueDocumentViews()) {
            auto validation = m_bridge->snapshotDiagnostics(view->path());
            live.insert(live.end(), std::make_move_iterator(validation.begin()),
                        std::make_move_iterator(validation.end()));
        }
    if (m_registeredLanguages) {
        auto registered = m_registeredLanguages->problems();
        live.insert(live.end(), std::make_move_iterator(registered.begin()), std::make_move_iterator(registered.end()));
    }
    rows.reserve(live.size());
    for (lang::LiveDiagnostic& d : live) {
        build::BuildDiagnostic row;
        row.diagnostic.severity = d.severity == lang::DiagnosticSeverity::Error     ? build::Severity::Error
                                  : d.severity == lang::DiagnosticSeverity::Warning ? build::Severity::Warning
                                                                                    : build::Severity::Message;
        row.diagnostic.code = std::move(d.code);
        row.diagnostic.message = std::move(d.message);
        row.diagnostic.file = d.file;
        row.diagnostic.line = d.line;
        row.diagnostic.column = d.column;
        row.jumpable = !d.file.empty() && d.line > 0;
        row.path = std::move(d.file);
        rows.push_back(std::move(row));
    }
    m_problems->model()->setProblems(ui::DiagnosticSource::Live, std::move(rows));
}

void Workbench::onClangdProgress(const lang::ClangdProgress& progress) {
    if (!m_clangd) {
        return;
    }
    // clangd's background index reports as the work-done progress titled "indexing".
    const bool indexing = progress.token == m_indexToken || (progress.kind == lang::ClangdProgress::Kind::Begin &&
                                                             progress.title.find("index") != std::string::npos);
    if (!indexing) {
        return;
    }
    switch (progress.kind) {
    case lang::ClangdProgress::Kind::Begin:
        if (m_indexing) {
            m_indexing->finish();
            m_indexing.reset();
        }
        m_indexToken = progress.token;
        m_clangdIndexing = true; // languageReadiness, with or without a window.
        if (m_window)
            m_indexing = m_window->backgroundTasks().start(text("clangd: indexing"), false);
        [[fallthrough]];
    case lang::ClangdProgress::Kind::Report:
        if (m_indexing) {
            if (progress.percentage) {
                m_indexing->setProgress(static_cast<double>(*progress.percentage) / 100.0);
            }
            if (!progress.message.empty()) {
                m_indexing->setDetail(qs(progress.message));
            }
        }
        return;
    case lang::ClangdProgress::Kind::End:
        if (m_indexing) {
            m_indexing->finish();
            m_indexing.reset();
        }
        m_indexToken.clear();
        m_clangdIndexing = false;
        return;
    }
}

} // namespace frost::app
