// SPDX-License-Identifier: Apache-2.0
//
// End-to-end tests of frost::ui_vcs against real git on temporary repositories (GitUiE2E.*,
// offscreen): the Commit window committing the checked files only, keeping its selection after a
// failing pre-commit hook, Amend and the message history; the diff from the Commit window and
// Compare with HEAD; the editor's change markers against the real HEAD version; the branch widget
// with a refused checkout, a checkout and a new branch; and the VCS actions with the git console
// pushing to a local bare repository. Every git process goes through GitRunner, which ends its
// whole tree before returning; each controller's destructor joins its workers.

#include "frost/input/action.hpp"
#include "frost/ui/editor/display_list.hpp"
#include "frost/ui/vcs/branch_widget.hpp"
#include "frost/ui/vcs/change_markers.hpp"
#include "frost/ui/vcs/commit_window.hpp"
#include "frost/ui/vcs/diff_viewer.hpp"
#include "frost/ui/vcs/git_actions.hpp"
#include "frost/ui/vcs/git_console.hpp"
#include "frost/ui/vcs/git_controller.hpp"

#include "editor/editor_harness.hpp"
#include "vcs/git_fixture.hpp"
#include <QApplication>
#include <QCheckBox>
#include <QDialog>
#include <QKeyEvent>
#include <QLabel>
#include <QListWidget>
#include <QMenu>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QTimer>
#include <QTreeView>
#include <gtest/gtest.h>

#include <chrono>
#include <memory>
#include <string>
#include <thread>
#include <vector>

