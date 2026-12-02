// SPDX-License-Identifier: Apache-2.0
//
// clangd for C++ intelligence (PLAN.md section 2 "Semantic engine"; W2, ADR 0036): finding the
// executable, its command line, and ClangdService, which runs clangd as a supervised child
// (restart with backoff after a crash, clean shutdown with a time limit, stderr to frost::log),
// keeps the open documents in sync and collects the live diagnostics.
/*
 * Finding clangd (findClangd): the tools.clangd.path setting when it is set (it must then name
 * an existing absolute file; there is no fallback, so a typo is reported, not papered over); else
 * the bundled frost-clang beside the application (CPP-7), with its actual feature-module handshake;
 * then the pinned LLVM (sdk/sdk.lock.json): first the stock clangd bundled beside this executable (<exe
 * dir>/llvm-<pinned version>/bin, staged by tools/stage.ps1 and tools/stage.sh, then <exe
 * dir>/llvm/bin, <exe dir>/bin and <exe dir>), then $FROST_SDK/llvm-<pinned version>/bin and
 * $FROST_LLVM_ROOT/bin when they are set (tools/env.ps1 and ~/sdk/env.sh set them for development
 * and tests; there is no machine-specific default root, FND-10); else the directories of PATH,
 * searched here (never by the OS) so the result is an absolute path that IProcessLauncher can start.
 *
 * Command line (clangdArguments): --background-index, --header-insertion=never, --log=error,
 * --pch-storage=memory, -j=<cores / 2, at most 8> (ADR 0008 decision 4: a first index build of R3
 * at -j=4 needed about 8.1 GiB of commit; TODO(M3): the ResourceGovernor sizes -j by free commit),
 * --rename-file-limit=0, the trust-dependent flags of ClangdLaunchOptions, and
 * --compile-commands-dir=<dir> when a provider found a database. stdout carries LSP, stdin
 * takes it, stderr is clangd's log.
 *
 * Supervision. start() spawns the supervisor on the Background lane. Each round asks the
 * compile-commands provider, launches clangd through IProcessLauncher::launchAsync (contained:
 * Job Object or process group, so nothing outlives FrostIDE), runs the initialize handshake within
 * initializeTimeout, re-opens every open document, and waits for the process to exit. An exit
 * that stop() did not ask for is a crash: the next round starts after restartDelay() (doubling from
 * initialDelay up to maxDelay); a server that ran for stableAfter resets the count; more than
 * maxConsecutiveCrashes in a row ends in ClangdState::Failed. A failed launch (no such file)
 * fails at once. Diagnostics survive a restart until clangd republishes them.
 *
 * Documents. openDocument/changeDocument/saveDocument/closeDocument record the document and,
 * while clangd runs, post the matching notification at once (they never wait on clangd; PLAN.md
 * 3.4 "Keystroke -> paint"). LSP versions start at 1 per document and increase by one per change,
 * across restarts. Each document keeps the snapshots of its last historyPerDocument versions, so
 * a publish for an older version maps to the text clangd saw (and is marked stale).
 *
 * Inactive regions (ADR 0047). clangd's textDocument/inactiveRegions notifications are mapped to
 * the snapshot of the version clangd last published diagnostics for (both come from the same AST
 * build; the notification names no version), kept per open document and passed to the inactive
 * regions listeners, on the reader thread like the diagnostics. Closing a document clears them.
 *
 * Threads. Every member is thread-safe. Diagnostics are published from the connection's reader
 * (a scheduler worker). Lifetime: call stop() and wait for it before shutting down the reactor
 * and the scheduler; the destructor only requests the stop and kills the process (never blocks).
 */
#pragma once

