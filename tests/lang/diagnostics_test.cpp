// SPDX-License-Identifier: Apache-2.0
//
// Unit tests for the live diagnostics model (diagnostics.hpp): decoding publishDiagnostics
// (severity, code, source, related information, version), mapping to a frost::text snapshot, and
// DiagnosticsStore (replace, clear, Problems order, counts, listeners).

#include "frost/io/async_process.hpp"
#include "frost/io/reactor.hpp"
#include "frost/lang/clangd.hpp"
#include "frost/lang/diagnostics.hpp"
#include "frost/lang/uri.hpp"
#include "frost/sched/lane.hpp"
#include "frost/sched/thread_pool.hpp"
#include "frost/text/document.hpp"

#include "lang/fake_server.hpp"
#include <gtest/gtest.h>

#include <atomic>
#include <chrono>
#include <memory>
#include <string>
#include <vector>

namespace {

using frost::lang::DiagnosticSeverity;
using frost::lang::DiagnosticsStore;
using frost::lang::FileDiagnostics;
using frost::lang::Json;
using frost::lang::LiveDiagnostic;
using frost::lang::PositionEncoding;

#ifdef _WIN32
const std::string& kFile() {
    static const std::string value = "C:\\src\\main.cpp";
    return value;
}
const std::string& kHeader() {
    static const std::string value = "C:\\src\\main.h";
    return value;
}
#else
const std::string& kFile() {
    static const std::string value = "/src/main.cpp";
    return value;
}
const std::string& kHeader() {
    static const std::string value = "/src/main.h";
    return value;
}
#endif

Json range(int l1, int c1, int l2, int c2) {
    return Json::object()
        .set("start", Json::object().set("line", l1).set("character", c1))
        .set("end", Json::object().set("line", l2).set("character", c2));
}

Json publish() {
    return Json::object()
        .set("uri", frost::lang::pathToUri(kFile()).value())
        .set("version", 3)
        .set("diagnostics",
             Json::array({
                 Json::object()
                     .set("range", range(1, 4, 1, 7))
                     .set("severity", 1)
                     .set("code", "undeclared_var_use")
                     .set("source", "clang")
                     .set("message", "Use of undeclared identifier 'foo'")
                     .set("relatedInformation",
                          Json::array({Json::object()
                                           .set("location", Json::object()
                                                                .set("uri", frost::lang::pathToUri(kHeader()).value())
                                                                .set("range", range(9, 0, 9, 3)))
                                           .set("message", "declared here")})),
                 Json::object().set("range", range(0, 0, 0, 1)).set("severity", 2).set("code", 42).set("message", "w"),
                 Json::object().set("message", "no range: skipped"),
                 Json::object().set("range", range(0, 2, 0, 3)).set("message", "no severity: error"),
             }));
}

TEST(Diagnostics, DecodesPublishDiagnostics) {
    auto decoded = frost::lang::decodePublishDiagnostics(publish());
    ASSERT_TRUE(decoded.has_value()) << decoded.error().describe();
    EXPECT_EQ(decoded->file, kFile());
    EXPECT_EQ(decoded->lspVersion, 3);
    ASSERT_EQ(decoded->diagnostics.size(), 3U);
    const LiveDiagnostic& first = decoded->diagnostics[0];
    EXPECT_EQ(first.severity, DiagnosticSeverity::Error);
    EXPECT_EQ(first.code, "undeclared_var_use");
    EXPECT_EQ(first.source, "clang");
    EXPECT_EQ(first.file, kFile());
    EXPECT_EQ(first.line, 2);
    EXPECT_EQ(first.column, 5);
    ASSERT_EQ(first.related.size(), 1U);
    EXPECT_EQ(first.related[0].file, kHeader());
    EXPECT_EQ(first.related[0].line, 10);
    EXPECT_EQ(first.related[0].message, "declared here");
    EXPECT_EQ(decoded->diagnostics[1].severity, DiagnosticSeverity::Warning);
    EXPECT_EQ(decoded->diagnostics[1].code, "42");
    EXPECT_EQ(decoded->diagnostics[2].severity, DiagnosticSeverity::Error);
}

TEST(Diagnostics, RejectsParamsWithoutUriOrList) {
    EXPECT_FALSE(frost::lang::decodePublishDiagnostics(Json::object().set("diagnostics", Json::array())).has_value());
    EXPECT_FALSE(frost::lang::decodePublishDiagnostics(Json::object().set("uri", "file:///x")).has_value());
    EXPECT_FALSE(
        frost::lang::decodePublishDiagnostics(Json::object().set("uri", "untitled:1").set("diagnostics", Json::array()))
            .has_value());
}

TEST(Diagnostics, MapsToTheSnapshotTheServerSaw) {
    auto document = frost::text::Document::fromUtf8("int x;\nint foo();\n");
    ASSERT_TRUE(document.has_value());
    auto decoded = frost::lang::decodePublishDiagnostics(publish());
    ASSERT_TRUE(decoded.has_value());
    frost::lang::mapToSnapshot(*decoded, document->text(), PositionEncoding::Utf8);
    EXPECT_EQ(decoded->textVersion, document->text().version());
    ASSERT_TRUE(decoded->diagnostics[0].range.has_value());
    EXPECT_EQ(decoded->diagnostics[0].range->begin, frost::ByteOffset{11});
    EXPECT_EQ(decoded->diagnostics[0].range->end, frost::ByteOffset{14});
    EXPECT_EQ(document->text().text(*decoded->diagnostics[0].range), "foo");
}

TEST(DiagnosticsStoreTest, PublishReplaceClearAndOrder) {
    DiagnosticsStore store;
    std::vector<std::size_t> heard;
    const auto listener =
        store.addListener([&](const FileDiagnostics& set) { heard.push_back(set.diagnostics.size()); });
    auto decoded = frost::lang::decodePublishDiagnostics(publish());
    ASSERT_TRUE(decoded.has_value());
    store.publish(*decoded);
    EXPECT_EQ(store.count(DiagnosticSeverity::Error), 2U);
    EXPECT_EQ(store.count(DiagnosticSeverity::Warning), 1U);
    const auto problems = store.problems();
    ASSERT_EQ(problems.size(), 3U);
    EXPECT_EQ(problems[0].line, 1); // Ordered by line, then column.
    EXPECT_EQ(problems[0].column, 1);
    EXPECT_EQ(problems[1].column, 3);
    EXPECT_EQ(problems[2].line, 2);
    ASSERT_TRUE(store.forFile(kFile()).has_value());
    const std::uint64_t generation = store.generation();

    FileDiagnostics empty;
    empty.file = kFile();
    empty.uri = decoded->uri;
    store.publish(empty); // An empty publish clears the file.
    EXPECT_GT(store.generation(), generation);
    EXPECT_TRUE(store.files().empty());
    EXPECT_TRUE(store.problems().empty());

    store.publish(*decoded);
    store.clear();
    EXPECT_TRUE(store.files().empty());
    store.removeListener(listener);
    store.publish(*decoded);
    EXPECT_EQ(heard, (std::vector<std::size_t>{3, 0, 3, 0}));
}

TEST(ClangdServiceDiagnostics, DropsClosedStaleEvictedAndClearsOnCrash) {
    using namespace std::chrono_literals;
    struct FakeProcessState {
        std::unique_ptr<frost::test::MemoryPipe> pipe;
        std::unique_ptr<frost::test::FakeServer> server;
        std::atomic<bool> terminated{false};
    };
    class FakeAsyncProcess final : public frost::io::IAsyncProcess {
    public:
        FakeAsyncProcess(std::shared_ptr<FakeProcessState> s, frost::sched::IScheduler& sch)
            : state(std::move(s)), stream(state->pipe->clientStream()), scheduler(sch) {}
        frost::io::ProcessId pid() const noexcept override { return 4242; }
        frost::sched::Task<frost::Result<std::size_t>> readStdout(std::span<char> buffer,
                                                                  std::stop_token token) override {
            auto keep = stream;
            co_return co_await keep->read(buffer, token);
        }
        frost::sched::Task<frost::Result<std::size_t>> readStderr(std::span<char>, std::stop_token) override {
            co_return frost::Result<std::size_t>(0);
        }
        frost::sched::Task<frost::Result<void>> writeStdin(std::string bytes, std::stop_token token) override {
            auto keep = stream;
            co_return co_await keep->write(std::move(bytes), token);
        }
        void closeStdin() noexcept override { stream->closeWrite(); }
        frost::sched::Task<frost::Result<frost::io::ExitStatus>> exited(std::stop_token token) override {
            auto s = state;
            while (!s->terminated.load()) {
                if (token.stop_requested()) {
                    co_return frost::fail(frost::ErrorCode::Cancelled, "stopped");
                }
                if (!co_await scheduler.sleepFor(5ms, token)) {
                    co_return frost::fail(frost::ErrorCode::Cancelled, "stopped");
                }
            }
            co_return frost::io::ExitStatus{.exitCode = 1, .signal = 0};
        }
        frost::Result<void> terminate() override {
            state->terminated.store(true);
            state->pipe->serverCloseOutput();
            return {};
        }
        frost::sched::Task<frost::Result<frost::io::ProcessResult>> communicate(std::string, frost::IClock::Duration,
                                                                                std::stop_token) override {
            co_return frost::fail(frost::ErrorCode::Unsupported, "unused");
        }

        std::shared_ptr<FakeProcessState> state;
        std::shared_ptr<frost::lang::IByteStream> stream;
        frost::sched::IScheduler& scheduler;
    };
    class FakeLauncher final : public frost::io::IProcessLauncher {
    public:
        explicit FakeLauncher(std::shared_ptr<FakeProcessState> s) : state(std::move(s)) {}
        frost::Result<std::unique_ptr<frost::io::IProcess>> launch(const frost::io::ProcessSpec&) override {
            return frost::fail(frost::ErrorCode::Unsupported, "unused");
        }
        frost::Result<std::unique_ptr<frost::io::IAsyncProcess>>
        launchAsync(const frost::io::ProcessSpec&, const frost::io::AsyncContext& context) override {
            return std::make_unique<FakeAsyncProcess>(state, context.scheduler);
        }
        std::shared_ptr<FakeProcessState> state;
    };

    auto reactor = frost::io::Reactor::create(frost::io::ReactorOptions{1, "frost-diag-test"});
    ASSERT_TRUE(reactor.has_value());
    frost::sched::ThreadPool pool(frost::sched::ThreadPoolOptions{.workerCount = 2});
    auto state = std::make_shared<FakeProcessState>();
    state->pipe = std::make_unique<frost::test::MemoryPipe>(pool);
    state->server =
        std::make_unique<frost::test::FakeServer>(*state->pipe, [](frost::test::FakeServer& s, const Json& message) {
            if (message.stringAt("method") == "initialize") {
                s.respond(*message.find("id"),
                          Json::object().set("capabilities", Json::object().set("positionEncoding", "utf-8")));
            } else if (message.stringAt("method") == "shutdown") {
                s.respond(*message.find("id"), Json());
            }
            return true;
        });

    FakeLauncher launcher(state);
    {
        frost::lang::ClangdServiceOptions options;
        options.clangdPath = kFile();
        options.workspaceRoot = std::string(frost::io::parentPath(kFile()));
        options.historyPerDocument = 2;
        options.restart.maxConsecutiveCrashes = 0;
        frost::lang::ClangdService service(launcher, frost::io::AsyncContext{**reactor, pool}, std::move(options));
        ASSERT_TRUE(service.start().has_value());
        ASSERT_TRUE(frost::test::eventually([&] { return service.state() == frost::lang::ClangdState::Running; }));

        auto docA = frost::text::Document::fromUtf8("int a = 1;\n");
        auto docB = frost::text::Document::fromUtf8("int b = 1;\n");
        ASSERT_TRUE(docA.has_value() && docB.has_value());
        ASSERT_TRUE(service.openDocument(kFile(), docA->text()).has_value());
        ASSERT_TRUE(service.openDocument(kHeader(), docB->text()).has_value());

        const auto makePublish = [](const std::string& path, std::int64_t version, const std::string& msg) {
            return Json::object()
                .set("uri", frost::lang::pathToUri(path).value())
                .set("version", version)
                .set("diagnostics",
                     Json::array(
                         {Json::object().set("range", range(0, 0, 0, 3)).set("severity", 1).set("message", msg)}));
        };

        // 1. Current version publishes cleanly.
        state->server->notifyClient("textDocument/publishDiagnostics", makePublish(kFile(), 1, "err-v1"));
        ASSERT_TRUE(frost::test::eventually([&] {
            const auto d = service.diagnostics().forFile(kFile());
            return d.has_value() && d->diagnostics.size() == 1U && d->diagnostics[0].message == "err-v1";
        }));
        EXPECT_EQ(service.diagnosedVersion(kFile()), 1);

        // 2. Edit docA to v2, v3, v4 (historyPerDocument = 2 evicts v1 and v2).
        for (int i = 0; i < 3; ++i) {
            auto ch = docA->replace(frost::text::ByteRange{frost::ByteOffset{0}, frost::ByteOffset{0}}, " ",
                                    frost::text::EditContext{});
            ASSERT_TRUE(ch.has_value());
            ASSERT_TRUE(service.changeDocument(kFile(), *ch, docA->text()).has_value());
        }
        ASSERT_EQ(service.documentVersion(kFile()), 4);

        // Stale (v3, still in history) and evicted (v2) publishes must be suppressed.
        state->server->notifyClient("textDocument/publishDiagnostics", makePublish(kFile(), 3, "stale-v3"));
        state->server->notifyClient("textDocument/publishDiagnostics", makePublish(kFile(), 2, "evicted-v2"));
        // Current (v4) must be published.
        state->server->notifyClient("textDocument/publishDiagnostics", makePublish(kFile(), 4, "current-v4"));
        ASSERT_TRUE(frost::test::eventually([&] {
            const auto d = service.diagnostics().forFile(kFile());
            return d.has_value() && d->diagnostics.size() == 1U && d->diagnostics[0].message == "current-v4";
        }));
        EXPECT_EQ(service.diagnosedVersion(kFile()), 4);

        // Out-of-order older version (v3 < diagnosedVersion 4) must not regress diagnosedVersion or overwrite store.
        state->server->notifyClient("textDocument/publishDiagnostics", makePublish(kFile(), 3, "regress-v3"));

        // 3. Closed document must not be resurrected by a late publishDiagnostics.
        ASSERT_TRUE(service.closeDocument(kHeader()).has_value());
        state->server->notifyClient("textDocument/publishDiagnostics", makePublish(kHeader(), 1, "ghost"));

        // Sync via a second current publish on kFile to ensure all prior notifications were processed in order.
        state->server->notifyClient("textDocument/publishDiagnostics", makePublish(kFile(), 4, "sync-v4"));
        ASSERT_TRUE(frost::test::eventually([&] {
            const auto d = service.diagnostics().forFile(kFile());
            return d.has_value() && d->diagnostics.size() == 1U && d->diagnostics[0].message == "sync-v4";
        }));
        EXPECT_EQ(service.diagnosedVersion(kFile()), 4);
        EXPECT_FALSE(service.diagnostics().forFile(kHeader()).has_value());

        // 4. Server crash clears open-document diagnostics on Restarting/Failed.
        ASSERT_TRUE(service.killServerForTesting().has_value());
        ASSERT_TRUE(frost::test::eventually([&] { return service.state() == frost::lang::ClangdState::Failed; }));
        EXPECT_FALSE(service.diagnostics().forFile(kFile()).has_value());

        pool.spawn(frost::sched::Lane::UserVisible, service.stop()).join();
    }
    state->server.reset();
    (*reactor)->shutdown();
    pool.shutdown();
}

} // namespace
