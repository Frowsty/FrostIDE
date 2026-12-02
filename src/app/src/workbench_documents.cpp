// SPDX-License-Identifier: Apache-2.0
//
// Workbench (frost/app/workbench.hpp), the document side: the editor views' lifecycle, the views
// following the registry's state changes (saves, reloads, merges), save on close, the build's Save
// All, the delegations to the navigation workbench (Save All, autosave, external changes, the
// restore prompt) and the build's gutter markers.

#include "frost/app/workbench.hpp"
#include "frost/build/build_diagnostics.hpp"
#include "frost/core/log.hpp"
#include "frost/io/path.hpp"
#include "frost/lang/uri.hpp"
#include "frost/settings/editorconfig.hpp"
#include "frost/settings/keys.hpp"
#include "frost/ui/lang/editor_insight_binding.hpp"
#include "frost/ui/lang/language_controller.hpp"
#include "frost/ui/run_controller.hpp"
#include "frost/ui/shell/editor_tabs.hpp"
#include "frost/ui/shell/tool_window_manager.hpp"
#include "frost/ui/tr.hpp"
#include "frost/ui/vcs/change_markers.hpp"
#include "frost/ui/workbench/workbench.hpp"

#include "cmake_integration.hpp"
#include "engine_binding_integration.hpp"
#include "engine_integration.hpp"
#include "git_integration.hpp"
#include "language_bridge.hpp"
#include "language_registry_integration.hpp"
#include "project_properties_dialog.hpp"
#include "unit_tests_window.hpp"
#include <QAction>
#include <QDir>
#include <QFileInfo>
#include <QMenu>

#include <algorithm>
#include <chrono>
#include <format>
#include <limits>
#include <utility>