#include "frost/core/clock.hpp"
#include "frost/core/error.hpp"
#include "frost/io/async_process.hpp"
#include "frost/io/process.hpp"
#include "frost/lang/compile_commands.hpp"
#include "frost/lang/diagnostics.hpp"
#include "frost/lang/json.hpp"
#include "frost/lang/lsp_client.hpp"
#include "frost/lang/semantic_tokens.hpp"
#include "frost/sched/scheduler.hpp"
#include "frost/sched/task.hpp"
#include "frost/text/document.hpp"
#include "frost/text/snapshot.hpp"

#include <chrono>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <stop_token>
#include <string>
#include <string_view>
#include <vector>

namespace frost::io {
class IFileSystem;
} // namespace frost::io

namespace frost::settings {
class SettingsSnapshot;
} // namespace frost::settings

namespace frost::lang {

// --- Finding clangd ------------------------------------------------------------------------------

enum class ClangdOrigin : std::uint8_t { Setting, PinnedSdk, Path, BundledFrost };

[[nodiscard]] std::string_view toString(ClangdOrigin origin) noexcept;

struct ClangdLocation {
    std::string path; // Absolute, normalised.
    ClangdOrigin origin = ClangdOrigin::Path;
};

// The inputs of findClangd, separated from the process environment so tests can supply them.
struct ClangdSearch {
    std::string configuredPath;              // tools.clangd.path; "" when unset.
    std::vector<std::string> sdkDirectories; // Pinned-LLVM bin directories, in order.
    std::string pathVariable;                // The PATH value.
    std::string bundledFrostPath;            // Exact bundled /MT engine beside the application, before SDK fallback.
};

// The LLVM version pinned in sdk/sdk.lock.json at build time ("23.1.4").
[[nodiscard]] std::string_view pinnedLlvmVersion() noexcept;

// tools.clangd.path from a settings snapshot.
[[nodiscard]] std::string configuredClangdPath(const settings::SettingsSnapshot& settings);

// The search this process would run: `configuredPath`, the bundled directories beside the
// executable, the SDK directories from FROST_SDK and FROST_LLVM_ROOT, and PATH (header comment).
[[nodiscard]] ClangdSearch defaultClangdSearch(std::string configuredPath = {});

// Errors: NotFound (the configured path is missing, or no candidate exists; the message lists
// what was tried), InvalidArgument (the configured path is not absolute).
[[nodiscard]] Result<ClangdLocation> findClangd(io::IFileSystem& fs, const ClangdSearch& search);

// Locates the Clang builtin resource directory (lib/clang/<major>) for `clangdPath`, checking
// the bundled layout beside `clangdPath`, the parent LLVM tree, and (for bundled/pinned origins
// only) FROST_LLVM_ROOT and FROST_SDK. Returns "" when none exists.
[[nodiscard]] std::string findClangResourceDir(io::IFileSystem& fs, std::string_view clangdPath);
[[nodiscard]] std::string findClangResourceDir(io::IFileSystem& fs, std::string_view clangdPath, ClangdOrigin origin);

// Default --query-driver glob list for trusted workspaces with a compilation database, enabling
// system include extraction for GCC, MinGW, MSYS2, Clang++, and cross-compilers without probing
// clangd's synthetic fallback "clang" driver.
[[nodiscard]] std::string_view defaultTrustedQueryDriver() noexcept;

// --- Command line --------------------------------------------------------------------------------

/*
 * Trust (FND-3, ADR 0078). Both modes pass --rename-file-limit=0, so a rename clangd computes is
 * never silently cut at 50 files. A trusted workspace also raises --limit-references=0 (no limit,
 * Find Usages lists every reference) and --limit-results=1000 (workspace symbols and completion).
 * The restricted mode (untrusted, the default) passes --enable-config=false, so the project's
 * .clangd and the user's config.yaml cannot add flags (plugins, a CompilationDatabase pointing
 * elsewhere), keeps clangd's default limits and never passes --query-driver: extraArguments that
 * start with --query-driver or --enable-config are dropped in restricted mode, so no driver of the
 * project is executed to probe its system includes.
 */
struct ClangdLaunchOptions {
    bool backgroundIndex = true;
    unsigned jobs = 0; // 0: defaultClangdJobs().
    std::string logLevel = "error";
    bool trusted = false;                    // The workspace root is trusted (see above).
    std::string resourceDir;                 // Optional --resource-dir passed on the real command line.
    std::string queryDriver;                 // Optional --query-driver (trusted workspaces only).
    std::vector<std::string> extraArguments; // Appended last (filtered in restricted mode).
};

// max(1, min(hardwareThreads / 2, 8)); see the header comment.
[[nodiscard]] unsigned defaultClangdJobs(unsigned hardwareThreads) noexcept;
[[nodiscard]] unsigned defaultClangdJobs() noexcept;

[[nodiscard]] std::vector<std::string> clangdArguments(const ClangdLaunchOptions& options,
                                                       const std::optional<CompileCommandsLocation>& compileCommands);

// --- Supervision ---------------------------------------------------------------------------------

struct RestartPolicy {
    IClock::Duration initialDelay = std::chrono::milliseconds(500);
    IClock::Duration maxDelay = std::chrono::seconds(30);
    unsigned maxConsecutiveCrashes = 5;
    IClock::Duration stableAfter = std::chrono::seconds(60);
};

// The wait before restarting after the `crash`-th consecutive crash (1-based):
// min(initialDelay * 2^(crash - 1), maxDelay). Pure.
[[nodiscard]] IClock::Duration restartDelay(const RestartPolicy& policy, unsigned crash) noexcept;

enum class ClangdState : std::uint8_t {
    Stopped,    // Not started, or stopped.
    Starting,   // Launching or in the initialize handshake.
    Running,    // Initialized; documents are synchronised.
    Restarting, // Crashed; waiting for the backoff to pass.
    Failed,     // Could not launch, or crashed too often (lastError() says why).
};

[[nodiscard]] std::string_view toString(ClangdState state) noexcept;

/*
 * One LSP $/progress notification from the server (clangd reports its background index as a
 * work-done progress "indexing"): the token as text, the kind ("begin", "report" or "end"), the
 * begin's title, the latest message and the percentage when the server sent one.
 */
struct ClangdProgress {
    enum class Kind : std::uint8_t { Begin, Report, End };
    std::string token;
    Kind kind = Kind::Report;
    std::string title;
    std::string message;
    std::optional<int> percentage;
};

struct ClangdServiceOptions {
    std::string clangdPath;                   // Absolute (findClangd).
    std::optional<ClangdOrigin> clangdOrigin; // Origin from findClangd; Setting/Path skip SDK resource-dir fallback.
    std::string workspaceRoot;                // Absolute: the solution or CMake root (working directory and rootUri).
    bool requireFrostPlatform = false; // Bundled engine must advertise its actual pinned feature-module protocol.
    ClangdLaunchOptions launch;
    std::shared_ptr<ICompileCommandsProvider> compileCommands; // May be null: clangd's fallback flags.
    // Explicit configured profiles (e.g. Unreal) refuse missing/invalid databases before launch.
    // Default preserves existing callers' fallback behavior.
    bool requireCompileCommands = false;
    RestartPolicy restart;
    IClock::Duration initializeTimeout = std::chrono::seconds(60);
    IClock::Duration shutdownTimeout = std::chrono::seconds(5);
    Json initializationOptions;          // Passed through (clangd: fallbackFlags, clangdFileStatus).
    std::size_t historyPerDocument = 32; // Snapshots kept per document for mapping older publishes.
    // Called on a worker after a server becomes ready or its connection ends.
    std::function<void()> onLifecycle;
    // Called for each $/progress notification, on a reactor or worker thread (marshal to the GUI
    // yourself); null: ignored. Must stay callable until stop() finished.
    std::function<void(const ClangdProgress&)> onProgress;
    // Called with every line clangd writes to its log (stderr, at launch.logLevel), on a worker
    // thread, before it is kept in recentStderr(); null: ignored. Must stay callable until stop()
    // finished and must be quick.
    std::function<void(std::string_view line)> onLog;
    // Optional live owner admission, checked before reading build inputs and before each process launch.
    std::function<bool()> launchAllowed;
};

// An explicit temporary document owner. Copies identify the same lease and release is idempotent.
// The immutable snapshot and LSP version describe exactly the didOpen queued by acquisition.
// The originating service must outlive calls using this value. Destruction performs no work.
struct AnalysisDocumentLease {
    std::string path;
    std::uint64_t token = 0;
    std::uint64_t generation = 0;
    std::int64_t lspVersion = 0;
    text::Snapshot snapshot;

private:
    friend class ClangdService;
    std::weak_ptr<const void> m_service;
};

class ClangdService final : public ILspRequester {
public:
    // `launcher`, the context's reactor and scheduler must outlive the service and its stop().
    ClangdService(io::IProcessLauncher& launcher, io::AsyncContext context, ClangdServiceOptions options);
    // Requests the stop and kills clangd without waiting (see the header comment).
    ~ClangdService() override;
    ClangdService(const ClangdService&) = delete ("owns a supervised process");
    ClangdService& operator=(const ClangdService&) = delete ("owns a supervised process");

