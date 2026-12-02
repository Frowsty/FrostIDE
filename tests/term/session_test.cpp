// SPDX-License-Identifier: Apache-2.0
//
// Unit tests for frost::term::TerminalSession over the FakePtyLauncher: output reaches the screen,
// input reaches the terminal, query answers go back to the child, the observer's notifications, the
// exit status, resize and close.

#include "frost/term/fake_pty.hpp"
#include "frost/term/session.hpp"

#include <gtest/gtest.h>

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <latch>
#include <memory>
#include <mutex>
#include <string>
#include <thread>

namespace {

using namespace std::chrono_literals;
using frost::term::FakePtyLauncher;
using frost::term::KeyMods;
using frost::term::PtySize;
using frost::term::SessionObserver;
using frost::term::TerminalSession;
using frost::term::TermKey;
using frost::term::VtScreen;

constexpr auto kTimeout = 10s;

std::unique_ptr<TerminalSession> startSession(FakePtyLauncher& launcher, SessionObserver observer = {}) {
    auto session = TerminalSession::start(launcher, frost::term::ptyProcessSpec("/bin/fake"), PtySize{40, 10}, 100,
                                          std::move(observer));
    EXPECT_TRUE(session.has_value());
    return session ? std::move(*session) : nullptr;
}

TEST(TerminalSession, OutputReachesTheScreenAndInputTheTerminal) {
    FakePtyLauncher launcher;
    auto session = startSession(launcher);
    ASSERT_NE(session, nullptr);
    ASSERT_EQ(launcher.count(), 1U);
    const auto pty = launcher.pty(0);
    EXPECT_EQ(launcher.specs()[0].executable, "/bin/fake");
    EXPECT_EQ(pty->size(), (PtySize{40, 10}));

    pty->print("$ prompt");
    EXPECT_TRUE(session->waitForText("$ prompt", kTimeout));
    EXPECT_EQ(session->read([](const VtScreen& screen) { return screen.cursor().column; }), 8);

    session->sendChar(U'l', {});
    session->sendChar(U's', {});
    session->sendKey(TermKey::Enter, {});
    session->sendChar(U'c', KeyMods{false, true, false});
    EXPECT_TRUE(pty->waitForInput("ls\r\x03", kTimeout));
}

TEST(TerminalSession, QueryAnswersGoBackToTheChild) {
    FakePtyLauncher launcher;
    auto session = startSession(launcher);
    ASSERT_NE(session, nullptr);
    launcher.pty(0)->print("\x1b[2;3H\x1b[6n");
    EXPECT_TRUE(launcher.pty(0)->waitForInput("\x1b[2;3R", kTimeout));
}

TEST(TerminalSession, ObserverSeesChangesTitlesBellsAndTheExit) {
    FakePtyLauncher launcher;
    std::atomic<int> changes{0};
    std::atomic<int> bells{0};
    std::atomic<int> exitCode{-1};
    std::string title;
    std::atomic<bool> titled{false};
    SessionObserver observer;
    observer.changed = [&] { ++changes; };
    observer.bell = [&] { ++bells; };
    observer.titleChanged = [&](const std::string& value) {
        title = value;
        titled = true;
    };
    observer.exited = [&](frost::io::ExitStatus status) { exitCode = status.exitCode; };
    auto session = startSession(launcher, std::move(observer));
    ASSERT_NE(session, nullptr);
    const auto pty = launcher.pty(0);

    pty->print("one\x1b]0;build\x07\a");
    ASSERT_TRUE(session->waitForText("one", kTimeout));
    const auto deadline = std::chrono::steady_clock::now() + kTimeout;
    while ((!titled || bells == 0) && std::chrono::steady_clock::now() < deadline) {
        std::this_thread::sleep_for(1ms);
    }
    EXPECT_TRUE(titled);
    EXPECT_EQ(title, "build");
    EXPECT_EQ(bells, 1);
    EXPECT_EQ(changes, 1);
    // Coalesced until acknowledged.
    pty->print("two");
    ASSERT_TRUE(session->waitForText("two", kTimeout));
    EXPECT_EQ(changes, 1);
    session->acknowledge();
    pty->print("three");
    ASSERT_TRUE(session->waitForText("three", kTimeout));
    while (changes < 2 && std::chrono::steady_clock::now() < deadline) {
        std::this_thread::sleep_for(1ms);
    }
    EXPECT_EQ(changes, 2);

    EXPECT_TRUE(session->running());
    pty->exit(3);
    while (exitCode == -1 && std::chrono::steady_clock::now() < deadline) {
        std::this_thread::sleep_for(1ms);
    }
    EXPECT_EQ(exitCode, 3);
    EXPECT_FALSE(session->running());
    EXPECT_EQ(session->exitStatus()->exitCode, 3);
}

TEST(TerminalSession, ResizeReachesTheScreenAndTheTerminal) {
    FakePtyLauncher launcher;
    auto session = startSession(launcher);
    ASSERT_NE(session, nullptr);
    ASSERT_TRUE(session->resize(PtySize{100, 30}).has_value());
    EXPECT_EQ(launcher.pty(0)->size(), (PtySize{100, 30}));
    EXPECT_EQ(launcher.pty(0)->resizeCount(), 1);
    EXPECT_EQ(session->read([](const VtScreen& screen) { return screen.columns(); }), 100);
}

TEST(TerminalSession, CloseEndsTheTerminal) {
    FakePtyLauncher launcher;
    auto session = startSession(launcher);
    ASSERT_NE(session, nullptr);
    const auto pty = launcher.pty(0);
    session->close();
    EXPECT_TRUE(pty->closed());
    EXPECT_EQ(session->exitStatus()->exitCode, frost::io::kTerminatedExitCode);
    session->close();            // Idempotent.
    session->sendChar(U'x', {}); // Dropped, not crashed.
    EXPECT_EQ(pty->input(), "");
}

TEST(TerminalSession, StartFailsWhenTheLauncherDoes) {
    FakePtyLauncher launcher;
    launcher.failNext();
    auto session = TerminalSession::start(launcher, frost::term::ptyProcessSpec("/bin/fake"), PtySize{40, 10}, 100, {});
    EXPECT_FALSE(session.has_value());
}

TEST(TerminalSession, ConcurrentCloseSerializesAndWaitsForTeardown) {
    struct Shared {
        std::latch closeEntered{1};
        std::latch allowFinish{1};
        std::atomic<bool> teardownDone{false};
        std::mutex mutex;
        std::condition_variable cv;
        bool closed = false;
    };
    auto shared = std::make_shared<Shared>();

    class SlowClosePty final : public frost::term::IPty {
    public:
        explicit SlowClosePty(std::shared_ptr<Shared> s) : m_shared(std::move(s)) {}
        frost::io::ProcessId pid() const noexcept override { return 42; }
        frost::Result<void> write(std::string_view) override { return {}; }
        frost::Result<std::size_t> read(std::span<char>) override {
            std::unique_lock lock(m_shared->mutex);
            m_shared->cv.wait(lock, [this] { return m_shared->closed; });
            return std::size_t{0};
        }
        frost::Result<void> resize(PtySize) override { return {}; }
        frost::Result<frost::io::ExitStatus> wait(std::optional<frost::IClock::Duration>) override {
            std::unique_lock lock(m_shared->mutex);
            m_shared->cv.wait(lock, [this] { return m_shared->closed; });
            return frost::io::ExitStatus{.exitCode = frost::io::kTerminatedExitCode, .signal = 0};
        }
        frost::Result<std::vector<frost::io::ContainedProcess>> containedProcesses() override { return {}; }
        void close() noexcept override {
            if (!m_firstClose.exchange(true, std::memory_order_acq_rel)) {
                m_shared->closeEntered.count_down();
                m_shared->allowFinish.wait();
                {
                    std::lock_guard lock(m_shared->mutex);
                    m_shared->closed = true;
                }
                m_shared->cv.notify_all();
                m_shared->teardownDone.store(true, std::memory_order_release);
            }
        }

    private:
        std::shared_ptr<Shared> m_shared;
        std::atomic<bool> m_firstClose{false};
    };

    class SlowCloseLauncher final : public frost::term::IPtyLauncher {
    public:
        explicit SlowCloseLauncher(std::shared_ptr<Shared> s) : m_shared(std::move(s)) {}
        frost::Result<std::unique_ptr<frost::term::IPty>> open(const frost::io::ProcessSpec&, PtySize) override {
            return std::make_unique<SlowClosePty>(m_shared);
        }

    private:
        std::shared_ptr<Shared> m_shared;
    };

    SlowCloseLauncher launcher(shared);
    auto session = TerminalSession::start(launcher, frost::term::ptyProcessSpec("/bin/fake"), PtySize{40, 10}, 100, {});
    ASSERT_TRUE(session.has_value());

    std::thread first([&] { (*session)->close(); });
    shared->closeEntered.wait();

    std::atomic<bool> secondReturned{false};
    std::thread second([&] {
        (*session)->close();
        secondReturned.store(true, std::memory_order_release);
    });

    std::this_thread::sleep_for(30ms);
    EXPECT_FALSE(secondReturned.load(std::memory_order_acquire));

    shared->allowFinish.count_down();
    first.join();
    second.join();

    EXPECT_TRUE(shared->teardownDone.load(std::memory_order_acquire));
    EXPECT_TRUE(secondReturned.load(std::memory_order_acquire));
}

} // namespace