namespace frost::app {

namespace {

constexpr std::string_view kLog = "workbench";

QString text(const char* source) { return ui::qtr("frost::app::Workbench", source); }

QString qs(std::string_view utf8) { return QString::fromUtf8(utf8.data(), static_cast<qsizetype>(utf8.size())); }

QString displayName(std::string_view path) { return QFileInfo(qs(path)).fileName(); }

/*
 * What the gutter run marker of an entry point (main) in `path` runs. With an open solution (and no
 * CMake project, whose targets the Run action runs instead whenever one is open): the
 * loaded C++ project that builds the file (a project item with that path), run as that project
 * whatever the startup project is; none or several such projects give no run and say why. With a
 * CMake project: the executable target of the configured model that builds the file, run as its run
 * configuration (RUN-2); none or several such targets give no run and say why.
 * Nothing is guessed: `unavailable` says why when neither `project` nor `cmakeTarget` is set.
 * O(solution nodes) or O(CMake sources), with a path normalised only when its file name matches
 * (mayHaveDocumentKey): normalising every source of FrostEngine's model on each diagnostics refresh
 * held the UI thread for 0.36 s (j1_cmake's freeze report).
 */
struct EntryPointRun {
    std::optional<project::ProjectId> project;
    std::string cmakeTarget; // The executable CMake target's name, or "".
    QString label;           // The marker's tooltip when it runs something.
    QString unavailable;     // Why it runs nothing.
};

EntryPointRun entryPointRun(const project::SolutionModel* solution, const project::CMakeProject* cmake, bool cmakeOpen,
                            std::string_view path) {
    EntryPointRun result;
    const std::string key = lang::documentKey(path);
    if (solution != nullptr && !cmakeOpen) {
        std::vector<project::ProjectId> owners;
        for (std::size_t i = 0; i < solution->nodeCount(); ++i) {
            const project::Node& node = solution->node(project::NodeId{static_cast<std::uint32_t>(i)});
            if (node.kind != project::NodeKind::File || !node.project || !lang::mayHaveDocumentKey(node.path, key) ||
                lang::documentKey(node.path) != key)
                continue;
            const project::ProjectInfo& info = solution->project(*node.project);
            if (info.kind == project::ProjectKind::Cpp && info.nodeKind == project::NodeKind::Project &&
                !std::ranges::contains(owners, *node.project))
                owners.push_back(*node.project);
        }
        if (owners.size() == 1) {
            result.project = owners.front();
            result.label = text("Run '%1'").arg(qs(solution->project(owners.front()).name));
        } else if (owners.empty()) {
            result.unavailable = text("No loaded C++ project of the solution builds %1, so there is nothing to run.")
                                     .arg(displayName(path));
        } else {
            result.unavailable = text("%1 is built by %2 projects; run one of them from the Run toolbar.")
                                     .arg(displayName(path))
                                     .arg(owners.size());
        }
        return result;
    }
    if (cmakeOpen) {
        if (cmake == nullptr) {
            result.unavailable = text("Configure the CMake project first.");
            return result;
        }
        const auto builds = [&key](const project::CMakeTarget& target) {
            return std::ranges::any_of(target.sources, [&key](const project::CMakeSource& source) {
                return lang::mayHaveDocumentKey(source.path, key) && lang::documentKey(source.path) == key;
            });
        };
        std::vector<const project::CMakeTarget*> owners;
        for (const project::CMakeTarget& target : cmake->targets) {
            if (target.type == project::CMakeTargetType::Executable && builds(target))
                owners.push_back(&target);
        }
        if (owners.size() == 1) {
            result.cmakeTarget = owners.front()->name;
            result.label = text("Run '%1'").arg(qs(owners.front()->name));
        } else if (owners.empty()) {
            result.unavailable =
                text("No executable CMake target builds %1, so there is nothing to run.").arg(displayName(path));
        } else {
            result.unavailable =
                text("%1 is built by %2 executable CMake targets; run one of them from the Run toolbar.")
                    .arg(displayName(path))
                    .arg(owners.size());
        }
        return result;
    }
    result.unavailable = text("Open a solution or a CMake project to run %1.").arg(displayName(path));
    return result;
}

} // namespace

// --- Editor views ---

DocumentEditorView* Workbench::currentView() const {
    if (!m_window) {
        return nullptr;
    }
    const ui::IEditorView* tab = m_window->tabs().currentEditor();
    if (tab == nullptr)
        return nullptr;
    QWidget* container = const_cast<ui::IEditorView*>(tab)->widget();
    for (DocumentEditorView* view : m_editors->views()) {
        if (container == &view->editor() || container->isAncestorOf(&view->editor()))
            return view;
    }
    return nullptr;
}

void Workbench::editorOpened(DocumentEditorView& view) {
    if (m_registeredLanguages) {
        m_registeredLanguages->poll();
        m_registeredLanguages->sync(view);
    }
    if (m_engineBindings)
        m_engineBindings->cancel();
    connect(&view.editor(), &ui::EditorView::textChanged, this, [this] { invalidateManagedDebug(); });
    if (m_git)
        m_git->attachEditor(view);
    if (m_debugSessions)
        m_debugSessions->attachEditor(&view.editor());
    else if (m_debug)
        m_debug->attachEditor(&view.editor());
    syncJsonDocument(view);
    connect(&view.editor(), &ui::EditorView::textChanged, this, [this, current = &view] {
        syncJsonDocument(*current);
        scheduleCppAnalyzer(current->path());
        if (m_engine) {
            m_engine->invalidateShaderPreview();
            m_engine->scheduleShaderDiagnostics(current->path());
        }
    });
    if (m_engine)
        m_engine->scheduleShaderDiagnostics(view.path());
    scheduleCppAnalyzer(view.path());
    view.editor().setProperty("engineAssetContext", m_engine && m_engine->isListedAsset(view.path()));
    refreshMarkers(view);
    if (m_documentRegistry->viewCount(view.path()) == 1) {
        syncClangdDocument(view);
        syncLuaDocument(view);
        syncManagedDocument(view);
    }
    if (!m_projectRoot.empty() && isManagedSource(view.path()) && !m_managed)
        startManaged(m_projectRoot);
    if (isLuaSource(view.path()) && !m_lua)
        offerLuaTrust();
    if (m_clangd && isCFamilySource(view.path()) && currentView() == &view) {
        auto* binding = new ui::lang::EditorInsightBinding(view.editor(), {*m_bridge, *m_pool});
        configureUnityInsights(*binding);
        binding->setCodeVisionEnabled(true);
        binding->attach(*m_clangd);
        refreshMarkers(view);
    } else if (((m_managed && isManagedSource(view.path())) || (m_lua && isLuaSource(view.path()))) &&
               currentView() == &view) {
        auto* binding = new ui::lang::EditorInsightBinding(view.editor(), {*m_bridge, *m_pool});
        configureUnityInsights(*binding);
        binding->setCodeVisionEnabled(true);
        if (m_lua && isLuaSource(view.path())) {
            if (auto set = m_lua->diagnostics().forFile(view.path()); set && !set->stale)
                binding->setLiveDiagnostics(*set);
            else {
                for (const lang::FileDiagnostics& inspected : luaInspectedDiagnostics()) {
                    if (lang::documentKey(inspected.file) == lang::documentKey(view.path())) {
                        binding->setLiveDiagnostics(inspected);
                        break;
                    }
                }
            }
        } else if (m_managed && isManagedSource(view.path())) {
            if (auto set = m_managed->diagnostics().forFile(view.path()); set && !set->stale)
                binding->setLiveDiagnostics(*set);
        }
        binding->refreshSemanticTokens();
        refreshMarkers(view);
    }
    // The language features follow the caret of the active editor and its Ctrl+clicks.
    ui::EditorView* editor = &view.editor();
    connect(editor, &ui::EditorView::caretPositionChanged, this, [this, editor](int, int) {
        if (DocumentEditorView* current = currentView(); current != nullptr && &current->editor() == editor) {
            m_language->caretMoved();
        }
    });
    connect(editor, &ui::EditorView::ctrlClicked, this, [this, editor](ByteOffset offset) {
        if (DocumentEditorView* current = currentView(); current != nullptr && &current->editor() == editor) {
            m_language->gotoDeclarationAt(offset);
        }
    });
    connect(editor, &ui::EditorView::codeVisionClicked, this, [this, editor](const ui::EditorCodeVisionLens& lens) {
        DocumentEditorView* targetView = nullptr;
        for (DocumentEditorView* v : m_editors->views())
            if (&v->editor() == editor) {
                targetView = v;
                break;
            }
        if (!targetView)
            return;
        editor->setFocus();
        editor->setState(text::EditorState::caretAt(lens.symbolOffset));
        if (lens.actionId == "engine.assetUsages" && m_engine) {
            auto result = m_engine->findAssetUsagesForDocument(targetView->path());
            if (!result)
                notify(text("Engine asset usages"), qs(result.error().message()), ui::NotificationKind::Error);
        } else if (lens.actionId == "engine.performance" && m_window)
            m_window->toolWindows().show("enginePerformance");
        else if (lens.actionId == "navigate.findUsages")
            m_language->findUsages();
        else if (lens.actionId == "navigate.implementation")
            m_language->gotoImplementation();
        else if (lens.actionId == "navigate.typeImplementations")
            m_language->typeImplementations();
        else if (lens.actionId == "navigate.typeHierarchy")
            m_language->typeHierarchy();
    });
    // CPP-5: Ctrl+click on a document link (an #include clangd resolved) opens its target.
    connect(editor, &ui::EditorView::documentLinkActivated, this,
            [this](const QString& target) { openLocation(target, 1, 1); });
    connect(editor, &ui::EditorView::contextActionRequested, this, [this, editor](const QString& actionId) {
        editor->setFocus();
        if (DocumentEditorView* current = currentView(); current != nullptr && &current->editor() == editor) {
            if (actionId == QStringLiteral("code.showIntentions")) {
                m_language->showIntentions();
                return;
            }
            if (actionId == QStringLiteral("navigate.declaration")) {
                m_language->gotoDeclaration();
                return;
            }
            if (actionId == QStringLiteral("navigate.implementation")) {
                m_language->gotoImplementation();
                return;
            }
            if (actionId == QStringLiteral("navigate.findUsages")) {
                m_language->findUsages();
                return;
            }
            if (actionId == QStringLiteral("navigate.relatedFiles")) {
                m_language->gotoRelatedFile();
                return;
            }
            if (actionId == QStringLiteral("refactor.rename")) {
                m_language->rename();
                return;
            }
            if (actionId == QStringLiteral("code.reformat")) {
                m_language->reformat();
                return;
            }
        }
        if (m_window != nullptr) {
            (void)m_window->invoke(actionId.toStdString());
        }
    });
    connect(editor, &ui::EditorView::gutterRunMarkerClicked, this, [this, editor](int lineZeroBased, QPoint globalPos) {
        DocumentEditorView* targetView = nullptr;
        for (DocumentEditorView* v : m_editors->views()) {
            if (&v->editor() == editor) {
                targetView = v;
                break;
            }
        }
        if (!targetView)
            return;
        const int targetLine = lineZeroBased + 1;
        const std::string content = targetView->document().document().text().text();
        QWidget* testsWidget = m_window ? m_window->toolWindows().content(kUnitTestsToolWindow) : nullptr;
        const auto testCases = unitTestsGutterCasesForFile(testsWidget, targetView->path(), content);
        std::vector<run::GutterTestCase> casesOnLine;
        for (const run::GutterTestCase& testCase : testCases)
            if (testCase.line == targetLine)
                casesOnLine.push_back(testCase);
        if (!casesOnLine.empty()) {
            QMenu menu(m_window);
            for (const run::GutterTestCase& testCase : casesOnLine) {
                QAction* run = menu.addAction(text("Run %1").arg(qs(testCase.displayName)));
                connect(run, &QAction::triggered, this, [this, testsWidget, testCase] {
                    auto started = runGutterTestCase(testsWidget, testCase);
                    if (!started)
                        notify(text("Unit Tests"), qs(started.error().message()), ui::NotificationKind::Error);
                });
                QAction* debug = menu.addAction(text("Debug %1").arg(qs(testCase.displayName)));
                connect(debug, &QAction::triggered, this, [this, testsWidget, testCase] {
                    auto started = debugGutterTestCase(testsWidget, testCase);
                    if (!started)
                        notify(text("Unit Tests"), qs(started.error().message()), ui::NotificationKind::Error);
                });
            }
            menu.exec(globalPos);
            return;
        }
        const auto entries = discoverTestsAndEntryPointsInFile(targetView->path(), content);
        // Entry points run the project that builds the file (entryPointRun), not the startup project.
        for (const auto& entry : entries) {
            if (entry.line != targetLine || !entry.isEntryPoint)
                continue;
            const auto model = m_cmake ? m_cmake->service().model() : nullptr;
            const EntryPointRun run =
                entryPointRun(m_solution.get(), model.get(), m_cmake != nullptr, targetView->path());
            if (!run.project && run.cmakeTarget.empty()) {
                notify(text("Run"), run.unavailable, ui::NotificationKind::Warning);
                return;
            }
            if (!m_runController)
                return;
            // A CMake target runs as its run configuration (RUN-2), with the user's edits.
            std::string configuration;
            for (const run::RunConfiguration& candidate : m_runController->configurations().all())
                if (!run.cmakeTarget.empty() && candidate.type == run::RunType::CMakeTarget &&
                    candidate.target == run.cmakeTarget)
                    configuration = candidate.id;
            auto started = configuration.empty() ? m_runController->run(run.project)
                                                 : m_runController->runConfiguration(configuration);
            if (!started && started.error().code() != ErrorCode::Cancelled)
                notify(text("Run"), qs(started.error().message()), ui::NotificationKind::Error);
            return;
        }
    });
    transitionLauncherToMainWindow();
    if (m_engine)
        static_cast<void>(m_engine->findAssetUsagesForDocument(view.path(), false));
}

void Workbench::editorClosing(DocumentEditorView& view) {
    if (m_debugSessions)
        m_debugSessions->detachEditor(&view.editor());
    else if (m_debug)
        m_debug->detachEditor(&view.editor());
}

void Workbench::editorClosed(DocumentEditorView& view) {
    // A close notification can reenter the document/view owner.
    // NOLINTNEXTLINE(performance-unnecessary-copy-initialization): Stable close identity.
    const std::string path = view.path();
    if (m_engineBindings)
        m_engineBindings->cancel();
    if (m_documentRegistry->viewCount(path) > 1)
        return;
    if (m_clangd && isCFamilySource(path))
        (void)m_clangd->closeDocument(path);
    if (m_managed && isManagedSource(path))
        (void)m_managed->closeDocument(path);
    if (m_lua && isLuaSource(path))
        (void)m_lua->closeDocument(path);
    if (m_registeredLanguages)
        m_registeredLanguages->close(path);
    if (m_bridge && (m_bridge->handlesJsonDocument(path) || lang::isCMakeSource(path))) {
        m_bridge->closeJsonDocument(path);
        QMetaObject::invokeMethod(this, [this] { refreshLiveProblems(); }, Qt::QueuedConnection);
    }
    m_language->editorChanged();
    m_liveMarkers.erase(lang::documentKey(path));
    // A dirty document whose close the user confirmed closes unsaved; otherwise the registry closes
    // a clean document when its last view goes and keeps a dirty one journaled.
    if (const auto it = std::ranges::find(m_discarded, path); it != m_discarded.end()) {
        m_discarded.erase(it);
        if (m_documentRegistry->viewCount(path) <= 1) {
            if (document::FileDocument* document = m_documents->find(path); document != nullptr) {
                if (auto closed = m_documents->close(*document); !closed) {
                    log::warn(kLog, "closing {}: {}", path, closed.error().describe());
                }
            }
        }
    }
}

void Workbench::editorTextChanged(DocumentEditorView& view, const text::ChangeSet& change) {
    managedProjectInputChanged(view.path());
    if (m_engineBindings)
        m_engineBindings->cancel();
    if (m_nav && !change.edits.empty()) {
        const ui::EditorViewStatus st = view.editor().status();
        m_nav->recordEditLocation(view.path(), st.line, st.column);
    }
    refreshMarkers(view);
    for (DocumentEditorView* peer : m_editors->views()) {
        if (peer == &view || &peer->document() != &view.document())
            continue;
        if (auto followed = peer->editor().followExternalChange(change, false); !followed) {
            log::warn(kLog, "peer editor synchronization: {}", followed.error().describe());
            peer->reloadFromDocument();
        }
    }
    if (m_git)
        m_git->editorChanged();
    if (m_clangd && m_clangd->state() != lang::ClangdState::Stopped && isCFamilySource(view.path())) {
        (void)m_clangd->changeDocument(view.path(), change, view.document().document().text());
    }
    if (m_managed && isManagedSource(view.path()))
        (void)m_managed->changeDocument(view.path(), change, view.document().document().text());
    if (m_lua && isLuaSource(view.path()))
        (void)m_lua->changeDocument(view.path(), change, view.document().document().text());
    if (m_registeredLanguages)
        m_registeredLanguages->sync(view);
    if (DocumentEditorView* current = currentView(); current && &current->document() == &view.document())
        m_language->structureChanged();
    // What the user typed, now in the document and with clangd: completion and parameter info.
    if (!m_typed.empty()) {
        const std::string typed = std::exchange(m_typed, {});
        if (DocumentEditorView* current = currentView(); current == &view) {
            m_language->textTyped(typed);
        }
    }
}

bool Workbench::editorCloseRequested(DocumentEditorView& view) {
    if (m_documents->saving())
        return false;
    if (std::ranges::contains(m_discarded, view.path()))
        return true;
    if (m_documentRegistry->viewCount(view.path()) > 1)
        return true;
    if (!view.document().dirty()) {
        return true;
    }
    // Rider's autosave: a dirty tab is saved as it closes; the user is asked only when that fails.
    Result<void> saved = saveQuietly(view.document());
    if (saved) {
        return true;
    }
    if (!m_services.prompts.confirmDiscard(m_window, displayName(view.path()), qs(saved.error().message()))) {
        return false;
    }
    m_discarded.push_back(view.path());
    return true;
}

void Workbench::documentChanged(const std::string& path) {
    if (m_engine)
        m_engine->invalidateAssetUsages();
    if (m_engine) {
        m_engine->invalidatePerformanceLenses();
        m_engine->invalidateShaderPreview();
    }
    if (m_engineBindings && (isCFamilySource(path) || isLuaSource(path)))
        m_engineBindings->cancel();
    invalidateManagedDebug();
    if (m_git)
        m_git->documentChanged();
    DocumentEditorView* view = m_editors->find(path);
    if (view == nullptr) {
        return;
    }
    bool reloaded = false;
    bool saved = false;
    for (DocumentEditorView* peer : m_editors->views()) {
        if (&peer->document() != &view->document())
            continue;
        switch (peer->followDocument()) {
        case DocumentEditorView::Followed::Reloaded: reloaded = true; break;
        case DocumentEditorView::Followed::Saved: saved = true; break;
        case DocumentEditorView::Followed::Nothing: break;
        }
    }
    if (reloaded) {
        syncClangdDocument(*view);
        syncLuaDocument(*view);
        syncManagedDocument(*view);
        syncJsonDocument(*view);
        for (DocumentEditorView* peer : m_editors->views()) {
            if (&peer->document() == &view->document()) {
                if (auto* binding = peer->editor().findChild<ui::lang::EditorInsightBinding*>())
                    binding->refreshSemanticTokens();
            }
        }
        // A reload replaced the whole text: the old Structure tree describes text that is gone.
        if (DocumentEditorView* current = currentView(); current && &current->document() == &view->document())
            m_language->structureReplaced();
    } else if (saved) {
        scheduleCppAnalyzer(view->path(), true);
        if (m_managed && isManagedSource(view->path()))
            (void)m_managed->saveDocument(view->path());
        if (m_lua && isLuaSource(view->path()))
            (void)m_lua->saveDocument(view->path());
        if (m_clangd && isCFamilySource(view->path()))
            (void)m_clangd->saveDocument(view->path());
        if (m_registeredLanguages)
            m_registeredLanguages->saved(view->path());
    }
    if (m_engine)
        m_engine->scheduleShaderDiagnostics(view->path());
}

// --- Saving ---

document::SaveTransform Workbench::saveTransformFor(const document::FileDocument& document) const {
    document::SaveTransform transform;
    const auto snapshot = m_services.settings.snapshot();
    std::string trim = snapshot->get(settings::key::editorTrimTrailingWhitespace);
    bool finalNewline = snapshot->get(settings::key::editorInsertFinalNewline);
    // EditorConfig's trim_trailing_whitespace and insert_final_newline override the settings for
    // this file (settingsForFile; editor.editorConfig turns that off).
    if (!document.untitled()) {
        if (auto file = settings::settingsForFile(snapshot, m_services.fs, document.path()); file) {
            trim = file->get(settings::key::editorTrimTrailingWhitespace);
            finalNewline = file->get(settings::key::editorInsertFinalNewline);
        } else {
            log::warn(kLog, "save actions for {}: {}", document.path(), file.error().describe());
        }
    }
    transform.trim = trim == "all"        ? document::TrimTrailingWhitespace::All
                     : trim == "modified" ? document::TrimTrailingWhitespace::Modified
                                          : document::TrimTrailingWhitespace::None;
    transform.insertFinalNewline = finalNewline;
    // Every caret's line is spared (multi-caret included), in every view of the document, so a save
    // never trims whitespace the user just typed under any caret.
    if (m_editors) {
        for (DocumentEditorView* view : m_editors->views()) {
            if (&view->document() != &document)
                continue;
            const text::Editor& editor = view->editor().editor();
            for (const text::Selection& selection : editor.state().selections.all())
                transform.keepLines.push_back(editor.text().lineAt(selection.head));
        }
    }
    return transform;
}

Result<void> Workbench::saveQuietly(document::FileDocument& document) {
    runActionsOnSave(document); // REF-12; off by default.
    Result<document::SaveOutcome> outcome = m_documents->save(document);
    if (!outcome) {
        return std::unexpected(std::move(outcome.error()));
    }
    for (const Error& warning : outcome->warnings) {
        log::warn(kLog, "after saving {}: {}", document.path(), warning.describe());
        notify(text("Saved %1 with a warning").arg(displayName(document.path())), qs(warning.describe()),
               ui::NotificationKind::Warning);
    }
    m_tabs->refreshBanners(document.path());
    m_documentRegistry->notifyChanged(document.path());
    return {};
}

Result<void> Workbench::save(DocumentEditorView& view) {
    Result<void> saved = saveQuietly(view.document());
    if (!saved) {
        notify(text("Cannot save %1").arg(displayName(view.path())), qs(saved.error().message()),
               ui::NotificationKind::Error);
    }
    return saved;
}

Result<void> Workbench::saveAs(DocumentEditorView& view, std::string_view targetPath) {
    if (targetPath.empty()) {
        return fail(ErrorCode::InvalidArgument, "Save As requires a destination path");
    }
    Result<std::string> normalized = io::normalizePath(targetPath);
    if (!normalized) {
        notify(text("Cannot save %1").arg(qs(targetPath)), qs(normalized.error().message()),
               ui::NotificationKind::Error);
        return std::unexpected(std::move(normalized.error()));
    }
    std::string candidate = m_documentRegistry->canonicalize(*normalized);
    if (!m_services.fs.exists(candidate).value_or(false)) {
        const std::string_view parent = io::parentPath(*normalized);
        if (!parent.empty()) {
            if (Result<std::string> canonicalParent = m_services.fs.canonicalPath(parent); canonicalParent) {
                if (Result<std::string> joined = io::joinPath(*canonicalParent, io::fileName(*normalized)); joined) {
                    candidate = std::move(*joined);
                }
            }
        }
    }

    document::FileDocument& document = view.document();
    const std::string oldPath = document.path();
    if (lang::documentKey(candidate) == lang::documentKey(oldPath)) {
        return save(view);
    }

    Result<document::SaveOutcome> outcome = m_documents->saveAs(document, candidate);
    if (!outcome) {
        m_tabs->refreshBanners(oldPath);
        notify(text("Cannot save %1").arg(displayName(candidate)), qs(outcome.error().message()),
               ui::NotificationKind::Error);
        return std::unexpected(std::move(outcome.error()));
    }

    const std::string newPath = document.path();
    for (const Error& warning : outcome->warnings) {
        log::warn(kLog, "after saving {}: {}", newPath, warning.describe());
        notify(text("Saved %1 with a warning").arg(displayName(newPath)), qs(warning.describe()),
               ui::NotificationKind::Warning);
    }

    if (m_clangd && isCFamilySource(oldPath))
        (void)m_clangd->closeDocument(oldPath);
    if (m_managed && isManagedSource(oldPath))
        (void)m_managed->closeDocument(oldPath);
    if (m_lua && isLuaSource(oldPath))
        (void)m_lua->closeDocument(oldPath);
    const bool validated = m_bridge->handlesJsonDocument(oldPath) || lang::isCMakeSource(oldPath);
    if (validated)
        m_bridge->closeJsonDocument(oldPath);
    m_liveMarkers.erase(lang::documentKey(oldPath));
    std::erase(m_discarded, oldPath);

    for (DocumentEditorView* peer : m_editors->views()) {
        if (&peer->document() != &document)
            continue;
        peer->setPath(newPath);
        if (validated)
            peer->editor().setDiagnostics(ui::EditorDiagnosticSource::SnapshotValidation, {});
        delete peer->editor().findChild<ui::EditorChangeMarkers*>();
        if (m_git)
            m_git->attachEditor(*peer);
        delete peer->editor().findChild<ui::lang::EditorInsightBinding*>();
        if (m_clangd && isCFamilySource(newPath) && peer == currentView()) {
            auto* binding = new ui::lang::EditorInsightBinding(peer->editor(), {*m_bridge, *m_pool});
            configureUnityInsights(*binding);
            binding->setCodeVisionEnabled(true);
            binding->attach(*m_clangd);
        }
        refreshMarkers(*peer);
    }
    m_documentRegistry->renamePath(oldPath, newPath);
    m_tabs->renamePath(oldPath, newPath);
    if (m_nav) {
        m_nav->notifyPathRenamed(oldPath, newPath);
    }

    if (DocumentEditorView* updated = m_editors->find(newPath); updated != nullptr) {
        syncClangdDocument(*updated);
        syncLuaDocument(*updated);
        syncManagedDocument(*updated);
        syncJsonDocument(*updated);
    }
    if (validated)
        refreshLiveProblems();
    if (!m_projectRoot.empty() && isManagedSource(newPath) && !m_managed)
        startManaged(m_projectRoot);
    if (isLuaSource(newPath) && !m_lua)
        offerLuaTrust();

    m_documentRegistry->notifyChanged(newPath);
    if (m_language) {
        m_language->editorChanged();
    }
    updateLanguageTarget();
    return {};
}

void Workbench::showSaveAsDialog() {
    DocumentEditorView* view = currentView();
    if (view == nullptr) {
        return;
    }
    const std::string chosen = m_services.prompts.chooseSaveAsPath(m_window, view->path());
    if (chosen.empty()) {
        return;
    }
    (void)saveAs(*view, chosen);
}

void Workbench::rebindRenamedDocument(const std::string& oldPath, const std::string& newPath) {
    document::FileDocument* doc = m_documents->find(oldPath);
    // A settled refactoring has already renamed the SaveManager document. The view still
    // carries the old path until this callback publishes the change to tabs and language servers.
    if (doc == nullptr) {
        if (auto* view = m_editors->find(oldPath); view && view->document().path() == newPath)
            doc = &view->document();
    }
    if (doc == nullptr) {
        if (m_nav) {
            m_nav->notifyPathRenamed(oldPath, newPath);
        }
        return;
    }

    if (m_clangd && isCFamilySource(oldPath))
        (void)m_clangd->closeDocument(oldPath);
    if (m_managed && isManagedSource(oldPath))
        (void)m_managed->closeDocument(oldPath);
    if (m_lua && isLuaSource(oldPath))
        (void)m_lua->closeDocument(oldPath);
    const bool validated = m_bridge->handlesJsonDocument(oldPath) || lang::isCMakeSource(oldPath);
    if (validated)
        m_bridge->closeJsonDocument(oldPath);
    m_liveMarkers.erase(lang::documentKey(oldPath));
    std::erase(m_discarded, oldPath);

    if (doc->path() != newPath)
        (void)m_documents->renameDocument(*doc, newPath);
    m_editors->renamePath(oldPath, newPath);

    for (DocumentEditorView* peer : m_editors->views()) {
        if (&peer->document() != doc)
            continue;
        if (validated)
            peer->editor().setDiagnostics(ui::EditorDiagnosticSource::SnapshotValidation, {});
        delete peer->editor().findChild<ui::EditorChangeMarkers*>();
        if (m_git)
            m_git->attachEditor(*peer);
        delete peer->editor().findChild<ui::lang::EditorInsightBinding*>();
        if (m_clangd && isCFamilySource(newPath) && peer == currentView()) {
            auto* binding = new ui::lang::EditorInsightBinding(peer->editor(), {*m_bridge, *m_pool});
            configureUnityInsights(*binding);
            binding->setCodeVisionEnabled(true);
            binding->attach(*m_clangd);
        }
        refreshMarkers(*peer);
    }

    m_documentRegistry->renamePath(oldPath, newPath);
    m_tabs->renamePath(oldPath, newPath);
    if (m_nav) {
        m_nav->notifyPathRenamed(oldPath, newPath);
    }

    if (DocumentEditorView* updated = m_editors->find(newPath); updated != nullptr) {
        syncClangdDocument(*updated);
        syncLuaDocument(*updated);
        syncManagedDocument(*updated);
        syncJsonDocument(*updated);
    }
    if (validated)
        refreshLiveProblems();
    if (!m_projectRoot.empty() && isManagedSource(newPath) && !m_managed)
        startManaged(m_projectRoot);
    if (isLuaSource(newPath) && !m_lua)
        offerLuaTrust();

    m_documentRegistry->notifyChanged(newPath);
    if (m_language) {
        m_language->editorChanged();
    }
    updateLanguageTarget();
}

void Workbench::closeDeletedDocuments(const std::string& deletedPath, bool directory) {
    const std::string targetKey = lang::documentKey(deletedPath);
    const auto matches = [&](std::string_view p) {
        if (lang::documentKey(p) == targetKey)
            return true;
        if (!directory || p.size() <= deletedPath.size())
            return false;
        const std::string pKey = lang::documentKey(p);
        if (!pKey.starts_with(targetKey) || pKey.size() <= targetKey.size())
            return false;
        const char sep = pKey[targetKey.size()];
        return sep == '/' || sep == '\\' || targetKey.back() == '/' || targetKey.back() == '\\';
    };

    std::vector<std::string> affected;
    for (DocumentEditorView* view : m_editors->views()) {
        if (matches(view->path()) && !std::ranges::contains(affected, view->path())) {
            affected.push_back(view->path());
        }
    }
    for (const auto& doc : m_documents->documents()) {
        if (!doc->untitled() && matches(doc->path()) && !std::ranges::contains(affected, doc->path())) {
            affected.push_back(doc->path());
        }
    }

    for (const std::string& p : affected) {
        if (!std::ranges::contains(m_discarded, p)) {
            m_discarded.push_back(p);
        }
        if (m_window) {
            for (ui::EditorTabGroup* group : m_window->tabs().groups()) {
                for (int idx = group->indexOf(p); idx >= 0; idx = group->indexOf(p)) {
                    if (!group->close(idx))
                        break;
                }
            }
        }
        while (m_documentRegistry->viewCount(p) > 0) {
            m_documentRegistry->release(p);
        }
        if (document::FileDocument* doc = m_documents->find(p); doc != nullptr) {
            (void)m_documents->close(*doc);
        }
        std::erase(m_discarded, p);
    }

    if (m_nav) {
        m_nav->notifyPathDeleted(deletedPath, directory);
    }
    if (m_language) {
        m_language->editorChanged();
    }
    updateLanguageTarget();
}

document::SaveAllResult Workbench::saveAllDocuments() {
    if (m_nav) {
        return m_nav->saveAll();
    }
    document::SaveAllResult result = m_documents->saveAll(document::SaveReason::SaveAll);
    for (const std::string& path : result.saved) {
        m_documentRegistry->notifyChanged(path);
    }
    for (const document::FailedSave& warning : result.warnings) {
        notify(text("Saved %1 with a warning").arg(displayName(warning.path)), qs(warning.error.describe()),
               ui::NotificationKind::Warning);
    }
    return result;
}

void Workbench::saveAll(Completion done) {
    // The build's (and so the run's) Save All (ADR 0039's hook); build.saveAllBeforeBuild turns it off.
    if (!m_services.settings.snapshot()->get(settings::key::buildSaveAllBeforeBuild)) {
        done({});
        return;
    }
    const document::SaveAllResult result = saveAllDocuments();
    if (!result.failed.empty()) {
        done(std::unexpected(result.failed.front().error));
        return;
    }
    done({});
}

void Workbench::frameDeactivated() {
    if (!m_shutDown && m_nav) {
        m_nav->frameDeactivated();
    }
}

void Workbench::frameActivated() {
    if (!m_shutDown && m_nav) {
        m_nav->frameActivated();
    }
}

void Workbench::checkExternalChanges() {
    if (m_nav) {
        m_nav->reloadAllFromDisk();
    }
}

// --- Recovery ---

std::size_t Workbench::offerRecovery() {
    if (m_recoveryOffered || m_options.journalDirectory.empty() || !m_nav) {
        return 0;
    }
    m_recoveryOffered = true;
    // After the first frame: the scan waits for the lock of every journal a live instance holds.
    Result<storage::RecoveryScan> found = storage::findRecoverableJournals(
        m_options.journalDirectory, std::chrono::milliseconds(500), m_journal ? m_journal->path() : std::string());
    if (!found) {
        log::warn(kLog, "recovery scan failed: {}", found.error().describe());
        return 0;
    }
    // The navigation workbench's one restore prompt (Restore, Discard), which opens the tabs.
    return m_nav->offerRestore(std::move(*found));
}

// --- Markers ---

namespace {

class RunnableMarkerCache final : public QObject {
public:
    explicit RunnableMarkerCache(QObject* parent) : QObject(parent) {
        setObjectName(QStringLiteral("_frostRunnableMarkerCache"));
    }
    bool valid = false;
    std::uint64_t version = 0;
    std::string path;
    const void* solution = nullptr;
    const void* cmakeModel = nullptr;
    const void* testsWidget = nullptr;
    bool hasCmake = false;
    std::vector<ui::LineMarker> markers;
};

RunnableMarkerCache& runnableMarkerCache(DocumentEditorView& view) {
    if (auto* existing = static_cast<RunnableMarkerCache*>(view.editor().findChild<QObject*>(
            QStringLiteral("_frostRunnableMarkerCache"), Qt::FindDirectChildrenOnly))) {
        return *existing;
    }
    return *new RunnableMarkerCache(&view.editor());
}

} // namespace

void Workbench::refreshMarkers(DocumentEditorView& view) {
    std::vector<ui::LineMarker> markers;
    std::vector<build::BuildDiagnostic> buildDiagnostics;
    const std::string buildKey = build::documentKey(view.path());
    for (const build::BuildDiagnostic& d : m_build->diagnostics()) {
        if (d.jumpable && build::documentKey(d.path) == buildKey) {
            buildDiagnostics.push_back(d);
        }
        if (!d.jumpable || d.diagnostic.line <= 0 || d.diagnostic.severity == build::Severity::Message ||
            build::documentKey(d.path) != buildKey) {
            continue;
        }
        std::string message =
            d.diagnostic.code.empty() ? d.diagnostic.message : d.diagnostic.code + ": " + d.diagnostic.message;
        markers.push_back(ui::LineMarker{LineIndex{static_cast<std::uint32_t>(d.diagnostic.line - 1)},
                                         d.diagnostic.severity == build::Severity::Error ? ui::MarkerSeverity::Error
                                                                                         : ui::MarkerSeverity::Warning,
                                         std::move(message)});
    }
    if (const auto live = m_liveMarkers.find(lang::documentKey(view.path())); live != m_liveMarkers.end()) {
        markers.insert(markers.end(), live->second.begin(), live->second.end());
    }
    if (!view.path().empty() && !view.editor().fileInfo().largeFile) {
        const auto model = m_cmake ? m_cmake->service().model() : nullptr;
        QWidget* testsWidget = m_window ? m_window->toolWindows().content(kUnitTestsToolWindow) : nullptr;
        const std::uint64_t version = view.document().document().version();
        auto& cache = runnableMarkerCache(view);
        if (!cache.valid || cache.version != version || cache.path != view.path() ||
            cache.solution != m_solution.get() || cache.cmakeModel != model.get() || cache.testsWidget != testsWidget ||
            cache.hasCmake != (m_cmake != nullptr)) {
            cache.markers.clear();
            const std::string content = view.document().document().text().text();
            const auto runnable = discoverTestsAndEntryPointsInFile(view.path(), content);
            std::optional<EntryPointRun> run;
            for (const auto& entry : runnable) {
                if (entry.line <= 0 || !entry.isEntryPoint)
                    continue;
                if (!run) {
                    run = entryPointRun(m_solution.get(), model.get(), m_cmake != nullptr, view.path());
                }
                // The tooltip says what a click runs, or why it runs nothing.
                const QString tip = run->project || !run->cmakeTarget.empty() ? run->label : run->unavailable;
                cache.markers.push_back(ui::LineMarker{LineIndex{static_cast<std::uint32_t>(entry.line - 1)},
                                                       ui::MarkerSeverity::RunTest, tip.toStdString()});
            }
            for (const run::GutterTestCase& testCase : unitTestsGutterCasesForFile(testsWidget, view.path(), content)) {
                if (testCase.line <= 0)
                    continue;
                cache.markers.push_back(ui::LineMarker{LineIndex{static_cast<std::uint32_t>(testCase.line - 1)},
                                                       ui::MarkerSeverity::RunTest,
                                                       std::format("Run or debug {}", testCase.displayName)});
            }
            cache.valid = true;
            cache.version = version;
            cache.path = view.path();
            cache.solution = m_solution.get();
            cache.cmakeModel = model.get();
            cache.testsWidget = testsWidget;
            cache.hasCmake = (m_cmake != nullptr);
        }
        markers.insert(markers.end(), cache.markers.begin(), cache.markers.end());
    }
    view.editor().setLineMarkers(std::move(markers));
    view.editor().setDiagnostics(ui::EditorDiagnosticSource::Build, ui::lang::toEditorDiagnostics(buildDiagnostics));
}

void Workbench::refreshAllMarkers() {
    for (DocumentEditorView* view : m_editors->views()) {
        runnableMarkerCache(*view).valid = false;
        refreshMarkers(*view);
    }
}

void Workbench::openLocation(const QString& path, int line, int column) {
    (void)openPath(path.toStdString(), FileLocation{line, column});
}

void Workbench::configureUnityInsights(ui::lang::EditorInsightBinding& binding) {
    binding.setUnityInsightInputs([self = QPointer<Workbench>(this)] {
        ui::lang::UnityInsightInputs inputs;
        if (!self || self->m_shutDown || !self->m_nav || !self->m_managed || self->m_projectRoot.empty())
            return inputs;
        const auto root = self->m_projectRoot;
        const auto trust = self->m_services.trust.snapshot(root);
        if (!trust.trusted || !self->m_services.fs.exists(root + "/ProjectSettings/ProjectVersion.txt").value_or(false))
            return inputs;
        inputs.fs = &self->m_services.fs;
        inputs.files = self->m_nav->projectFiles().candidates();
        std::vector<std::pair<std::string, std::uint64_t>> versions;
        for (const auto& document : self->m_documents->documents()) {
            inputs.overlays.push_back({document->path(), document->document().snapshot().text.text()});
            versions.emplace_back(document->path(), document->document().snapshot().text.version());
        }
        inputs.current = [self, root, trust, versions = std::move(versions), managed = self->m_managed,
                          generation = self->m_evaluatedGeneration] {
            if (!self || self->m_shutDown || self->m_projectRoot != root || self->m_managed != managed ||
                self->m_evaluatedGeneration != generation)
                return false;
            const auto now = self->m_services.trust.snapshot(root);
            if (!now.trusted || now.revision != trust.revision ||
                self->m_documents->documents().size() != versions.size())
                return false;
            const auto documents = self->m_documents->documents();
            for (std::size_t i = 0; i < documents.size(); ++i)
                if (documents[i]->path() != versions[i].first ||
                    documents[i]->document().snapshot().text.version() != versions[i].second)
                    return false;
            return true;
        };
        return inputs;
    });
}
} // namespace frost::app