    // Starts supervising (returns at once). Errors: InvalidArgument (paths not absolute), Busy
    // (already started).
    [[nodiscard]] Result<void> start();

    // The clean shutdown: stops the supervisor, sends shutdown and exit within shutdownTimeout,
    // waits for clangd to exit within the same limit, and kills it otherwise. Requests the stop
    // immediately; awaiting the returned task completes cleanup. Idempotent.
    [[nodiscard]] sched::Task<void> stop();

    [[nodiscard]] ClangdState state() const;
    [[nodiscard]] bool launchOwnerCurrent() const;
    // Restarts after crashes so far.
    [[nodiscard]] unsigned restarts() const;
    [[nodiscard]] std::optional<io::ProcessId> serverPid() const;
    // The negotiated capabilities while Running.
    [[nodiscard]] std::optional<ServerCapabilities> capabilities() const;
    // The database the current (or last) clangd was started with.
    [[nodiscard]] std::optional<CompileCommandsLocation> compileCommands() const;
    // Why the last round failed (launch, initialize or crash), if one did.
    [[nodiscard]] std::optional<Error> lastError() const;
    // The last stderr lines (at most 64), for crash reports and Collect Logs.
    [[nodiscard]] std::vector<std::string> recentStderr() const;

    [[nodiscard]] DiagnosticsStore& diagnostics() noexcept;