namespace frost::ui {
namespace {

using vcs::test::TempRepo;
using namespace std::chrono_literals;

constexpr auto kWait = 60s;

std::string trimmed(const vcs::GitOutput& output) { return std::string(vcs::trimGitText(output.stdoutBytes)); }

std::unique_ptr<GitController> controllerFor(const TempRepo& repo) {
    // A short debounce: the tests ask for refreshes explicitly.
    vcs::GitServiceOptions options;
    options.debounce = 20ms;
    auto controller = std::make_unique<GitController>(repo.runner(), repo.fs(), repo.info(), options);
    EXPECT_TRUE(controller->waitForIdle(kWait));
    EXPECT_NE(controller->snapshot(), nullptr);
    return controller;
}

TEST(GitUiE2E, ReentrantReviewCannotSubstituteUnreviewedCheckOrMessage) {
    FROST_REQUIRE_OFFSCREEN();
    TempRepo repo("ui-commit-review-snapshot");
    repo.init();
    repo.write("a.txt", "initial\n");
    repo.commitAll("initial");
    repo.write("a.txt", "changed\n");
    auto controller = controllerFor(repo);
    CommitToolWindow window(*controller);
    window.setMessage(QStringLiteral("reviewed message"));
    window.setCommitChecks(
        {{.name = "Reviewed version", .executable = repo.runner().gitPath(), .arguments = {"--version"}}});
    window.setConfirmHandler([&](const QString&, const QString& review) {
        EXPECT_TRUE(review.contains("Reviewed version"));
        window.setCommitChecks({{.name = "Unreviewed failing command",
                                 .executable = repo.runner().gitPath(),
                                 .arguments = {"rev-parse", "--verify", "refs/heads/nonexistent-review-test"}}});
        window.setMessage(QStringLiteral("unreviewed replacement"));
        return true;
    });
    ASSERT_TRUE(window.commit());
    ASSERT_TRUE(controller->waitForIdle(kWait));
    ASSERT_TRUE(controller->lastResult());
    EXPECT_TRUE(controller->lastResult()->succeeded());
    EXPECT_EQ(trimmed(repo.git({"log", "-1", "--format=%s"})), "reviewed message");
}

TEST(GitUiE2E, CommitChecksReviewIsRequiredAndFailureKeepsMessageAndSelection) {
    FROST_REQUIRE_OFFSCREEN();
    TempRepo repo("ui-commit-check");
    repo.init();
    repo.write("a.txt", "initial\n");
    repo.commitAll("initial");
    repo.write("a.txt", "trailing \n");
    auto controller = controllerFor(repo);
    CommitToolWindow window(*controller);
    window.setMessage(QStringLiteral("checked commit"));
    window.setCommitChecks(
        {{.name = "Whitespace", .executable = repo.runner().gitPath(), .arguments = {"diff", "--check"}}});
    window.setConfirmHandler([](const QString&, const QString&) { return false; });
    EXPECT_FALSE(window.commit());
    EXPECT_FALSE(controller->busy());
    window.setConfirmHandler(
        [](const QString&, const QString& text) { return text.contains("Whitespace") && text.contains("--check"); });
    EXPECT_TRUE(window.commit());
    ASSERT_TRUE(controller->waitForIdle(kWait));
    ASSERT_TRUE(controller->lastResult());
    EXPECT_FALSE(controller->lastResult()->succeeded());
    EXPECT_EQ(window.message(), QStringLiteral("checked commit"));
    EXPECT_TRUE(window.model().isChecked(repo.path("a.txt")));
}

TEST(GitUiE2E, RejectsSecondCommitUntilFirstCompletionIsDelivered) {
    FROST_REQUIRE_OFFSCREEN();
    TempRepo repo("ui-held-completion");
    repo.init();
    repo.write("a.txt", "a\n");
    repo.write("b.txt", "b\n");
    repo.commitAll("initial");
    repo.write("a.txt", "changed a\n");
    repo.write("b.txt", "changed b\n");
    auto controller = controllerFor(repo);
    controller->commit({repo.path("a.txt")}, QStringLiteral("first"), false, false);
    const auto deadline = std::chrono::steady_clock::now() + kWait;
    while (controller->service().operationBusy() && std::chrono::steady_clock::now() < deadline)
        std::this_thread::sleep_for(20ms); // Deliberately hold GUI completion.
    ASSERT_FALSE(controller->service().operationBusy());
    ASSERT_TRUE(controller->busy());
    controller->commit({repo.path("b.txt")}, QStringLiteral("second"), false, true);
    ASSERT_TRUE(controller->waitForIdle(kWait));
    ASSERT_TRUE(controller->lastResult().has_value());
    EXPECT_TRUE(controller->lastResult()->succeeded());
    EXPECT_EQ(controller->messageHistory().front(), QStringLiteral("first"));
    EXPECT_EQ(trimmed(repo.git({"log", "-1", "--format=%s"})), "first");
    EXPECT_EQ(trimmed(repo.git({"show", "HEAD:b.txt"})), "b");
    EXPECT_EQ(trimmed(repo.git({"rev-list", "--count", "HEAD"})), "2");
}

// FND-9b: a destroyed controller hands its service to the retirer (the Workbench joins it on the
// pool, not on the GUI thread), and the callbacks it gave the service never reach it again: the
// retired service's status refresh below fires onStatusChanged into a closed gate.
TEST(GitUiE2E, ADestroyedControllerHandsItsServiceToTheRetirerAndItsCallbacksStayClosed) {
    FROST_REQUIRE_OFFSCREEN();
    TempRepo repo("ui-retired-service");
    repo.init();
    repo.write("a.txt", "a\n");
    repo.commitAll("initial");
    auto controller = controllerFor(repo);
    std::unique_ptr<vcs::GitService> retired;
    controller->setServiceRetirer(
        [&retired](std::unique_ptr<vcs::GitService> service) { retired = std::move(service); });
    int statusSignals = 0;
    QObject::connect(controller.get(), &GitController::statusChanged, [&statusSignals] { ++statusSignals; });
    controller.reset();
    ASSERT_NE(retired, nullptr) << "the destructor did not hand the service to the retirer";
    // The service still works for whoever destroys it, and its callbacks find the gate closed.
    repo.write("a.txt", "changed after the controller went\n");
    const std::uint64_t before = retired->snapshot() ? retired->snapshot()->generation : 0;
    retired->refreshStatus();
    const auto deadline = std::chrono::steady_clock::now() + kWait;
    while (std::chrono::steady_clock::now() < deadline &&
           (!retired->snapshot() || retired->snapshot()->generation == before))
        std::this_thread::sleep_for(20ms);
    ASSERT_TRUE(retired->snapshot() && retired->snapshot()->generation > before) << "the refresh never ran";
    QCoreApplication::processEvents();
    EXPECT_EQ(statusSignals, 0);
    // Destroyed off the GUI thread, as the Workbench's pool does.
    std::thread([service = std::move(retired)]() mutable { service.reset(); }).join();
}

TEST(GitUiE2E, CommitAndPushRunsAfterTheCommitCompletion) {
    FROST_REQUIRE_OFFSCREEN();
    TempRepo repo("ui-commit-push");
    const std::string bare = TempRepo::join(repo.root(), "origin.git");
    repo.git({"init", "-q", "--bare", bare}, 0, repo.root());
    repo.init();
    repo.git({"remote", "add", "origin", bare});
    repo.write("a.txt", "base\n");
    repo.commitAll("initial");
    repo.write("a.txt", "changed\n");
    auto controller = controllerFor(repo);
    controller->commit({repo.path("a.txt")}, QStringLiteral("commit then push"), false, true);
    ASSERT_TRUE(controller->waitForIdle(kWait));
    ASSERT_TRUE(controller->waitForIdle(kWait));
    ASSERT_TRUE(controller->lastResult().has_value());
    EXPECT_EQ(controller->lastResult()->kind, vcs::GitOperationKind::Push);
    EXPECT_TRUE(controller->lastResult()->succeeded());
    EXPECT_EQ(trimmed(repo.git({"rev-parse", "main"}, 0, bare)), trimmed(repo.git({"rev-parse", "HEAD"})));
}

TEST(GitUiE2E, TheCommitWindowCommitsTheCheckedFilesAndKeepsItsSelectionWhenAHookFails) {
    FROST_REQUIRE_OFFSCREEN();
    TempRepo repo("ui-commit");
    repo.init();
    repo.write("a.txt", "a\n");
    repo.write("b.txt", "b\n");
    repo.commitAll("initial");
    repo.write("a.txt", "a2\n");
    repo.write("b.txt", "b2\n");
    repo.write("new.txt", "new\n");
    auto controller = controllerFor(repo);
    CommitToolWindow window(*controller);
    window.resize(500, 600);
    window.show();
    ASSERT_NE(window.model().changesGroup(), nullptr);
    ASSERT_NE(window.model().unversionedGroup(), nullptr);
    EXPECT_EQ(window.model().checkedPaths(), (std::vector<std::string>{repo.path("a.txt"), repo.path("b.txt")}));

    // Commit a.txt and new.txt, not b.txt; the pre-commit hook refuses first.
    window.model().setChecked(repo.path("b.txt"), false);
    window.model().setChecked(repo.path("new.txt"), true);
    window.setMessage(QStringLiteral("Add new.txt"));
    repo.hook("pre-commit", "echo 'lint: no tabs allowed' >&2\nexit 1");
    const std::string before = trimmed(repo.git({"rev-parse", "HEAD"}));
    ASSERT_TRUE(window.commit());
    EXPECT_FALSE(window.commitButton()->isEnabled()); // While it runs.
    ASSERT_TRUE(controller->waitForIdle(kWait));
    EXPECT_TRUE(window.resultLabel()->text().startsWith(QStringLiteral("Commit failed")))
        << window.resultLabel()->text().toStdString();
    EXPECT_TRUE(window.resultLabel()->text().contains(QStringLiteral("lint: no tabs allowed")));
    EXPECT_EQ(trimmed(repo.git({"rev-parse", "HEAD"})), before);
    EXPECT_EQ(window.message(), QStringLiteral("Add new.txt"));
    EXPECT_EQ(window.model().checkedPaths(), (std::vector<std::string>{repo.path("a.txt"), repo.path("new.txt")}));
    EXPECT_TRUE(window.commitButton()->isEnabled());

    // Without the hook the same selection commits.
    repo.hook("pre-commit", "exit 0");
    ASSERT_TRUE(window.commit());
    ASSERT_TRUE(controller->waitForIdle(kWait));
    const std::string head = trimmed(repo.git({"rev-parse", "HEAD"}));
    EXPECT_NE(head, before);
    EXPECT_EQ(window.resultLabel()->text(),
              QStringLiteral("Committed %1.").arg(QString::fromStdString(head.substr(0, 8))));
    EXPECT_TRUE(window.message().isEmpty());
    EXPECT_EQ(trimmed(repo.git({"show", "--name-only", "--format=", "HEAD"})), "a.txt\nnew.txt");
    // The window follows the refresh after the commit: only b.txt is left.
    EXPECT_EQ(window.model().allPaths(), std::vector<std::string>{repo.path("b.txt")});
    EXPECT_FALSE(window.model().isChecked(repo.path("b.txt")));
    EXPECT_EQ(window.model().unversionedGroup(), nullptr);
    ASSERT_FALSE(window.messageHistory().isEmpty());
    EXPECT_EQ(window.messageHistory().front(), QStringLiteral("Add new.txt"));

    // Amend loads the previous message into the empty editor, and unchecking restores it.
    window.amendCheck()->setChecked(true);
    ASSERT_TRUE(controller->waitForIdle(kWait));
    EXPECT_EQ(window.message().trimmed(), QStringLiteral("Add new.txt"));
    window.amendCheck()->setChecked(false);
    EXPECT_TRUE(window.message().isEmpty());
    // Amend with a new message rewords HEAD and keeps its files.
    window.setMessage(QStringLiteral("Add new.txt and change a.txt"));
    window.amendCheck()->setChecked(true);
    window.model().setChecked(repo.path("b.txt"), false);
    ASSERT_TRUE(window.commit());
    ASSERT_TRUE(controller->waitForIdle(kWait));
    EXPECT_EQ(trimmed(repo.git({"log", "-1", "--format=%s"})), "Add new.txt and change a.txt");
    EXPECT_EQ(trimmed(repo.git({"rev-list", "--count", "HEAD"})), "2");
    EXPECT_FALSE(window.amendCheck()->isChecked());
    window.useHistoryMessage(0);
    EXPECT_EQ(window.message(), QStringLiteral("Add new.txt and change a.txt"));
}

TEST(GitUiE2E, RollbackAsksFirstAndRestoresTheCheckedFiles) {
    FROST_REQUIRE_OFFSCREEN();
    TempRepo repo("ui-rollback");
    repo.init();
    repo.write("a.txt", "a\n");
    repo.commitAll("initial");
    repo.write("a.txt", "changed\n");
    auto controller = controllerFor(repo);
    CommitToolWindow window(*controller);
    std::vector<QString> asked;
    bool answer = false;
    window.setConfirmHandler([&](const QString&, const QString& question) {
        asked.push_back(question);
        return answer;
    });
    EXPECT_FALSE(window.rollbackSelected()); // Declined.
    ASSERT_EQ(asked.size(), 1U);
    EXPECT_TRUE(asked[0].contains(QStringLiteral("a.txt")));
    EXPECT_EQ(repo.read("a.txt"), "changed\n");
    answer = true;
    EXPECT_TRUE(window.rollbackSelected());
    ASSERT_TRUE(controller->waitForIdle(kWait));
    EXPECT_EQ(repo.read("a.txt"), "a\n");
    EXPECT_EQ(window.resultLabel()->text(), QStringLiteral("Rolled back."));
    EXPECT_EQ(window.model().rowCount(), 0);
}

TEST(GitUiE2E, TheDiffOpensFromTheCommitWindowAndCompareWithHead) {
    FROST_REQUIRE_OFFSCREEN();
    TempRepo repo("ui-diff");
    repo.init();
    repo.write("code.cpp", "int a = 1;\nint b = 2;\nint c = 3;\n");
    repo.commitAll("initial");
    repo.write("code.cpp", "int a = 1;\nint b = 20;\nint c = 3;\nint d = 4;\n");
    auto controller = controllerFor(repo);
    CommitToolWindow window(*controller);
    window.show();

    // Double click (or Ctrl+D) on the file asks for its diff.
    std::vector<QString> requested;
    QObject::connect(&window, &CommitToolWindow::diffRequested,
                     [&requested](const QString& path) { requested.push_back(path); });
    QStandardItem* item = window.model().itemFor(repo.path("code.cpp"));
    ASSERT_NE(item, nullptr);
    window.tree()->setCurrentIndex(item->index());
    EXPECT_EQ(window.currentPath(), repo.path("code.cpp"));
    QKeyEvent ctrlD(QEvent::KeyPress, Qt::Key_D, Qt::ControlModifier);
    QCoreApplication::sendEvent(&window, &ctrlD);
    emit window.tree()->doubleClicked(item->index());
    ASSERT_EQ(requested.size(), 2U);
    EXPECT_EQ(requested[0].toStdString(), repo.path("code.cpp"));

    // Compare with HEAD shows HEAD against the working copy.
    DiffViewer viewer;
    viewer.resize(800, 400);
    viewer.show();
    std::optional<Result<void>> outcome;
    showDiffAgainst(viewer, *controller, DiffBase::Head, requested[0].toStdString(), repo.read("code.cpp"),
                    [&outcome](Result<void> result) { outcome = std::move(result); });
    ASSERT_TRUE(controller->waitForIdle(kWait));
    ASSERT_TRUE(outcome.has_value());
    ASSERT_TRUE(outcome->has_value()) << outcome->error().describe();
    EXPECT_EQ(viewer.leftTitle(), QStringLiteral("HEAD"));
    EXPECT_EQ(viewer.leftText(), QStringLiteral("int a = 1;\nint b = 2;\nint c = 3;\n"));
    EXPECT_EQ(viewer.rightText(), QStringLiteral("int a = 1;\nint b = 20;\nint c = 3;\nint d = 4;\n"));
    ASSERT_EQ(viewer.diff().blocks().size(), 2U);
    EXPECT_EQ(viewer.currentBlock(), std::optional<std::size_t>(0));
    EXPECT_EQ(viewer.rightPane()->status().line - 1, 1);
    EXPECT_TRUE(viewer.nextChange());
    EXPECT_EQ(viewer.rightPane()->status().line - 1, 3);

    // The index version of an unversioned file is missing: an empty left side.
    repo.write("fresh.txt", "fresh\n");
    outcome.reset();
    showDiffAgainst(viewer, *controller, DiffBase::Index, repo.path("fresh.txt"), "fresh\n",
                    [&outcome](Result<void> result) { outcome = std::move(result); });
    ASSERT_TRUE(controller->waitForIdle(kWait));
    ASSERT_TRUE(outcome.has_value() && outcome->has_value());
    EXPECT_TRUE(viewer.leftTitle().startsWith(QStringLiteral("Index")));
    EXPECT_TRUE(viewer.leftText().isEmpty());
    ASSERT_EQ(viewer.diff().blocks().size(), 1U);
    EXPECT_EQ(viewer.diff().blocks()[0].kind(), vcs::LineChangeKind::Added);
}

TEST(GitUiE2E, ChangeMarkersFollowTheHeadVersion) {
    FROST_REQUIRE_OFFSCREEN();
    TempRepo repo("ui-markers");
    repo.init();
    repo.write("notes.txt", "one\ntwo\nthree\n");
    repo.commitAll("initial");
    repo.write("notes.txt", "one\nTWO\nthree\nfour\n");
    auto controller = controllerFor(repo);
    test::HarnessOptions options;
    options.path = repo.path("notes.txt");
    test::EditorHarness h(repo.read("notes.txt"), options);
    GitController* git = controller.get();
    EditorChangeMarkers markers(*h.view, [git](const std::string& path, GitController::ContentCallback done) {
        git->readHeadContent(path, std::move(done));
    });
    ASSERT_TRUE(controller->waitForIdle(kWait));
    ASSERT_TRUE(markers.hasBase());
    ASSERT_EQ(markers.changes().size(), 2U);
    EXPECT_EQ(markers.changes()[0].kind, vcs::LineChangeKind::Modified);
    EXPECT_EQ(markers.changes()[1].kind, vcs::LineChangeKind::Added);
    EXPECT_EQ(h.view->buildDisplayList().changeStripes.size(), 2U);
    EXPECT_EQ(markers.baseText(0), "two\n");

    // After a commit of the file the base is the new HEAD: no markers are left.
    QObject::connect(controller.get(), &GitController::statusChanged, &markers, &EditorChangeMarkers::refreshBase);
    controller->commit({repo.path("notes.txt")}, QStringLiteral("Edit notes"), false);
    ASSERT_TRUE(controller->waitForIdle(kWait));
    ASSERT_TRUE(controller->waitForIdle(kWait)); // The base read the status change queued.
    EXPECT_TRUE(markers.changes().empty());
    EXPECT_TRUE(h.view->lineChanges().empty());

    // A file with no HEAD version has no base.
    repo.write("other.txt", "x\n");
    test::HarnessOptions otherOptions;
    otherOptions.path = repo.path("other.txt");
    test::EditorHarness other("x\n", otherOptions);
    EditorChangeMarkers none(*other.view, [git](const std::string& path, GitController::ContentCallback done) {
        git->readHeadContent(path, std::move(done));
    });
    ASSERT_TRUE(controller->waitForIdle(kWait));
    EXPECT_FALSE(none.hasBase());
}

TEST(GitUiE2E, TheBranchWidgetChecksOutCreatesAndReportsARefusedCheckout) {
    FROST_REQUIRE_OFFSCREEN();
    TempRepo repo("ui-branches");
    repo.init();
    repo.write("a.txt", "main\n");
    repo.commitAll("initial");
    repo.git({"switch", "-q", "-c", "feature"});
    repo.write("a.txt", "feature\n");
    repo.commitAll("on feature");
    repo.git({"switch", "-q", "main"});
    repo.write("a.txt", "local edit\n"); // Blocks the checkout of feature.
    auto controller = controllerFor(repo);
    QWidget window;
    window.resize(400, 200);
    auto* widget = new BranchStatusWidget(*controller, &window);
    window.show();
    EXPECT_EQ(widget->text(), QStringLiteral("main"));

    ListPopup* popup = widget->openPopup();
    ASSERT_NE(popup, nullptr);
    ASSERT_TRUE(controller->waitForIdle(kWait));
    const std::vector<ListPopupItem> items = branchPopupItems(*controller);
    ASSERT_EQ(items.size(), 3U);
    EXPECT_EQ(items[0].data.toString(), QStringLiteral("new:"));
    EXPECT_EQ(items[1].text, QStringLiteral("feature"));
    EXPECT_EQ(items[2].text, QStringLiteral("main"));
    EXPECT_EQ(items[2].detail, QStringLiteral("current"));
    popup->closePopup(Popup::CloseReason::Dismissed);

    // The local edit blocks the checkout: the refusal names the file and nothing moves.
    widget->runItem(QStringLiteral("local:feature"));
    ASSERT_TRUE(controller->waitForIdle(kWait));
    EXPECT_TRUE(widget->lastError().contains(QStringLiteral("refused"))) << widget->lastError().toStdString();
    EXPECT_TRUE(widget->lastError().contains(QStringLiteral("a.txt")));
    EXPECT_TRUE(widget->toolTip().contains(widget->lastError()));
    EXPECT_EQ(controller->currentBranch(), QStringLiteral("main"));
    EXPECT_EQ(repo.read("a.txt"), "local edit\n");

    // Without the edit the checkout goes through.
    repo.git({"checkout", "--", "a.txt"});
    widget->runItem(QStringLiteral("local:feature"));
    ASSERT_TRUE(controller->waitForIdle(kWait));
    EXPECT_TRUE(widget->lastError().isEmpty());
    EXPECT_EQ(controller->currentBranch(), QStringLiteral("feature"));
    EXPECT_EQ(widget->text(), QStringLiteral("feature"));
    EXPECT_EQ(repo.read("a.txt"), "feature\n");

    // New Branch... asks for the name and switches to it.
    widget->runItem(QStringLiteral("new:"));
    ASSERT_NE(widget->newBranchPrompt(), nullptr);
    emit widget->newBranchPrompt()->submitted(QStringLiteral("topic"));
    ASSERT_TRUE(controller->waitForIdle(kWait));
    EXPECT_EQ(controller->currentBranch(), QStringLiteral("topic"));
    EXPECT_EQ(widget->text(), QStringLiteral("topic"));
    widget->newBranchPrompt()->closePopup(Popup::CloseReason::Accepted);

    // Current local branch submenu omits destructive self-actions (Checkout/Merge/Rebase/Delete).
    controller->readBranches();
    ASSERT_TRUE(controller->waitForIdle(kWait));
    std::unique_ptr<QMenu> menu(widget->buildMenu(&window));
    ASSERT_NE(menu, nullptr);
    QMenu* currentBranchMenu = nullptr;
    for (QAction* act : menu->actions()) {
        if (act->menu() != nullptr && act->text().contains(QStringLiteral("(current)"))) {
            currentBranchMenu = act->menu();
            break;
        }
    }
    ASSERT_NE(currentBranchMenu, nullptr);
    QStringList currentActions;
    for (QAction* act : currentBranchMenu->actions()) {
        if (!act->isSeparator()) {
            currentActions.push_back(act->text());
        }
    }
    EXPECT_TRUE(currentActions.contains(QStringLiteral("Rename Branch...")));
    EXPECT_FALSE(currentActions.contains(QStringLiteral("Delete Branch")));
    EXPECT_FALSE(currentActions.contains(QStringLiteral("Checkout")));
}

TEST(GitUiE2E, UnstashDropConfirmsRenumbersRemainingStashesAndDisablesButtonsWhenEmpty) {
    FROST_REQUIRE_OFFSCREEN();
    TempRepo repo("ui-stash-drop");
    repo.init();
    repo.write("a.txt", "base\n");
    repo.commitAll("initial");
    repo.write("a.txt", "first change\n");
    repo.git({"stash", "push", "-m", "first stash"});
    repo.write("a.txt", "second change\n");
    repo.git({"stash", "push", "-m", "second stash"});

    auto controller = controllerFor(repo);
    QWidget window;
    window.resize(400, 200);
    auto* widget = new BranchStatusWidget(*controller, &window);
    window.show();

    bool verifiedDialog = false;
    QTimer driver;
    driver.setInterval(10);
    QObject::connect(&driver, &QTimer::timeout, &window, [&] {
        QDialog* dialog = nullptr;
        for (QWidget* top : QApplication::topLevelWidgets()) {
            if (auto* d = qobject_cast<QDialog*>(top);
                d != nullptr && d->isVisible() && d->windowTitle() == QStringLiteral("Unstash Changes")) {
                dialog = d;
                break;
            }
        }
        if (dialog == nullptr) {
            return;
        }
        driver.stop();
        auto* list = dialog->findChild<QListWidget*>();
        ASSERT_NE(list, nullptr);
        QPushButton* popBtn = nullptr;
        QPushButton* applyBtn = nullptr;
        QPushButton* dropBtn = nullptr;
        for (QPushButton* btn : dialog->findChildren<QPushButton*>()) {
            if (btn->text() == QStringLiteral("Pop Stash"))
                popBtn = btn;
            else if (btn->text() == QStringLiteral("Apply Stash"))
                applyBtn = btn;
            else if (btn->text() == QStringLiteral("Drop Stash"))
                dropBtn = btn;
        }
        ASSERT_NE(popBtn, nullptr);
        ASSERT_NE(applyBtn, nullptr);
        ASSERT_NE(dropBtn, nullptr);
        ASSERT_EQ(list->count(), 2);
        EXPECT_EQ(list->item(0)->data(Qt::UserRole).toInt(), 0);
        EXPECT_EQ(list->item(1)->data(Qt::UserRole).toInt(), 1);
        EXPECT_TRUE(popBtn->isEnabled());
        EXPECT_TRUE(applyBtn->isEnabled());
        EXPECT_TRUE(dropBtn->isEnabled());

        const auto clickDropWithAnswer = [&](QMessageBox::StandardButton button) {
            QTimer::singleShot(0, dialog, [button] {
                for (QWidget* top : QApplication::topLevelWidgets()) {
                    if (auto* box = qobject_cast<QMessageBox*>(top); box != nullptr && box->isVisible()) {
                        if (QAbstractButton* target = box->button(button)) {
                            target->click();
                        }
                        break;
                    }
                }
            });
            dropBtn->click();
        };

        // Declining confirmation keeps both stashes intact.
        list->setCurrentRow(0);
        clickDropWithAnswer(QMessageBox::No);
        EXPECT_EQ(list->count(), 2);

        // Confirming drop of stash@{0} renumbers remaining stash@{1} -> stash@{0}.
        clickDropWithAnswer(QMessageBox::Yes);
        ASSERT_EQ(list->count(), 1);
        EXPECT_EQ(list->item(0)->data(Qt::UserRole).toInt(), 0);
        EXPECT_TRUE(list->item(0)->text().startsWith(QStringLiteral("stash@{0}:")))
            << list->item(0)->text().toStdString();
        EXPECT_TRUE(list->item(0)->text().contains(QStringLiteral("first stash")));
        ASSERT_TRUE(controller->waitForIdle(kWait));

        // Dropping the last stash disables Pop/Apply/Drop buttons.
        clickDropWithAnswer(QMessageBox::Yes);
        EXPECT_EQ(list->count(), 0);
        EXPECT_FALSE(popBtn->isEnabled());
        EXPECT_FALSE(applyBtn->isEnabled());
        EXPECT_FALSE(dropBtn->isEnabled());
        ASSERT_TRUE(controller->waitForIdle(kWait));

        verifiedDialog = true;
        dialog->reject();
    });
    driver.start();
    widget->runItem(QStringLiteral("unstash:"));
    ASSERT_TRUE(controller->waitForIdle(kWait));
    const auto deadline = std::chrono::steady_clock::now() + kWait;
    while (!verifiedDialog && std::chrono::steady_clock::now() < deadline) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        std::this_thread::sleep_for(5ms);
    }
    driver.stop();
    EXPECT_TRUE(verifiedDialog);
    EXPECT_TRUE(trimmed(repo.git({"stash", "list"})).empty());
}

TEST(GitUiE2E, TheActionsPushThroughTheControllerAndTheConsoleShowsTheCommands) {
    FROST_REQUIRE_OFFSCREEN();
    TempRepo repo("ui-actions");
    const std::string bare = TempRepo::join(repo.root(), "origin.git");
    repo.git({"init", "-q", "--bare", bare}, 0, repo.root());
    repo.init();
    repo.git({"remote", "add", "origin", bare});
    repo.write("a.txt", "one\n");
    repo.commitAll("first");
    auto controller = controllerFor(repo);
    GitConsoleView console(*controller);

    input::ActionRegistry registry;
    int commitWindows = 0;
    std::vector<QString> confirmations;
    GitActionTargets targets;
    targets.openCommitWindow = [&commitWindows] { ++commitWindows; };
    targets.currentFile = [&repo] { return repo.path("a.txt"); };
    targets.confirm = [&confirmations](const QString& title, const QString&) {
        confirmations.push_back(title);
        return false;
    };
    ASSERT_TRUE(registerGitActions(registry, *controller, targets).has_value());
    EXPECT_FALSE(registerGitActions(registry, *controller, {}).has_value()); // Ids are taken.
    for (const std::string_view id : {git_actions::kCommit, git_actions::kPush, git_actions::kUpdateProject,
                                      git_actions::kRollback, git_actions::kShowDiff, git_actions::kNextChange}) {
        EXPECT_TRUE(registry.find(id).has_value()) << id;
    }

    input::ActionContext trusted;
    trusted.trusted = true;
    input::ActionContext untrusted;
    const input::ActionId push = *registry.find(git_actions::kPush);
    EXPECT_EQ(registry.whyDisabled(push, untrusted), input::DisabledReason::Untrusted);
    // Show Diff only applies in the Commit window, Next Change only in a diff viewer.
    EXPECT_EQ(registry.whyDisabled(*registry.find(git_actions::kShowDiff), trusted),
              input::DisabledReason::NotApplicable);
    input::ActionContext inDiff = trusted;
    inDiff.keys.set(input::ContextKey::DiffViewFocus);
    EXPECT_EQ(registry.whyDisabled(*registry.find(git_actions::kNextChange), inDiff), input::DisabledReason::Callback);
    EXPECT_EQ(registry.info(*registry.find(git_actions::kNextChange)).priority, 1);

    EXPECT_EQ(registry.tryInvoke(*registry.find(git_actions::kCommit), trusted), input::InvokeResult::Ran);
    EXPECT_EQ(commitWindows, 1);
    // Rollback asks first; declined, nothing runs.
    repo.write("a.txt", "edited\n");
    EXPECT_EQ(registry.tryInvoke(*registry.find(git_actions::kRollback), trusted), input::InvokeResult::Ran);
    EXPECT_EQ(confirmations, std::vector<QString>{QStringLiteral("Rollback Changes")});
    ASSERT_TRUE(controller->waitForIdle(kWait));
    EXPECT_EQ(repo.read("a.txt"), "edited\n");

    // Push: the first one sets the upstream.
    std::vector<std::pair<int, bool>> finished;
    QObject::connect(controller.get(), &GitController::operationFinished,
                     [&finished](int kind, bool ok, const QString&) { finished.emplace_back(kind, ok); });
    EXPECT_EQ(registry.tryInvoke(push, trusted), input::InvokeResult::Ran);
    ASSERT_TRUE(controller->waitForIdle(kWait));
    ASSERT_EQ(finished.size(), 1U);
    EXPECT_EQ(finished[0], std::make_pair(static_cast<int>(vcs::GitOperationKind::Push), true));
    EXPECT_EQ(trimmed(repo.git({"rev-parse", "main"}, 0, bare)), trimmed(repo.git({"rev-parse", "HEAD"})));
    EXPECT_TRUE(console.toPlainText().contains(QStringLiteral("> git push --set-upstream origin main")))
        << console.toPlainText().toStdString();

    // Update Project pulls (nothing new) and Fetch fetches; both land in the console.
    EXPECT_EQ(registry.tryInvoke(*registry.find(git_actions::kUpdateProject), trusted), input::InvokeResult::Ran);
    ASSERT_TRUE(controller->waitForIdle(kWait));
    EXPECT_EQ(registry.tryInvoke(*registry.find(git_actions::kFetch), trusted), input::InvokeResult::Ran);
    ASSERT_TRUE(controller->waitForIdle(kWait));
    ASSERT_EQ(finished.size(), 3U);
    EXPECT_TRUE(finished[1].second);
    EXPECT_TRUE(finished[2].second);
    EXPECT_TRUE(console.toPlainText().contains(QStringLiteral("> git pull --no-edit --no-rebase")));
    EXPECT_TRUE(console.toPlainText().contains(QStringLiteral("> git fetch --all --prune")));

    // A force push without the confirmation does not run.
    EXPECT_EQ(registry.tryInvoke(*registry.find(git_actions::kForcePush), trusted), input::InvokeResult::Ran);
    ASSERT_TRUE(controller->waitForIdle(kWait));
    EXPECT_EQ(finished.size(), 3U);
    EXPECT_EQ(confirmations.back(), QStringLiteral("Force Push"));
}

} // namespace
} // namespace frost::ui