    // The last inactive regions clangd sent for `path` (an open document), if any.
    [[nodiscard]] std::optional<InactiveRegions> inactiveRegions(std::string_view path) const;
    // Called with each new set (an empty one when the document closes), on the publishing thread
    // (a scheduler worker), outside the service's lock; must be quick. Returns an id for
    // removeInactiveRegionsListener. Listeners are called in id order.
    using InactiveRegionsListener = std::function<void(const InactiveRegions&)>;
    std::uint64_t addInactiveRegionsListener(InactiveRegionsListener listener);
    void removeInactiveRegionsListener(std::uint64_t id);

    // Opens `path` (absolute) with its current text. An analysis-owned document is adopted with
    // exactly this snapshot and a full-text didChange at the next LSP version. Existing ordinary
    // documents still report AlreadyExists. Errors: InvalidArgument (path), AlreadyExists, and
    // the actual LSP notification error when adopting an analysis document.
    [[nodiscard]] Result<void> openDocument(std::string_view path, text::Snapshot snapshot);
    // Applies `changes`, which took the document from its last snapshot to `after`. A ChangeSet
    // that does not start at the recorded version is sent as a full-text change. Errors: NotFound.
    [[nodiscard]] Result<void> changeDocument(std::string_view path, const text::ChangeSet& changes,
                                              text::Snapshot after);
    // Errors: NotFound.
    [[nodiscard]] Result<void> saveDocument(std::string_view path);
    // Closes the document and drops its diagnostics. Errors: NotFound.
    [[nodiscard]] Result<void> closeDocument(std::string_view path);
    // Temporarily opens an absent absolute path while Running. Queues the actual didOpen before
    // returning, under the same lock as ordinary document operations and request admission.
    // Never substitutes an already-open snapshot. Errors: InvalidArgument, AlreadyExists, Busy,
    // OutOfRange (ownership token exhausted), or the actual LSP notification error.
    // Thread-safe, O(log(open documents) + snapshot bytes); no disk I/O or server acknowledgement.
    [[nodiscard]] Result<AnalysisDocumentLease> acquireAnalysisDocument(std::string_view path, text::Snapshot snapshot);
    // Cheap thread-safe ownership check, O(log(open documents)). Ordinary open adopts the snapshot;
    // change, save or close revokes temporary ownership; disconnect, restart and stop drop temporary
    // documents. Snapshot identity, LSP version, monotonic token and service launch must all match.
    [[nodiscard]] bool analysisDocumentCurrent(const AnalysisDocumentLease& lease) const;
    // Closes only this exact still-owned document. Stale/foreign/revoked/repeated release succeeds
    // without changing another owner. Cleanup after cancellation uses this same explicit method.
    // Thread-safe, O(log(open documents)); sends didClose in document-operation order, never waits.
    // A didClose enqueue error is returned after discarding local ownership.
    [[nodiscard]] Result<void> releaseAnalysisDocument(const AnalysisDocumentLease& lease);
    // The LSP version of `path`'s latest text (1 when opened, one more per change sent), or nullopt
    // when it is not open; what an editor host reports as IEditorLanguageHost::documentVersion.
    [[nodiscard]] std::optional<std::int64_t> documentVersion(std::string_view path) const;
    // The LSP version of `path` that clangd last published diagnostics for (an empty publish
    // counts, although a file without problems has no entry in diagnostics()), or nullopt when
    // clangd has published none for it or named no version, or the document is not open. Equal to
    // documentVersion once clangd has analysed the latest text (REF-12's include cleaner).
    [[nodiscard]] std::optional<std::int64_t> diagnosedVersion(std::string_view path) const;

    // A notification to the running clangd (CPP-3: workspace/didChangeConfiguration with
    // compilationDatabaseChanges). Never waits on clangd. Errors: Busy (not Running), and those of
    // LspClient::notify.
    [[nodiscard]] Result<void> notify(const std::string& method, Json params);

    // A request to the running clangd (completion, definition, ... for the next slice). Errors:
    // Busy (not Running), and those of LspClient::request.
    [[nodiscard]] sched::Task<Result<Json>> request(std::string method, Json params,
                                                    std::stop_token token = {}) override;
    // ILspRequester: the negotiated encoding while Running, UTF-16 otherwise.
    [[nodiscard]] PositionEncoding encoding() const override;
    // ILspRequester: capabilities().
    [[nodiscard]] std::optional<ServerCapabilities> serverCapabilities() const override { return capabilities(); }
    void setApplyEditHandler(ApplyEditHandler handler) override;

    // Kills the current clangd as a crash would (tests of the restart path). Errors: NotFound.
    [[nodiscard]] Result<void> killServerForTesting();

    struct Shared; // src/lang/src/clangd_service.cpp.

private:
    [[nodiscard]] Result<void> closeDocumentImpl(std::string_view path, const AnalysisDocumentLease* lease);
    [[nodiscard]] sched::Task<void> finishStop();
    std::shared_ptr<Shared> m_shared;
    sched::JoinHandle<void> m_supervisor;
};

} // namespace frost::lang
