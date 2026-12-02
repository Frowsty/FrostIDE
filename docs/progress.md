## 2026-12-02 — Fix CalVer leading-zero rejection in auto-updater manifest generator (`2026.12.2.0`, build 30)

- Root cause: `src/update/src/manifest.cpp` (`semver()`) enforces the SemVer no-leading-zero rule on every numeric version component, so `2026.12.02.0` / `2026.12.02.1` were rejected by `eligibleRelease()` and installed build 27 (`2026.11.30.0`) reported already up to date.
- Added `validate_manifest_version()` to `tools/generate_update_manifest.py` matching `manifest.cpp`'s strict SemVer regex so leading-zero versions fail fast at manifest generation time, bumped `version.json` to `2026.12.2.0` (build 30), and replaced the invalid `v2026.12.02.*` GitHub releases with `v2026.12.2.0`.

## 2026-12-02 — Project side-panel minimum width fix (`2026.12.02.1`, build 29)

- Replaced the tool window side `QStackedWidget` with `ToolWindowStack` (`minimumSizeHint() == {0, 0}`, `QSizePolicy::Ignored`) and set `ToolWindowPanel` minimum size / `minimumSizeHint()` to `ToolWindowManager::kMinimumSize` (`60 px`), added horizontal `QSizePolicy::Ignored` to `toolWindowTitle`, `SolutionExplorer`'s view combo/banner, and `FileSystemView`'s empty label, and lowered **Shrink Size (-60 px)** clamp to `kMinimumSize` (`src/ui/shell/src/tool_window_manager.cpp`, `src/ui/toolwindows/src/solution_explorer.cpp`, `src/ui/workbench/src/file_system_view.cpp`).
- Verified `43/43` Windows Debug CTest (`ShellWindow.*`, `SolutionExplorer.*`, `FileSystemView.*`, including new `ShellWindow.ProjectSidePanelCanShrinkBelowWideSiblingMinimumWidth`), `clang-tidy` `4/4` clean, `clang-format --dry-run -Werror` clean, `tools/frost_lint.py` 0 violations, Release build + 9/9 PDBs + `--selftest` + P0-6.

## 2026-12-01 / 2026-12-02 — Principal engineering audit and hardening (`2026.12.02.0`, build 28)

- **Security & trust boundaries:** Hardened untrusted Git invocations (`src/vcs/src/git_runner.cpp`, `git_repository.cpp`) with null `core.hooksPath`, disabled hooks/GPG/external-diff/textconv/SSH/credential/ext-protocol configs, `--` option separation, and trust-gated `blame`. Rejected `cmd.exe` metacharacters in `ExternalConsole` (`run_target.cpp`), rejected unsupported remote sandboxes (`remote_target.cpp`), pre-validated `SafeUpdater` ZIP central directories against ZipSlip/symlinks and snapshotted verified archives outside `stageDir` with safe rollback (`safe_updater.cpp`, `install_ownership_win.hpp`), moved POSIX local IPC sockets out of `/tmp` with `O_NOFOLLOW`/`dirfd` pinning and `sun_path` bounds checks (`local_ipc_posix.cpp`), hardened Windows/POSIX `safeWrite`/`rewriteInPlace` DACLs and symlink checks (`file_system_win.cpp`, `file_system_posix.cpp`), hardened `CurlHttpClient`/`network_policy`/`trust_store`/`remote_process`, and tightened `tools/generate_update_manifest.py` (`0600` config creation, removed repo-root `signing.config.json` fallback).
- **Core, concurrency, debugger & terminal reliability:** Fixed `ResourceGovernor::isCombinedOverRssCap()` to check live combined RSS instead of monotonic peak (`resource_governor.cpp`), added thread-safe `IProcess::abandonStdin()` to eliminate `DapClient` stdin close/write races and `RunSession` teardown hangs (`process_win.cpp`, `process_posix.cpp`, `dap_client.cpp`, `run_session.cpp`), fixed `DebugSession` adapter UAF via leased `std::shared_ptr` (`debug_session.cpp`), serialized ConPTY/POSIX PTY/TerminalSession close with reader cancellation and bounded VT buffers (`pty_win.cpp`, `pty_posix.cpp`, `session.cpp`, `vt_screen.cpp`), set `DEBUG_PROCESS_DETACH_ON_EXIT` and coalesced excess output in `src/dbgeng/adapter.cpp`, hardened thread samplers/log sink drain/fatal re-entrancy (`thread_sampler_*.cpp`, `log.cpp`, `log_backend.cpp`, `fatal_handlers.cpp`, `crash_reporter.cpp`, `stall_watchdog.cpp`, `thread_pool.cpp`), and fixed `search.cpp`/`display_map.cpp`/`chase_lev_deque.hpp` edge cases.
- **C++, clangd, CMake & MSBuild:** Fixed Windows case-insensitive path matching in `frost-clang` (`semantic_command.cpp`, `ast_refactoring_plan.cpp`, `semantic_snapshot.hpp`), expanded CMake File API compiler implicit includes/sysroot/target/GNU-extension mapping (`cmake_file_api.cpp`, `cmake_compile_database.cpp`), fixed `cl_command_lines`/`msbuild_compile_commands`/`msvc_flags` argument parsing and full-CDB callback, prevented stale/closed-file diagnostic resurrection in `clangd_service.cpp`, added write-failure close and `didChange` coalescing in `jsonrpc_connection.cpp`, scoped file-local AST refactorings and gated `--rewrite-symbol` disk writes on `--in-place` (`frost_clang_main.cpp`), restricted untrusted `--query-driver` and kept `clang-cl` out of `defaultTrustedQueryDriver()` so clangd does not inject `-isystem` into `--driver-mode=cl` commands (`clangd_locator.cpp`), and fixed constant-branch `frost-unreachable` false positives (`analyzer_dataflow.cpp`).
- **UI & workbench lifetime/responsiveness:** Fixed vetoed close still quitting (`workbench_attach.cpp`), replaced off-thread `QPointer` TOCTOU dispatches across workbench/engine/debug views, added confirmation and error surfacing for branch delete/stash drop (`branch_widget.cpp`), fixed truncated-file spin loop (`large_file_view.cpp`), hardened modal `exec()` lifetime and multi-file Replace All confirmation/popup teardown (`workbench_dependencies.cpp`, `git_integration.cpp`, `git_log_window.cpp`, `editor_tabs.cpp`, `find_feature.cpp`), hardened the Windows fallback updater PowerShell script (`workbench_update.cpp`), raised `Workbench` pool concurrency and moved blocking `frost-analyzer` runs off coroutine workers with dirty in-root 8 MiB overlay filtering (`workbench.cpp`, `workbench_analyzer.cpp`), coalesced fallback CDB updates (`workbench_clangd.cpp`) and diagnostic marker refreshes, bounded output/console/notification buffers, enforced server-side agent token expiry, and wired `onThreadStart` fatal handlers on pool workers.
- **Build hygiene, symbolization, packaging & verification gates:** Added `/DEBUG`, Release `/OPT:REF,ICF`, embedded `frost.manifest` RC, Linux `-g` + `-Wl,--build-id=sha1`, `CXX_EXTENSIONS OFF`, STL hardening, and Debug-only `FROST_CLANG_PLAN_TESTS=1` to `src/clang/CMakeLists.txt`; copied `frost-clang`/`frost-analyzer` PDBs in `src/app/CMakeLists.txt`; trimmed `tools/stage.ps1` and `tools/stage.sh` to copy only `lib/clang/<major>/include`, enforced all 9 Windows PEs and 7 Linux ELFs in symbolization/integrity/`ldd` checks, made `tools/stage_elf_symbols.py` fail non-zero on missing DWARF, added Linux Release + symbolization and `corpus` exclusion on `tsan-quick` in `tools/verify.sh`, synced format globs and batched `clang-format` in `verify.ps1`/`verify.sh`, gated `tests/journeys/CMakeLists.txt` on Debug automation endpoint with `3600` s caps, replaced the assertion-free `ObservedViolationsOnlyLog` test in `tests/diag/crash_reporter_test.cpp`, and removed the stale 2026-11-14 override in local `CLAUDE.md`.
- **Windows verification (`win-clangcl`, `sccache 0.19.0`, 0 PR regressions):**
  - Debug build (1445/1445 targets + post-fix rebuilds) and Release build (all 9 shipped FrostIDE PEs): 0 errors, 0 warnings.
  - Release checks: `tools/symbolize.py archive --check` passed (`9 modules match their PDBs`), Release `frost-clang.exe --check-semantic-command` and `--check-local-rename-planner` rejected (exit 1), Release `frost.exe --selftest` passed (14/14 checks).
  - Full Debug CTest (`-LE "^stress$|^corpus$"`): 5,162 passed, 16 skipped (`skips ok`, none for a missing pinned tool), 1 disabled (`RealPty.ClaudeStartupProbe`), and 12 pre-existing external environment/branch failures (`DependenciesReal` x3, `LuaFrameworkReal` x4, `LuaUnitTestsWindow` x1, `DotnetTestsReal` x1, `NativeProfileReal` x1, `tools.staged_luals` x1 missing local `E:\sdk\roslyn\FrostRoslynHost.dll`, `tools.corpora` x1 pinned to `codex/r19-scene-merge != main`).
  - Static & script gates: Windows `clang-tidy` 140/140 modified TUs clean (6 POSIX-only skipped), `clang-format --dry-run -Werror` 153/153 clean, `tools/frost_lint.py` 3,985 files / 0 violations, `ratchet --base main` ok (`src +3830 net, tests +2954`), `tools/licensecheck.py` 142 packages / 0 violations, `tools/featurecheck.py` 0 problems, Python `test_windows_scripts` + `test_verify_scripts` 38 passed / 11 WSL-only skipped / 0 failed.
- **Linux WSL verification (Ubuntu 24.04 ext4 mirror, 0 PR regressions):**
  - Debug build (`linux-clang-debug`, 1002/1002 targets) and Release build (`linux-clang-release`, 969/969 targets) + post-fix rebuilds: 0 errors, 0 warnings.
  - Release checks: all 7 staged FrostIDE ELFs verified with `NT_GNU_BUILD_ID` + DWARF sections and passed `tools/stage_elf_symbols.py` (`7 modules`); Release `frost-clang --check-semantic-command` rejected (exit 1).
  - Full Debug CTest (`-LE '^(stress|corpus)$'`): 4,894 passed, 51 skipped (`skips ok`), and 13 pre-existing WSL environment/branch failures (`DependenciesReal` x2, `LuaFrameworkReal` x4, `LuaUnitTestsWindow` x1, `DotnetTestsReal` x1, `NativeProfileReal` x1, `ManagedDiagnosticsReal` x1, `GdbDapReal` x1, `tools.install_desktop` x1, `tools.corpora` x1); post-`#216` incremental retest passed 25/25 `Clangd*` + 2/2 `WorkbenchClangd`.
  - Static & script gates: Linux `clang-tidy` 140/140 modified TUs clean (6 Windows-only skipped) + 2/2 post-`#216`, WSL Python `test_stage_sh` + `test_stage_elf_symbols` + `test_verify_scripts` 27 passed / 10 Windows-only skipped / 0 failed.
- **Still open before 1.0 release:** ASan/TSan/fuzz/corpus full verification legs, B27 installed-size budget compliance or formal ADR, FrostEngine `main` corpus pin (`corpora.lock.json`), remaining feature-matrix/budget/UAT-1/accessibility/distribution sign-offs, and signed Release packaging.

## 2026-11-30 — C++ language server, analyzer, and staging fixes (`2026.11.30.0`, build 27)

- Raised the Windows link stack reserve (`SizeOfStackReserve`) to 16 MB (`/STACK:16777216`) for `frost-clang` and `frost-analyzer` in `src/clang/CMakeLists.txt`. Verified `SizeOfStackReserve: 16777216` in both Debug and Release PE headers. Four previously crashing translation units from `D:\dev\FrostEngine-AI-Claude` (`AccountsServices.cpp`, `AnimationAssets.cpp`, `AssetDocuments.cpp`, `ClientInstall.cpp`) now pass `frost-clang.exe --check` with exit 0 and 0 errors.
- Passed `--resource-dir=<dir>` on the actual `frost-clang` child process command line via `findClangResourceDir()` in `src/lang/src/clangd_locator.cpp` and `src/lang/src/clangd_service.cpp` so Windows `llvm::InitLLVM` (`GetCommandLineW`) cannot discard the resource directory, and enabled `--query-driver` in trusted workspaces when a compilation database is present (suppressed in restricted mode; excludes bare `**/clang`).
- Extended `findCompileCommands()` in `src/lang/src/compile_commands.cpp` to check `build/*/compile_commands.json` and `_build/compile_commands.json`. In `src/app/src/workbench_clangd.cpp`, populated language-neutral workspace `-I` `fallbackFlags` and added per-file `compilationDatabaseChanges` (`-std=c++20`, `-x c++-header` for headers) only when fallback flags are active on C++ files or `.h` headers with C++ markers, leaving `.c` files unaffected.
- Updated `src/project/src/cmake_compile_database.cpp` to emit language-standard flags from CMake File API `languageStandard` when flag fragments omit `-std=`/`/std:`. Updated `src/project/src/cl_command_lines.cpp` to translate `/Yu<header>` into deduplicated `/FI<header>` and rewrite exact `/WX`/`-WX` to `/WX-`, and updated `src/lang/src/msbuild_compile_commands.cpp` and `src/clang/src/semantic_command.cpp` to handle `/WX`/`-Werror` and case-insensitive compiler drivers.
- Scoped automatic background native C++ header analysis in `src/app/src/workbench_analyzer.cpp` to currently open C/C++ translation units instead of whole-project sweeps on every header edit, and updated `tools/stage.ps1` and `tools/stage.sh` to bundle `clang-tidy` alongside `clangd` and `clang-scan-deps`.
- Focused Windows verification (`build/win-clangcl`, Debug and Release): `project_unit_tests` (14/14 filtered), `lang_unit_tests` (26/26 filtered), `clang_spike_tests` (5/5), `clang_analyzer_tests` (10/10), `lang_clangd_tests` (36/36), `lang_cmake_tests` (2/2), `lang_msbuild_tests` (7/7), `app_workbench_clangd_tests` (18/18), `app_workbench_cpp_editor_tests` (`WorkbenchInspection.*`, 6/6), `tests/tools/test_windows_scripts.py` (28 OK, 1 skipped), `tests/tools/test_stage_sh.py` in WSL Ubuntu-24.04 (11/11 OK), Release `frost.exe --selftest` (`PASSED`), `clang-tidy` on all 8 modified C++ sources (0 warnings), `clang-format --dry-run -Werror` on all 16 modified C++ files (0 errors), `tools/frost_lint.py` (3,985 files, 0 violations), and `tools/licensecheck.py` (142 packages, 0 violations). Linux C++ rebuild and a fresh signed Windows/Linux release package remain open until requested.

## 2026-11-21 — Windows and Linux verification

- Ubuntu syntax tests passed 59/59 with ASan and UBSan after the build gave the pinned Tree-sitter scanner constructors explicit C prototypes. The focused replay recompiled all 13 scanners without changing the vendored sources or sanitizer flags. The full sanitizer suite still needs a replay.
- The B27 runner matched a fresh NTFS extraction to the signed build 25 Windows ZIP and measured 491,559,088 allocated bytes (491.559088 MB) across 1,163 files. That exceeds the existing 400 MB installed-size limit by 91,559,088 bytes. The ZIP was 213,387,772 bytes. The retained Ubuntu split-symbol rehearsal also matched its portable tarball and measured 894,799,872 allocated bytes on ext4.
- Preserving the pinned Qt and ICU library aliases saved 103,555,072 allocated bytes in the private Ubuntu portable stage. All 1,893 payload names and resolved contents matched the previous stage. The IDE self-test, bundled clangd check and Qt dependency checks passed. The revised 791,244,800-byte stage remains above B27.
- The private loopback SSH fixture rejected an incorrect host key, ran the selected remote workload through FrostIDE, returned its exit code 23 and confirmed cleanup. The endpoint then shut down. The Windows and Ubuntu Git hook suites each passed all 19 cases, including rejection of a stale verification stamp in a real scratch repository.
- The draft FrostEditor opened and saved a scene that FrostIDE merged from a real Git conflict. Both sides' selected changes and the 64-bit asset handle survived the round trip. Separate live Workbench checks passed 20 pause/resume cycles, stepping and stopping, and opened the script diagnostic at the line reported by the CLI. These results use FrostEngine draft `bede8eb2`. Its full suites and the engine-main pin remain open.
- All eight additional language profiles received real server diagnostics on Windows and Ubuntu. The unmodified MoreLINQ project also completed an Ubuntu Workbench edit and rebuild with a deliberate compiler error shown in Problems and a clean rebuild after correction. The original MoreLINQ library breakpoint remains open.
- With the same 2,071 rehearsal files and installer marker on Windows, the ordinary directory occupied 559,253,312 bytes and the NTFS-compressed installation occupied 349,665,088 bytes after filesystem allocation settled. The final candidate still requires its own install, upgrade, rollback and uninstall checks.
- The operator stopped both full IDE checks at `2d59f345` before they finished. Counting CTest's explicit pass, failure and skip reasons, the Windows Release log contained 2,950 passes, 10 failures and five skips. Ubuntu Debug contained 4,290 passes, 48 failures and 33 skips. On resumption, the AddressSanitizer IDE linked on both platforms at `1f0548c5`. Full Windows and Ubuntu verification subsequently started on the same beta build 25 revision, `125dc1cb`.
- Structural search passed ten focused cases on each platform, including a real Workbench preview, exact saved bytes through Apply, Undo and Redo, cancellation, and refusal after a source change or trust revocation. The cross-project C# Workbench journey also passed on both systems after the Linux provider restart and Windows transaction-sharing fixes. Windows file transactions passed 35/35 in Debug and Release, and Ubuntu passed 35/35 on ext4.
- `ea310c13` corrected an open request that could report failure after the destination window had already opened the file. With a controlled 2.5-second GUI stall the original Windows Release client reproduced exit 2. The corrected client passed while preserving the Unicode filename, cursor position and previously unsaved tab.
- The split-debug Linux Release rehearsal reduced the portable tarball from 483,511,896 to 319,073,710 bytes. Its separate 182,809,550-byte symbols archive resolved the packaged crash self-test to `selftest_faults.cpp:25`. The extracted files still occupy 894,799,872 bytes on ext4. A local unsigned 234,732,024-byte type-2 AppImage passed mounted and extracted self-tests and matched all 1,891 staged payload hashes. Static runtime source, notices and distribution review remain open.
- The pinned, unmodified MoreLINQ corpus built using an isolated Microsoft .NET SDK 9.0.124 and its verified offline package feed. The upstream runner reported 2,385 passing, two skipped and zero failing tests. In a separate Ubuntu Workbench run, Roslyn offered completion in `Batch.cs`, the rename popup changed a local variable, and the saved source rebuilt under the same SDK.
- Workbench syntax and query checks passed 59/59 on each platform. Both platforms also opened, edited, saved and reopened eight fixtures spanning Python, JavaScript, JSX, TypeScript, TSX, YAML, TOML and PowerShell. On each platform, independent local Ruff 0.14.12 and Tombi 1.11.1 servers reported the expected undefined Python identifier and duplicate TOML key through the registry.
- The two Windows project-edit failures described below were repaired in `28e0f7e1`. All 13 real ProjectHost edit cases passed, including the original pre-move and pre-create plans, property-order and wildcard refusal regressions, MSBuild builds, and binary log replay.
- Both classic and XML Visual Studio solutions displayed all 500 headers and all 500 source files in a generated Windows workspace. Symbolized traces identified an Explorer color refresh and a synchronous trust dialog layout. After `d48722c8` and `7e5e8206`, both formats passed under concurrent builds, with 53 ms the longest recorded stall. Separately, restricted Ubuntu FrostIDE displayed all 218 independently enumerated headers across the three C++ projects in the pinned Notepad++ solution without evaluating or building it.
- A Linux Release rehearsal built from `e895c69f` with the standalone packaging corrections passed startup and the installed LuaLS diagnostic check. The tarball measured 483,511,896 bytes and the regular files occupied 1,359,917,056 bytes on ext4. The executable includes 449,028,872 bytes of debug sections. The Linux installed-size gate remains open.
- Ordinary extension onboarding passed in the real Workbench on Ubuntu with the selected public Landlock header and on Windows with the AppContainer startup fix. The Windows ShellWindow suite passed 24/24 and a private desktop UIA check read the corrected Search Everywhere button name. Owner-operated screen-reader and IME acceptance remain open.
- At `2d59f345`, the SLN, JSON, CMake presets and Natvis parser endurance tests each ran for at least 600 seconds on Windows ASan and Ubuntu ASan/UBSan. All eight platform/case combinations passed with unchanged seeds, zero skips and no sanitizer findings.
- The Windows Workbench showed all 500 expected projects from a generated on-disk solution before trust. This single sample took 4.04 seconds during concurrent builds. The actual MSBuild host suite passed all 14 checks, including header-only imported, wildcard and linked items across reload. Ten of 12 real project-edit cases passed, including NMake and property pages. Pre-move and pre-create planning failed in the installed MSVC property imports.
- In a fresh Windows profile the packaged IDE launched its own pinned LuaLS 3.19.1 and reported the undefined global on the expected line. Package budget B27 remains open. The rehearsal's 2,068 archived files occupy 558,987,072 bytes on NTFS, above the 400 MB installed limit. The portable ZIP is 233,748,573 bytes.
- The Windows native DbgEng tests passed all six debugger scenarios and the Natvis projection case on the code committed in `833e220b`. A separate target exited with code 7, which the adapter reported before termination while its own process exited successfully. The installed system DbgEng rejects explicit environment overrides and FrostIDE surfaces that error.
- Windows-to-Ubuntu CMake verification exercised configure, build, launch and Stop with pinned tools. Both cases passed and passed again on three repeats. The test checked the generated compilation database, propagated the target's exit status, and confirmed that Stop removed the target and its child. The WSL guardian repair is in `1ace3222`.
- On the unsigned Windows packaging rehearsal from `4c23af01`, the staged crash self-test wrote a minidump in an isolated profile. The archive's matching symbols resolved `frost::diag::selfTestCrash` to `selftest_faults.cpp:25` using both the repository symbolizer and LLDB. Release signing, final-revision verification, human acceptance and approval to distribute the managed payload remain open.
- The full Windows and Ubuntu checks on `4c23af01` each failed during compilation. All 16 fuzz targets passed on each platform. The missing Windows test initializer and ambiguous Linux JSON integer conversion are repaired in `bcf5fba7`. Continuing the Debug builds after individual errors exposed further fixture and application failures. Full suites and the corpus still need to pass on a common release revision.
- On Windows, the offscreen Visual Studio journey passed 22 checks on a generated solution, including opening both solution formats, build configurations, edits and undo, build/run, a breakpoint, STL inspection and normal exit. An independent clangd comparison verified the exact header destination. Three-module navigation also passed against archived source from the pinned FrostEngine commit `0e7b3737`. The project on the user's work laptop was excluded.
- The repaired Windows language target passed all 315 tests. Windows engine-facing unit tests passed 124 cases and the real loopback suite passed 37. The Windows dependency acceptance suite passed all four cases, including actual Conan and vcpkg C++ consumer builds and runs, and a native NuGet restore followed by MSBuild. The Conan test profile now requests the same Ninja generator as the fixture's CMake invocation. All 23 Windows Workbench Git tests passed, including scene merge and the isolated Unity YAML vendor-process fixture.
- The installed Windows Unity Mono and DirectX shader compiler probes each passed. Unity Editor batch import exited 198 after its licensing client reported no matching entitlement. The Unity controls journey did not run. The real Unreal build and breakpoint still require a licensed local Unreal installation and sample. The optional Unreal Editor plug-in remains local. Manual accessibility and owner acceptance remain open.
- Windows file publication and refactoring passed 35 low-level and 24 document tests after preserving the private staging ACL, honoring the decoder's UTF-8 payload and reusing the transaction's own lease. Local Clang rename passed 48 Windows and 47 Linux cases, including template destructors with intervening comments. The Windows and Linux RunManager, test parser and real-process suites passed 58, 43 and 13 cases on each platform.
- The Windows SDK shader compiler, .NET EventPipe and standalone Lua debugger have separate real-tool checks. With .NET SDK 10.0.403 and diagnostics tools 10.0.750501, trace, counters and GC dump produced independently readable output on Windows and Linux. The Windows process identity guard accepted alternate directory separators and refused the wrong executable. All three Unix package-manager fixture cases passed on Ubuntu.
- A private unsigned Windows packaging rehearsal at `4c23af01` passed the staged application self-test, pinned clangd, LLDB, Lua and snapshot-validator probes, and an installer round trip. The archive matched all 2,068 staged files. The updater's independent-process floor and parent-exit checks passed. This rehearsal predates the later source repairs. The final upload requires fresh archives and verification on the accepted revision.

## 2026-11-20 — R19 verification repairs

- The completed Ubuntu full run on `1b61128f` returned a failing result. Debug, ASan/UBSan and TSan stopped on the path helper. Corpus tests and clang-tidy could not run on that Debug build. Fuzz ran all 16 cases and failed the JSON parser round-trip case. The separate checks passed lint, licensing, feature matrix and source-to-test ratio. The format check found three files. After the verifier printed its summary, the local wrapper also reported an unset variable while exiting.
- The JSON parser serialized floating negative zero as integer zero on a second round trip. The repaired serializer passed all ten RPC tests and 1,394,097 sanitizer fuzz iterations in 61 seconds. The corrected formatting passed the same Ubuntu check across 2,234 files. These are focused results on the follow-up branch. The complete Windows run at `6fbb776e` started before these two repairs.
- The Windows Debug build at `6fbb776e` stopped on two I/O test compilation errors. The follow-up includes the owning SHA-256 declaration and uses the project's UTF-8 path conversion. Its alternate-stream fixture creates an actual NTFS stream before checking that replacement refuses it. All 38 selected tests passed under native Windows permissions, including the private ACL and high-offset reader cases.
- [FrostEngine draft PR #1](https://github.com/Frowsty/FrostEngine-AI-Claude/pull/1) contains the reviewed repairs for asset moves, discovery sessions, Lua breakpoints and shader handling. Windows native checks passed 16 asset-move cases, nine scene-merge cases, 27 debugger cases, eight CPU shader and material cases, nine document-validation cases and two discovery cases. The probe executables used current affected engine sources with pinned libraries. Full Windows/Linux engine suites and the main-branch corpus pin remain open.
- The Windows focused build at `1b61128f` passed all five validator CLI tests. Six of eight real standalone Lua and framework tests passed. Two additional test binaries failed to compile, so their cases did not run in that build.
- The follow-up debugger fixture repairs passed an independent Windows run of 73 tests across 12 suites, including the standalone launch adapter, DAP client and frame parser. The four Workbench snapshot validation tests and the engine table-schema Problems test passed in a separately linked Windows executable with the actual worker and local peer. The full platform runs still need to pass on a single revision containing the repairs.
- With Lua 5.4.9 and LuaUnit 3.5, the corrected discovery helper listed cases without running their bodies. Selected real execution produced matching JUnit output. The Lua Debug 2.3.0 coroutine gate is still open. At distinct main and coroutine stops the adapter returned the same thread ID. An independently suspended coroutine had no selectable stack. See ADR 0094.
- The Ubuntu shell staging suite passed all seven tests after its fixture began supplying every required helper. The release evidence reader passed all four delivery tests on each platform with Python UTF-8 mode disabled, including a UTF-8 reviewer and evidence contents.
- The full Ubuntu Debug build at `1b61128f` stopped on a Windows-only path helper reported unused by Clang. The pinned FrostEngine and MoreLINQ checkouts passed revision verification. The separate requirement for the engine revision to be on its main branch is open.
- The expanded Windows Workbench run passed nine cases. It exposed a test reading a panel before the shell created it and a race between worker disconnection and GUI diagnostic cleanup. The repaired dirty-document test passed three independent repeats. A separate Windows run passed all 15 engine Lua coordinator cases after its filesystem fixture delegated physical path resolution to the real filesystem.
- The Ubuntu path comparison fix and five affected debugger and test-runner translation units compiled to native objects with the pinned Debug flags. Another 111 translation units in the same modules passed syntax checks. Ten native .NET test-result and coverage cases passed, including parsing the real TRX format.
- The R16 per-user installer passed seven Windows registry and Shell tests. The scoped `CMakeLists.txt` verb matched the intended basename, and installation preserved existing defaults. On Ubuntu, four desktop registration tests passed. Independent XDG checks resolved five file types, listed FrostIDE as a handler, and launched a capture wrapper with the exact filename. Release-package installation and an Explorer-to-IDE launch still require acceptance on the final candidate.

## 2026-11-20 — Full verification started after R19

- Candidate `2026.11.20.0-beta` is build 25. GitHub's published stable manifest is build 24. Hold signing and release handoff until both full platform suites and every manual milestone gate pass. The user confirmed there is no licensed Unreal installation and sample available for R19's UBT build and debugger stop. That gate is blocked. Current-candidate user UAT and accessibility sign-off are also outstanding. FrostIDE and the pinned FrostEngine corpus are the authorized project substitutes.
- The first Ubuntu 24.04 `--full --corpus` run on `2a5ac93e` exited 1. Debug, ASan/UBSan, TSan and fuzz builds all stopped on the same signed-to-unsigned conversion of a `readlink` result in the Linux process sandbox. Their native test stages did not run. The corrected translation unit passed an independent check with pinned Clang 23.1.4.
- The same run reported 340 files requiring clang-format and 143 frost-lint violations. Feature-matrix validation and the licence check passed. The initial corpus check found missing clones. Subsequent independent corpus verification confirmed the exact FrostEngine and MoreLINQ pins on both platforms and Notepad++ on Windows.
- The pinned FrostEngine revision is 22 commits ahead of engine main. Two independent source reviews found three asset-move issues, a discovery-record cleanup race, lost breakpoint identity across Lua VM startup, and inconsistent uppercase shader suffix handling. The six findings and outstanding engine acceptance work are recorded in [FrostEngine draft PR #1](https://github.com/Frowsty/FrostEngine-AI-Claude/pull/1). The main-branch pin requirement remains open.
- The full Windows verifier was started with the corpus tier, two build jobs and one test job. A corrected Linux full run is queued after Windows. These runs require separate final results. Manual milestone UAT and opt-in installed-tool checks also require their own evidence.

## 2026-11-20 — Focused Windows verification after R19

- Built the Windows Debug IDE with the pinned clang-cl preset. Its startup self-test passed all 14 checks, including showing and closing the main window offscreen. The first run exposed an access violation while constructing the .NET Project panel. The workbench now waits for the shell before attaching the panel.
- The Visual Studio project-host regression matched real MSBuild items for two C++ projects across Debug and Release on Win32 and x64. It checked both solution formats, imported and linked headers, exclusions, and configuration changes. A separate Solution Explorer test activated a header and checked the exact file path.
- In a normal IDE process with an isolated profile, opened scratch copies of `Headers.sln` and `Headers.slnx` at Debug|x64. Solution Explorer listed `imported.hpp`, `from_targets.hpp`, the nested wildcard header `glob.hpp`, `linked.hpp`, and the header-only project's `only.hpp` for both. It omitted the orphan and excluded headers. The IDE quit with exit code 0.
- The installed Windows SDK DXC produced a source diagnostic for an invalid saved shader after removing an unsupported flag. The native C++ analyzer emitted the expected SARIF rule and source region with the SDK selections in FrostIDE's compilation database. External clang-cl databases that rely on implicit SDK discovery remain outside this result.
- Built the managed host against pinned Roslyn and exercised portable PDB source lookup, ILSpy decompilation and IL output. The Unity TestRunner probe passed with API doubles. Running the Unity Editor and distributing the managed payload remain separate acceptance steps.
- The built-in settings registry check passed with the documented analyzer rule keys. Nine agent hierarchy and inspection metadata tests passed. Windows checks were selected by feature. Linux, live engine integration, release packaging and the updater were outside this run.

## 2026-11-20 — R19 cumulative source handoff

- LTR-15 and LTR-16 add Unreal project discovery, trusted local build and native debug, reflection completion and explicit Blueprint observations through the partner protocol. The local-only Unreal plug-in is omitted. Unreal Live Coding and Automation remain open.
- LTR-18 adds pinned grammar source recipes and extension registry routes. LTR-19 adds evaluated .NET framework and launch profiles, plus opt-in diagnostics for an admitted running process. Broader Razor, XAML and MAUI tooling, F# and VB semantics, designers and browser debugging remain open.
- REF-15 adds syntax-based structural search and previewed transactional replacement. LUA-16 adds explicit LuaJIT and Luau run profiles and distinct analysis routes. Non-Lua54 debugging remains outside the existing debugger ABI.
- CMK-16 and RUN-15 add named WSL CMake profiles and governed WSL/Linux SSH run targets. DBG-16 records the native restart and provider-specific reload boundaries. Native hot reload remains open. R18's separate IL2CPP profile launches a supplied local player under LLDB for generated C++ debugging with native symbols. Verified Mono attach uses its own held-process and source evidence. IL2CPP managed sequence points and values remain open.
- FEC-16 adds guarded engine scene and prefab merge from actual Git stages. The FrostEngine corpus is pinned at `0e7b37374a7d4d1c574a681f4b76a3a1213f93ee`. Independent UnityYAMLMerge and DXC routes, Unity test metadata, and MoreLINQ 4.4.0 at `6d97c3b1d482f98300f4446df14742b0e3fafbec` are included in the assembled source.
- UX-18 adds scoped C2 tools and user-operated native C3 chat. UX-20 adds public extension contributions, a sample and opt-in native sandbox profiles. Provider protocol acceptance and platform sandbox acceptance remain deferred.
- This is a source handoff with authored regression fixtures. Build, test, runtime, corpus and release acceptance remain deferred.

## 2026-11-20 — C2 actual hierarchy edges

- Existing LSP services now supply immediate incoming/outgoing calls and super/subtype edges,
  retaining opaque provider handles only for follow-up requests. Flat records use ordinary MCP
  pagination; root/edge counts, retained bytes and workspace authorization are bounded.
- Authored offline fixtures cover both directions, actual ranges, escaping resources, provider
  failures, response bounds, pagination and consent revocation. Source review pending; no builds,
  tests, features, provider processes or data transmissions performed.
## 2026-11-20 — C2 inspection metadata adapter

- inspection_info now returns exact source-owned metadata from the same analyzer rule registry used
  by frost-analyzer and the settings UI, plus the actual configured severity. It does not claim an
  analyzer run, installed binary or synthesized external-tool catalog. Unknown ids remain unavailable.
- Exact-id/provenance/unknown-id regressions authored; source review and execution remain pending.
  Hierarchy edge adapter follows separately. No builds, tests, provider or analyzer runs performed.
## 2026-11-20 — R19 native source review repairs

- Corrected proxy cwd fromStdPath Result propagation and constructed the actual named native
  checkpoint selector. Authored regression coverage for omitted --root using the real local proxy
  fixture and for checkpoint UI construction without connecting or starting a provider.
- Astra_native findings applied; independent recheck and all runtime/test execution remain pending.
  No provider/subprocess feature execution, prompt, data transfer, builds, tests, installs or WSL runs.
## 2026-11-20 — R19 UX-18 source (codex/r19-agent-native)

- 49caa7ce: Qt-free native auth/protocol/control/hook/limit core and private stdio/local-IPC proxy.
- dca99e9a: actual per-window C2 scoped tools/tasks/paging/hooks, build/debug/current-CTest data,
  reversible concrete edit previews with existing C++ rename admission, proxy discovery/staging,
  explicit native Connect/Send/provider-cost consent and native auth enforcement. Added question/plan
  controls, own session identities, read-only transcript viewer, bounded I/O/UI queues and scoped
  dry-run CLI rewind/fork controls. Native built-in filesystem/shell tools remain disabled; model
  reads/proposals use scoped MCP. MCP edits use the IDE's shared Undo, not invented CLI checkpoints.
- Offline fixtures authored for auth/arguments, framing/init/control deadlines, pagination/Stop loops,
  private records and real local proxy token exchange. No builds/tests/features/provider processes,
  prompts, data transfer, installs/downloads or WSL runs. Initial Astra stdin-pipe and Json string
  pointer findings fixed; full independent adapter/UI source recheck pending on dca99e9a.
- Remaining adapter scope is explicit in ADR0113: hierarchy prepared roots need expanded edge
  queries, inspection metadata may be unavailable, and C2 run_tests currently binds CTest. Real CLI
  schemas/handshake, hooks/settings merge, platform ACL/cancellation/budgets and provider behavior
  require the resumed local acceptance phase. No complete C2/C3 parity or release claim.
## 2026-11-20 — LTR19 focused integration source review

- Astra_unreal source-cleared dc28ac55 profile parser/admission, actual running-profile browser URL,
  evaluated framework lists and owned-run diagnostic UI/cancellation. Corrected its cosmetic label
  encoding finding. Core 770a23b5 and final UI source review are complete; no runtime claim.

## 2026-11-20 — R19 LTR19 framework/profile/diagnostic entry points (source review complete)

- Added normal managed.diagnostics action and .NET Project button for exact running generated
  SDK configurations. Capture retains coreCLR PID/image evidence, selected context/trust lease,
  assembly identity, full-GC consent and cancellation. Actual report/CSV snapshot is displayed.
- Actual SDK framework properties and evaluated Razor/XAML/Content items appear in the existing
  project tree. Captured launchSettings Project profiles generate Run configurations; byte/presence
  changes refuse old launch admission. Unsupported command/options stay visible. Exe/WinExe entry
  points share existing actual target validation. Explicit running-profile HTTP(S) browser action
  makes no readiness/browser-debug claim.
- Authored later real SDK Workbench profile/escaping receipt fixture plus parser cases. No execution.
  Independent source review cleared this increment and preceding 770a23b5.
- LTR19 remains incomplete: bundled Razor/XAML/F#/VB semantics, designers, browser debugging,
  MAUI deployment and specialized framework inspections are still open. Existing registry can host
  explicitly installed licensed providers; listing files does not implement those capabilities.

## 2026-11-20 — R19 LTR19 managed diagnostic core (implementation in progress)

- Isolated `codex/r19-managed-frameworks` from reviewed R17 integration; main untouched.
- Actual installed trace/counters/gcdump adapter source now includes exact-version/capability gates,
  retained target/context admission and live collector cancellation, private artifact receipts,
  real reports/CSV and explicit full-GC consent (ADR0122). No package/tool download.
- Authored pure admission/argv and opt-in real EventPipe oracle fixtures; not executed. Independent
  source review pending. UI, launchSettings/framework facts and registry presentation remain next;
  this core slice is not an LTR19 completion claim.
- No builds, tests, runtime/profile/SDK probes or verification executed under implementation-first.

## 2026-11-20 R18 Unity source milestone handoff

- The Run menu exposes verified Mono 2.58 attach for a selected Editor or local Mono player on Windows and Linux. Explicit Editor rebind after domain reload reverifies the same process and recaptures PE/PDB/source evidence before restoring eligible breakpoints. The separate IL2CPP action launches a supplied local player with LLDB, native symbols and a generated C++ source directory. Managed IL2CPP C# sequence points, values and script debugging remain deferred.
- The Unit Tests pane uses the selected Editor's authenticated TestRunnerApi integration for EditMode and PlayMode discovery, execution, results and cancellation. Compilation invalidates pending discovery. The IDE validates the original owner, catalog, mode, job and framework execution identity when accepting or recovering a Run receipt.
- Unity project mappings retain observed compiler inputs and authenticated Console/Problems routes. Roslyn-backed Unity script semantics, original YAML asset reference navigation and meta-paired move proposals share the existing editor routes. HLSL/ShaderLab retain source highlighting and literal-include navigation, and explicit installed DXC diagnostics cover saved standalone HLSL. Trusted UnityYAMLMerge previews actual Git stages before explicit review and guarded apply.
- Source integration and authored fixtures are in place. Builds, tests, runtime Unity/Mono and native player debugging, Test Framework and asset workflows, DXC and UnityYAMLMerge acceptance remain deferred.

## 2026-11-20: R18 source integration joins reviewed managed and Unity semantics

- Merged reviewed R17 `0e1052f1` into the existing R18 shader/link integration, then adopted reviewed Unity source commits `dab342c5`, `51b649ae` and `b1dc8572`. The real owned RoslynHost contribution interface now composes normal completion, diagnostics, intentions and CodeLenses with authoritative Unity semantics.
- Reconciled additive Go to Declaration inputs: Unity original YAML/source-index snapshots remain intact, while managed metadata navigation retains its captured workspace-root admission. The corresponding usages helper retains its independent original signature.
- Source-only joins retain the governed language registry and specialized built-in routes, navigation-owned Save All, existing specialized workbench/CMake targets, Unity package staging/installation and owned managed payload staging. No R14 dynamic-schema integration was added. All authored tests and runtime/Unity acceptance remain deferred; no build, configuration, test, feature, WSL, download or push was executed.
# FrostIDE progress log

Session hand-off log (CLAUDE.md, PLAN.md section 6.7). Newest entry first. Each entry lists what was done,
what is next, blockers and open questions for the user.

## 2026-11-20: R19 Linux production helper deployment join

- Added sandbox helper deployment to the real non-Windows frost target before its CMake early return. Existing Windows/no-op call remains; native/sample fixtures retain their deployment. Extended authored source regression to check the Linux target declaration/deployment ordering, sibling output destination, install/bin path and normal stage source/copy/check. This addresses Astra's production-path finding; no configure/build/Linux execution occurred.

## 2026-11-20: R19 integration import

- Imported the eleven cleared R19 grammar/extension/sample/native-sandbox commits onto924e8937 without replaying old R17 registry commits. Conflict joins preserve all existing Frost asset syntax aliases, MSBuild source list, Unreal/project/coverage fixtures, MCP executable dependency and staging/LLVM payload checks, Lua dialect tool suites, and accumulated progress entries. MCP is now explicitly copied beside its existing stage prerequisite/check; stage.sh executable mode retained.
- Existing managed/GLSL/requester routing, Unreal, remote v6 and core auth sources were not replaced. Normal debug paths retain the generic external preparation lease addition. Added the separately authorized Git semantic-conflict owner declaration and parentless dialog rejection, leaving other dialogs unchanged. Removed extra EOF blank lines introduced by native imports. Independent conflict/lifetime source review requested. No push, builds, tests, feature/OS execution or WSL.

## 2026-11-20: R19 pending DAP preparation ownership

- Added one generation-owned external preparation lease to the normal debug controller. Pending extension preparation enables normal Stop, blocks other starts and cancels on Stop/shutdown; only its exact current lease may adopt. Repeated extension Debug explicitly cancels the previous owned request before replacement; contribution/workspace revocation also cancels it. Cancellation revokes actual launch authority and late prepared children cannot adopt.
- Authored single-owner, Stop/late completion, replacement generation and shutdown regression. Source review requested; no execution.

## 2026-11-20: R19 paired native source freeze

- Integrated IO owner native enforcement59df7ce3 and final source/fixtures/deployment315e520a as localbeca3d14/fb479a4a. Added the app sample fixture's enforcing-helper deployment call; frost and native IO fixture deployment remain owner-provided. Corrected staging-parent ownershipf57ad0db is independently source-cleared. Native path traversal now advances its separator and bounds pinned handles.
- Entire extension/sample/native source remains unexecuted. Independent paired source review and platform enforcement acceptance remain pending; no builds/tests/features, ACL/container creation or OS probes occurred. Source frozen for integration and review.

## 2026-11-20: R19 staging parent ownership correction

- Corrected both app sandboxParent helpers to own the parent path as std::string before fallback or suffix composition. This fixes the reviewed string_view compile error and temporary fallback lifetime. Native path traversal/helper deployment fixes remain coordinated with the IO owner; source review continues. No builds/tests/execution.

## 2026-11-20: R19 real sample and opt-in native sandbox join

- Added a genuine bounded stdio text-statistics provider, offline pin-manifest preparer and normal public-API sandbox onboarding acceptance source. The sample advertises only its implemented buffer-count command; no semantics are simulated. Optional future CMake sample target; no code was built/run.
- Joined explicit read-only-stdio exact pinned runtime file grants to native sandbox profile/staging API3046af52 (local cherry-pick4b7596c9). Windows private staging uses only captured verified bytes, never original ACL changes; native enforcement commit is pending from its owner. Linux and Windows launch failures cannot downgrade to ordinary execution. Added grant/selector/capability refusals; actual command observations reset on catalog epoch changes. Pair source review and OS enforcement acceptance remain pending/unexecuted.

## 2026-11-20: R19 UX-20 public extension contribution API

- Added bounded versioned capability-declared data contributions for existing governed language servers, actual advertised provider commands and explicit pinned local stdio DAP launch. Added import/review, command and debug palette actions plus public Workbench entry points. No installer or in-process extension code.
- Captured/rechecked trust revision, physical workspace and exact saved source for DAP; removing/changing contributions cancels observations and retires owned services/sessions. Added pure contract, retained-authority revocation and product refusal/persistence fixtures. ADR0121 records API shape and explicit limits. Independent source review requested; no build/test/feature execution.

## 2026-11-20: R19 LTR-18 real grammar source recipes

- Audited actual official generated grammar sources for Python, JavaScript/JSX, TypeScript/TSX, YAML, TOML and PowerShell. Added exact commit/archive/member hashes, original MIT evidence, future-configure source-only CMake recipes, actual language/query routing and offline license/SBOM governance. Existing all-language checks gain real profiles and representative samples; dedicated parse/query and license-negative regressions are authored.
- ADR0119 records provenance, the parent-authorized source audit and no-generator/no-upstream-build policy. Astra source review cleared 575333a1. No configure/build, tests, feature/parser execution, installation, source generation, WSL or pushes occurred. Next: source review corrections, then governed public extension and real DAP onboarding contributions.

## 2026-11-20: R19 explicit remote toolchains source freeze

- Added application-owned approved WSL/SSH endpoint records, exact path mappings, distinct Remote Run configurations and a structured guardian protocol with identity-bound descendant cleanup. Windows WSL CMake profiles use explicit pinned tool paths, shared build admission and resource leases; normal UI exposes configure/build/clean/list actions and mapped diagnostics.
- Authored deferred actual guardian/transport fixtures and a real WSL configure/build/run/generated-CDB oracle. Output relay bounds, unique profile selection and bounded registry-save validation address independent application-review findings. ADR 0115 records the narrow scope and cleanup acknowledgement contract.
- Focused endpoint/mapping/guardian source review cleared through 052cd2b9; final application review cleared through 86ff4d17. No build, test, feature, WSL or SSH execution occurred. Normal UI and process-lifecycle acceptance remain deferred; missing explicit fixture endpoints are skips, not acceptance. Branch and fixtures are frozen after independent source review.
## 2026-11-20: Published R17 main joined into R18 integration

Locally merged main 7db564d3 into R18 integration 63f4cbc0. Retained compiler-backed engine GLSL plus independent HLSL/ShaderLab source routes and registered providers, dynamic engine JSON schema declarations, both Unity and Engine Shader Problems/automation scopes, managed semantic/library modules and the retained context-stamped managed requester. Both histories, all fixture targets, held-reader staging and LLVM coverage tooling remain. Only source conflict review and git diff --check performed; no builds, tests, feature execution, WSL or push. Independent Astra composed-join review pending.

## 2026-11-20: R18 LTR-14 shader source profiles

- Authored dependency-free HLSL/ShaderLab lexical profiles and cancellable snapshot worker highlighting, including Unity embedded HLSL/Cg boundaries and editing comment selection. Added read-only literal include source definition/hover/links with original ranges, conditional/provenance labels, physical containment and explicit compiler/Unity mapping values; no PackageCache guesses or compiler/variant claims.
- Actual registered semantic providers outrank the builtin source fallback. Named source/span/include/root/candidate limits and scheduler-free fallback are recorded in ADR0118. Lexer, physical source navigation/provenance, ambiguous/missing/macro limits, provider precedence and worker editor regressions are authored.
- Independent Astra source review is requested. No builds, tests, shader/Unity feature execution, downloads/install, WSL or pushes occurred. Next: source-review corrections, additive R14 GLSL joins, then independent R19 other-language/extension branches.

## 2026-11-20 R18 IL2CPP generated C++ launch

- In a trusted project, choose Run → Debug IL2CPP Generated C++ and supply the local player executable, IL2CPP native module, matching native symbol file, and generated C++ directory from the same build. Keep these files under the project root. Leave the build-time source prefix empty if the debug info already points to that directory. Otherwise enter the absolute original prefix.
- FrostIDE passes the selected module, symbol file, and optional source map to the existing LLDB adapter. The adapter determines native symbol availability, breakpoint binding, stacks, stepping, and values. The profile sends line breakpoints only for generated C++ files under the selected directory. Managed C# mapping, managed values, and Unity Editor attach are outside this profile.
- Authored synthetic native-launch, generated-source, C# refusal, and trust-revocation coverage. Builds, fixture execution, and real player and symbol acceptance are deferred.

## 2026-11-20 R18 explicit Unity domain reload rebind

- Added a Rebind Unity Mono After Reload action retaining only ephemeral profile/consent and original held process identity. It requires a different current domain of the same editor instance/root/PID, the original unchanged trust revision, a valid authenticated event reply and non-compiling state. The selected process is independently held again and its actual start/image identity must match before user confirmation.
- Every explicit rebind recaptures and verifies PE/PDB/source bytes, resolves fresh domain/module/method IDs and restores only eligible current breakpoints. Old frame/value IDs are discarded; no automatic runtime-state survival or guaranteed resume after interrupted cleanup is claimed. Normal Editor attach also waits for authenticated non-compiling state; manual player selection retains its independent explicit process confirmation.
- Authored reload policy refusal coverage for discovery-only/stale/compiling/wrong-instance/root/revoked consent and recycled PID/image. Authentication proof is published only after the current HMAC-bound event reply validates, and clears with the domain. Source review pending; no builds, tests or feature/Unity execution. Dependencies: source-cleared Unity test-channel commits 81595eea/d7da9a95 picked locally as 2ca0af51/1c6b783e to avoid transport conflicts.

## 2026-11-20 R18 Mono live-domain assembly resolution

- Mono attach now obtains actual types for an admitted source through VM.GET_TYPES_FOR_SOURCE_FILE, validates the complete 2.58 Type.GET_INFO layout and collects its domain-bound assembly IDs alongside root-domain candidates. Selection still requires a unique exact loaded path and byte-identical original PE/PDB; source-name matches alone cannot admit a module. This permits verified user code loaded outside the root domain without guessing bridge AppDomain IDs.
- Source type metadata work is bounded to 512 records. Authored complete/truncated type-info, wire command and socket-peer non-root-assembly coverage. Protocol facts checked against public Mono wire docs and MIT debugger-agent source-query/type-info paths; no implementation/dependency copied. Source review pending; no execution. Domain lifecycle rebind remains separate and does not inherit old frame/method/value identities.

## 2026-11-20 R18 Mono exception stop controls

- Added actual Mono 2.58 exception request/clear commands, limited to the verified assembly, with the documented caught/uncaught/subclasses and 2.54 filter-extension bytes. DAP exposes any/unhandled module exception filters and actual stopped exception object identity; unsupported conditional/type filters refuse before replacing an installed filter.
- Session gates own exception request IDs separately, admit only exact owned object-bearing stop events, defer an early event until resume acknowledgement, and require clearing the request before disposal. Source publication still requires a verified module location; interrupted step requests are cleared on any owned stop. No exception message/type is invented from the object ID.
- Authored wire, gate, decoder, early/foreign-event and socket-peer stop/info/cleanup coverage. Public protocol/encoding evidence: Mono soft debugger wire format and MIT debugger-agent.c exception modifier/event paths. Independent source review pending; no tests, builds or Unity/feature execution.

## 2026-11-20 R18 Linux Mono source/attach join

- Linux Unity Mono attach now joins the pidfd/socket-owner verifier with the original isolated no-link held source reader. The reader walks absolute ancestry through openat/O_NOFOLLOW descriptors, requires a unique regular-file link and actual kernel read lease, brackets bounded capture/output with canonical-path/metadata/lease checks and rejects lease-break requests. Unsupported filesystems or ownership refuse the capture; the parent retains its timeout/cancellation kill policy.
- Both platform builds now depend on the original helper. Linux staging preflights, copies and compares it. The product dialog can explicitly select the original FrostIDE PDB verifier DLL and installed .NET host; absent tools remain an explicit refusal. No binary download, proprietary adapter or new dependency was introduced.
- Authored actual-helper exact-byte/size/cancellation coverage and Linux symlink/hardlink refusal coverage; existing product trust test includes Linux selection. Source review pending; no builds, tests, Linux/Unity or feature execution occurred. Kernel contracts checked against pidfd_open(2), F_SETLEASE(2const), proc_pid_net(5) and proc_net_tcp documentation.

## 2026-11-20 R18 Linux Mono endpoint ownership foundation

- Added Linux Mono process selection with an actual pidfd, held proc directory, start-time/executable identity, same UID and network-namespace checks. Per-I/O admission requires the exact reverse established IPv4 loopback tuple's kernel socket inode in the selected process's actual descriptor table, bracketed by lifetime/identity/trust checks. Missing pidfd/procfs/ownership evidence refuses the connection.
- Authored strict tuple parser fixtures and Linux actual local socket/held-process/revocation coverage. The product UI still refuses Linux pending the separate held source-reader and packaging join. This commit is endpoint evidence only; no Linux/Unity execution occurred. Source review pending. Protocol basis: Linux pidfd_open(2), proc_pid_net(5), kernel proc_net_tcp documentation.

## 2026-11-20 R18 Mono primitive value rendering

- Actual Mono wire values now render Boolean, Char code unit, signed/unsigned 8/16/32/64-bit integers, Single, Double and null in Locals and exact-local Watch/hover. Decoding preserves unsigned extrema, signed extensions and floating raw bits with locale-independent formatting, and distinguishes unsupported references/structures from malformed supported packets.
- Protocol layout was checked against the public MIT Mono debugger-agent primitive encoder; no implementation was copied and no dependency added. Authored boundary/bit-pattern/malformed fixtures; independent source review pending. No build/test/Unity/feature execution.

## 2026-11-20 R18 Mono watch/hover local reads

- The original Mono adapter now serves DAP evaluate for exact in-scope local identifiers in the current verified stopped frame, using actual Method.GET_LOCALS_INFO and StackFrame.GET_VALUES replies. Int32 formatting is the established supported value profile; expressions, calls, unknown/ambiguous locals, unsupported values and stale frames are refused rather than fabricated. Hover capability is advertised for that bounded read path.
- Authored socket-peer coverage supplies real protocol frames/metadata/value packets, checks the resulting value, rejects expression execution and invalidates the watch on resume. No tests or features were run; independent source review pending. Protocol basis: https://www.mono-project.com/docs/advanced/runtime/docs/soft-debugger-wire-format/ (stackframe GET_VALUES).

## 2026-11-20 R18 Unity Mono attach source slice

- Added an explicit command-palette Editor/player attach flow using independently held Windows PID/image/creation identity, user-confirmed known loopback port, actual loaded-module/PDB byte comparison and verified source snapshots. Selected Editor attaches bind the authenticated bridge epoch; trust revisions and source edits revoke admission. Shared run/debug ownership is rechecked after modal selection and source capture.
- Uses the existing original Mono 2.58 adapter and held-read/PDB-verifier path. Staging requires and copies the original held-read helper before publishing a Windows bundle. No new dependency or Unity licence acquisition is introduced. Unsupported IL2CPP/Linux profile, conditional/hit/log breakpoints and absent tools are refused; no compatibility with CoreCLR, rich values, multi-module debugging or domain survival is claimed.
- Authored OS identity, unsupported breakpoint and product action refusal coverage. Source review pending; builds, tests, Unity and feature/platform execution deferred. This narrow slice does not satisfy the full LTR11 exit criteria.

## 2026-11-20: R18 Unity authenticated event/Console/compiler checkpoint

- Extended the existing project/domain-bound HMAC channel with capability-gated, monotonic event continuations. The Unity package journals public log, compiler and project callbacks, reports exact lost prefixes after bounded retention, caps strings/batch bytes and marks truncation. Authenticated Refresh Assets and Request Compilation execute on the Editor update thread and distinguish acceptance from later observed compiler state. Astra source-reviewed producer 220030e without a blocker; no Unity Editor or runtime test ran.
- The C++ consumer strictly validates complete event pages before publication, rejects malformed/missing observed play state, polls the selected current domain, resets old-domain Console/Problems state and recovers event polling across same-domain transport interruptions. Unity Console has severity/text filtering, collapse counts, actual stack-frame/source navigation and clear-on-play. Compiler callback rows retain a separate Unity Problems source and UTF-16 navigation through live editor snapshots; other diagnostic sources survive Unity clearing. Console and compiler row retention/loss remain visible.
- The common SaveManager completion observer now reports only actual committed document replacements (including Save As, Save All and autosave), after state/recovery bookkeeping. Clean/no-op, refused, failed and cancelled saves emit no completion; post-commit warning outcomes still emit once. Per-owner subscriptions preserve independent listeners and safe unsubscription during callbacks.
- Explicit, initially disabled Unity save actions bind consent to the trusted physical project and selected editor instance. Saved targets must remain under that project's Assets/Packages. A 200 ms owner-thread timer coalesces Save All, waits for current requests, and binds follow-ups to the exact current domain. Consent, queued work, worker request admission and response publication capture the exact TrustStore revision, so revoke-and-regrant within one GUI turn cannot revive old save authorization. Switch/reload/revocation discards queued work; rejected/interrupted/invalid refresh acknowledgements suppress subsequent compile work without changing the already committed save outcome. Authored tests cover this common path and error behavior; no execution occurred.
- Actual project/compiler events check the owned generated-context revision; the package debounces regeneration on real project changes and after domain registration, preserving the existing immutable generation/hash/no-link publication. Public per-assembly Unity6000 analyzer/source-generator DLLs, additional files, rulesets and global compiler configs are now preserved in generated projects. Missing/ambiguous compiler arguments retain explicit reporting rather than being guessed; unrelated host config discovery is disabled. Astra source-reviewed that follow-up against installed Unity API metadata.
- Authored protocol/callback/gap/continuation/future-cursor fixtures, strict C++ payload rejection tests, separate Problems source/UTF-16 routing and authenticated callback-to-Console/Problems/trust-revocation integration coverage. Consumer source review remains pending. Builds, tests, feature runs, Unity, WSL and platform acceptance remain deferred. No complete R18 milestone, debugger/test-runner/asset-semantics or analyzer-coverage acceptance is claimed; root coordinates those independent tracks.
## 2026-11-20: R17 managed semantic proposals and REF1 adoption

Native checkpoint 514d3bf4 adds installed Roslyn Extract Method/Move Type providers, bounded semantic signature reorder and source-reference-safe private deletion, with actual host fixture sources. The followup connects owned source/project receipts to a complete managed REF1 preview, journaled create/rename/edit adoption and global Undo/Redo; legacy rename/simplify responses stay unchanged. Explicitly refused profiles include linked-source mutation, overload sets, instance-layout deletion, case-only moves and conditional/custom/inherited project membership. Original normal Alt+Enter and post-refactor build assertions are authored; none were run. Independent Astra source review cleared initial providers and the final serializer/move/REF1 adapter plus authored fixtures. A retained requester registered on GUI stamps the original service/model/trust context; stale popup actions refuse, and workers never read Workbench state. No builds, tests, feature execution, packages or WSL.


## 2026-11-20: R17 owned RoslynHost foundation source checkpoint

- Added the owned FrostRoslynHost stdio provider using the existing audited Roslyn 5.9.0/MSBuildWorkspace assets and pinned .NET 10.0.403. The supervised C# service, SDK bootstrap, Windows staging and real managed fixture defaults now select this host instead of csharp-ls. ADR 0109 records its existing dependency provenance and pending verification; no new package feed/version is introduced.
- The bounded cancellable LSP actor loads actual evaluated C# projects, retains UTF-16 document overlays, and answers compiler diagnostics, completion, QuickInfo, source definitions/references, symbols, signatures, formatting, rename and simplify proposals through Roslyn APIs. Refactor proposals retain document versions and reject changed captured sources, new compiler errors, unresolved conflicts and inconsistent linked edits. Source documents are written only by the existing REF1 owner.
- Added actual evaluated-project and symbol/assembly receipts plus an owned semantic extension boundary for later Unity/library-source modules. Linked semantic contexts require an explicit project context. Metadata source navigation remains with LTR-6; normal selected context/model controls and richer C# refactor integration continue after this checkpoint.
- The offline owned-host recipe verifies the previous dependency archive/assets, compiles against those direct references using an empty package-source configuration, and records source/output digests. Authored payload-tamper tests and extended the existing real stdin/stdout cross-project semantic/REF1 journey with model and Undo/Redo assertions. This recipe and all tests remain unexecuted; independent host source review is pending. No builds, SDK tools, packages, feature executions, downloads or WSL ran.
## 2026-11-20: R17 managed inventory and evaluated SDK snapshot API underway

- Inventoried the existing supervised csharp-ls 0.28.0 transport, audited Roslyn 5.9.0/MSBuildWorkspace graph, .NET 10.0.403 pins, managed property/build/debug helpers and self-authored SDK fixtures. No private work solutions were read.
- Added an SDK-style MSBuild evaluation command/parser API retaining genuine Compile/ProjectReference/PackageReference/PackageVersion/analyzer metadata, explicit TFM/RID context, compiler properties and central-package/test-project facts. Project/TFM/RID mismatches and bounded malformed output refuse. The command starts no restore or build target; trust and process containment retain existing BuildSession ownership.
- Authored linked/removed/conditional/multitarget SDK fixtures and model/admission regressions for later execution. RoslynHost and normal product model integration continue separately. An independent source review cleared explicit inner-TFM admission and the real SDK fixture consumer; outer TFM discovery remains separate. This is an incremental source checkpoint, not R17 completion; runtime verification remains pending. No dotnet, build, test, feature, package installation or WSL execution occurred.

## 2026-11-20: R17 LTR-17 governed language-server onboarding

- Authored application-only local stdio registry, bounded identity/selectors/configuration manifests, exact executable/payload/license SHA256 pins and existing SPDX allowlist admission. Configure Language Servers imports/reviews local manifests; no packages are downloaded or bundled. Generic supervised services start lazily on actual in-project documents and retain existing specialized language routes.
- Added real lifecycle/document/diagnostic/Problems integration, exact admitted document requester routes, per-launch trust+physical-root/pin checks and request/reply/applyEdit source guards. Root replacement retires services and requires renewed trust; stale/failed observations withdraw diagnostics/insight. Declared versions stay separate from actual initialize serverInfo. ADR0117 records limits and governance.
- Registry, guarded launcher, supervised generic wire, retained routing and onboarding refusal tests are authored. Independent Astra source review cleared the initial implementation and focused corrections for physical-root/external-document/stale observations and returned edit participants. No builds, tests, feature execution, downloads, WSL or pushes occurred. Next: focused source rereview, additive SLN18/Roslyn joins and later real-server acceptance.
## 2026-11-20 R16 C++, Lua and FrostEngine implementation milestone

R16 adds LLVM native coverage with per-line editor counts, owned CPU profiling through ETW or perf, MSBuild property/import locations and previewed CMake target rename. Hosted GitHub and GitLab review supports changed files, pinned inline comments, discussion refresh and replies. A trust or selection change during submission requires a refresh before retry. The editor and terminal expose text, diagnostic navigation and retained scrollback through their accessibility interfaces.

The optional Claude C1 bridge uses explicit workspace consent, a local authenticated transport and a native terminal. The per-user installer, file associations and CLI diff/merge/wait paths are implemented. Tool upgrade and local release evidence handling are recorded in ADR 0106. GPT-6 Astra reviewed the combined source and authored regressions.

This is a source milestone. The Windows/WSL full suite, sanitizers, latency budgets, installer round-trip, provider interoperability and release sign-off remain pending under deferred execution. No 1.0 binary or updater release was produced.

## 2026-11-20: R14 main joined into R16 integration

Locally merged published main 1d5b0c46 into codex/r16-integration 06630d1b. Additive conflict resolution retains GLSL and MSBuild provider routing, all document readiness/version paths, agent/hosting/shader requester fixtures, and both progress histories. Automatic CMake, coverage, CLI, schema/hierarchy and Workbench hooks retained. GLSL stop-token propagation and worker/GUI handoff remain unchanged. Only git diff --check performed; no builds, tests, feature execution, WSL or push. Independent Astra composed-join review remains pending.

## 2026-11-20: R16 UX-14 anchored PR review source follow-up

- Added actual provider file-patch pages and strictly derived old/new line anchors, original/new rename paths and immutable GitHub head/base or GitLab base/start/head refs. The existing panel now loads reviewed lines, confirms/sends exact inline comments, reads/refetches actual existing discussions and replies to actual thread roots. Provider response IDs, bodies and original position/commit are validated; stale refs refuse, ambiguous outcomes keep the draft and require refresh rather than automatic POST retries.
- Context/selection/anchor changes cancel old work. Production project-trust revisions survive revoke/regrant, and original/outdated positions remain explicit in refreshed comments. Missing/binary/truncated/oversized patch evidence has no sendable anchors. Authored provider-format and normal panel fixtures cover pinned comments, thread replies, stale base/head, uncertain responses, modal review switches and trust-revision cancellation. Independent source review is pending; no provider CLI/API, feature, build, test or WSL execution occurred.
- **Exact R16 boundary:** PLAN Appendix C UX-14 defines PR review and manual network acceptance; feature matrix UX-14 currently maps no numbered Appendix A rows. This source completes the requested line-review entry points within that bounded profile, not runtime acceptance. Source supports explicit installed/authenticated GitHub/GitLab CLI account identity, open-review pages, metadata/raw diff, verified checkout, top-level comments/approvals, GitHub request-changes, single-line comments and discussion replies. GitLab request-changes stays explicitly unsupported; signin/account-management UI, repository creation/sharing, multiline/file-comment creation, review batches and resolve/reopen controls are not claimed.
- **Broader Git debt is not silently added as new R16 gates:** rows 32/203/204/207/208/209/210 map to UX-12 (R15; historical M5/M11). Existing source has full-file selected commits/amend/checks, basic branch/remote operations, rebase Continue/Skip/Abort, stash, a 300-commit log snapshot with branch/text filtering, separate blame table and asynchronous clone progress/cancel. It does not implement hunk/line partial commits, changelists, real partial shelves (stash aliases are not shelves), full paged author/path/date history, age-coloured gutter blame/clickthrough, general revision/branch comparisons, sequencer controls beyond rebase, dedicated Undo Commit or outgoing-commit push review. LFS detection/management and worktree management are absent (linked-worktree discovery alone exists). Signing is left to Git configuration without the planned preflight/agent/askpass bridge or dedicated 60-second signing guard. These section-2/parity-ledger/historical gaps remain recorded against their existing scope or unmapped ledger; none is marked done by this PR review slice.

## 2026-11-20: R16 native analysis UI/profiling draft checkpoint

- Drafted selected Native/CMake/MSBuild coverage/import/profiling actions through existing Save All/build/task preparation, actual-count independent coverage gutters, timed installed perf/WPR/xperf sample collection, raw genuine tool reports, local symbols and named ETW-instance retirement. ADR0111 records the external OS-tool boundary and observed-source provenance limits. Pinned LLVM coverage tools join the staged payload.
- Authored later normal Workbench coverage/gutter, owned ETW startup-cancellation, trace-mutation and real OS hot-function oracle fixtures; staging fixture inputs include both LLVM coverage executables. These drafts have not been built or executed. Earlier coverage collection core18c305fb received narrow independent Astra source review; UI/profiling/staging review is still pending.
- Initial reviewer findings were addressed in source: direct selection/configuration/model publication signals revoke the thread-safe queued-worker stop token, a GUI admission watch also retires preparation on trust/profile changes, and a separate cheap worker admission check polls every 20 ms to stop already running owned trees on trust loss. Authored regressions cover selected-configuration replacement immediately before queuing (no child) and live admission revocation of an already running child (owned termination). These fixes await independent rereview; source drafting is not runtime acceptance. Root requested focused source commits and release of this worker slot while the review queue proceeds. No builds, tests, feature execution, probes, installation or WSL occurred.

## 2026-11-20 — R16 C1 source (codex/r16-c1)

- UX-17 C1: explicit per-window workspace consent after L1/trust, loopback-only authenticated
  WebSocket/MCP editor bridge, current-user discovery/cleanup, per-session generation, revocation,
  expiry and disconnect. No startup listener or provider process. Bounded framing, payloads,
  outstanding calls and clients; no Origin fallback or all-interface bind.
- Direct opt-in user-installed CLI version/auth detection and PTY Agent Terminal, without shell
  interpolation, automatic login, prompts, hooks or credential reads. Older CLI terminal-only mode.
- Real editor metadata/diagnostics and selection/mention notifications, editable nonblocking diff
  review with explicit Apply/Reject, save approval and once-only completion. Physical workspace
  resources only; same-file diff target; Windows WSL drive spellings retain root containment.
- Offline fixtures authored for no-consent listener refusal, private discovery lifetime, cross-window
  tokens, Origin rejection, initialization/masking/fragmentation, revocation and resource boundaries.
- Astra source review found and fixed modal lifetimes, stale consent generations, probe trust
  admission, diff baseline identity, auth status parsing and request accounting. No builds/tests,
  provider launches, prompts, data transfer, installs/downloads or WSL execution performed. Real CLI
  interoperability, ACL/WSL acceptance and runtime budgets remain local verification gates (ADR0108).

## 2026-11-20 — R16 delivery source (codex/r16-delivery)

- FND-17: preserved and completed existing CLI drafts with standalone shared-editor diff/merge,
  bounded UTF-8 admission, stale snapshot rejection, atomic output and cancellation status. Requires
  R15 editor APIs from 8ee29a92. Wait uses inferred owning-project IPC, actual editor lifetime,
  accepted shutdown acknowledgement, renewable bounded tickets and busy-owner polling.
- Added manifest-owned Windows per-user install/uninstall with optional HKCU project association;
  foreign/modified files survive uninstall. Python prerequisite remains. Linux stages bundle Qt/ICU/plugins with relocatable lookup and pinned Qt source notices.
- Both stage scripts require/copy standalone source-pinned Lua plus matching API library and notice.
- UPG-1/REL-1: offline candidate-lock plan and local evidence validation infrastructure, with explicit
  source/lock hashes, named gates and user sign-off record. No pins bumped or release claim made.
- Tests authored: CLI parser cases and temporary-file installer/evidence regression fixtures plus real IPC editor-close ticket/replay coverage. No
  builds, tests, feature executions, installs, downloads, or WSL calls performed. Astra source review
  found owner routing, abandoned tickets, busy polling, duplicate-open and uninstall cleanup issues;
  fixes applied across repeated Astra source reviews; final packaging review surfaced no further blockers. Runtime checks not run. Runtime acceptance and release gates remain pending.

## 2026-11-20: R16 MSBuild and CMake language implementation

- SLN-18 adds bounded, read-only XML property/target declarations and literal import loading for `.props`/`.targets`, normal editor completion/hover/navigation, and actual winning property/import source origins reported by the already-trusted ProjectHost evaluation. Source declarations are labelled unevaluated; actual values are labelled by their last evaluated project/configuration. No source query starts evaluation, resolves unknown property functions, or grants trust.
- CMK-9 adds parser-backed syntax/duplicate-target inspections and configured literal target rename through the normal Rename action and REF1 atomic preview/Apply/Undo. Captured CMake input images include generated/external scripts as read-only evidence, alongside reply/CDB and current model/trust provenance. Reserved link grammar names and unsupported dynamic/indirect target spellings refuse instead of guessing. Literal relative `add_subdirectory` follows documented caller source-directory contexts and confirms each destination in the actual File API graph. Direct absolute `include` is supported; conditional/OPTIONAL/module-search imports and hidden EVAL/CALL/callback evaluation explicitly refuse. Relative includes remain ambiguous because CMake searches module paths before source fallback.
- Authored future actual MSBuild CLI value/import origin and CMake configure/File API target-dependency oracles; normal UI fixtures cover untrusted source navigation, multi-file atomic rename/Undo and changed closed-input refusal during preview. No build, test, configure, feature, native tool or WSL execution occurred. Independent Astra source review has closed target grammar/native Windows containment findings; normal UI/atomic/stale-preview source fixtures are reviewed; the final direct-import/source-context delta is under source re-review. Runtime milestone acceptance remains deferred.

## 2026-11-20: R16 native text accessibility and explicit hosted-review CLI profiles

- Custom editor and terminal viewport now expose real text through Qt native accessibility factories. Editor offsets/selections use UTF-16 mappings over actual snapshots, editing retains undo and read-only admission, and geometry follows the actual viewport. Terminal exposes actual visible cells, wide/combining characters, program-owned caret, output selection and output notifications; it never pretends terminal output is editable. Astra source-reviewed 311dc966/d0fd127b without actionable findings. Windows/Linux screen-reader acceptance, diagnostic text navigation and whole-scrollback accessibility remain unexecuted/additional work.
- Added an explicit Pull Requests tool window using separately installed gh/glab executables, an explicit host/repository and real provider output. Account identity, bounded open-review pages, metadata, head-checked provider patches, checkout, comments, approval and GitHub request-changes use documented commands/API fields (ADR 0107). Opening/invalidation launches nothing. Review/checkout confirmation names the exact action, target, commit and body; review JSON uses stdin. Project/trust admission, generation invalidation, cancellation and mutex-gated worker callbacks prevent old-project completions from reappearing.
- Authored tests cover native editor UTF-16/emoji selection/edit/undo/read-only behavior, terminal wide-cell output/selection/geometry, both provider JSON contracts, malformed/duplicate identity rows, exact commit-pinned review bodies, refused/cancelled launches, actual CLI errors, changed-head diff rejection and zero-launch UI construction. No builds, tests, features, provider requests, outbound messages or WSL ran. Hosting sources await independent review; no complete UX14/UX19 or R16 runtime gate is claimed.
- Remaining hosted-VCS scope includes inline anchored comments, repository sharing/sign-in UX, worktree/LFS/signing depth and runtime provider conformance. Root coordinates the remaining R16 tracks and integration. C1 has a separate owner; this branch does not implement or claim its secure transport.
## 2026-11-20 R14 FrostEngine content integration

R14 connects the Engine View, asset usage queries and serialized property inspector to a paired FrostEngine session. Asset moves carry sidecars and reference edits through the IDE preview, journal and Undo. Engine templates, editor controls, measured performance data, export and multiplayer configurations use the engine's actual contracts. Data tables navigate to inherited schema declarations, and the Structure view shows the captured scene entity hierarchy.

GLSL completion, hover, definition, include navigation and Structure use the engine compiler and preprocessor. Validation publishes Problems, and previews use engine-rendered images. The corpus pin names the published companion revision that implements these commands. Completion omits scopes whose boundaries the pinned compiler cannot establish. Project-scoped asset metadata is available as an offline snapshot. Live diagnostics and usage observations clear on disconnect.

GPT-6.1 Sol authored the implementations and regression fixtures. GPT-6 Astra reviewed the source. Builds, runtime tests, paired-engine journeys and release packaging remain deferred at the user's request.

## 2026-11-20: R14 shader validation and real engine preview source

- Added authenticated Edit-only engine `shader.validate` over actual GLSL preprocessor/compiler and material serializer/program/layout APIs. The IDE captures main editor text, retains source/dependency and absence receipts, rejects dirty includes/stale source/session/state, and publishes actual source diagnostics in a separate Engine Shader Problems scope.
- Added genuine engine-rendered saved texture/material/sprite-sheet previews with isolated empty-content engine, copied session registry/VFS, bounded resource/readback/PNG paths, explicit failure on unavailable GPU or unresolved fallbacks, and source/texture hashes. IDE previews display validated PNG bytes as snapshots and close on editor/trust/session/state invalidation. The safe engine slice is committed at `698f9b5d`; other engine owners' changes were not staged.
- ADR 0103 records existing GLSL text/comment authoring plus explicit base-variant validation/navigation, no added language server or dependency, and supported preview scope. Shader semantic language-service work is not claimed complete by this slice.
- Authored real engine compiler/include/BOM/missing/material/readback fixtures, strict IDE response readers, and a composed later journey comparing Problems and displayed pixels with direct real engine oracles. Independent Astra source review cleared compiler, resource, lifetime and UI publication seams. Source formatting only ran; builds, tests, feature execution and WSL remain deferred.
- Authenticated transport loss now clears nonempty shader diagnostics, rendered previews and asset usage observations before withdrawing identity. The real later acceptance journey kills the actual paired editor after asserting both shader rows and preview content exist.
- Next: integrate additive constructor/header/document hooks with other R14 branches and continue GLSL authoring scope decisions. No blocking user question.

## 2026-11-20: R14 authenticated session tools and measured source attribution

- Added generated real `build.export` and localhost dedicated-server/two-client compound configurations using the selected installed tools. Each native child retains deferred trust revision, project invalidation and exact physical project-file admission; generated command edits refuse. Existing Run tabs, owned process containment and partial-start reporting remain authoritative.
- Added engine-listed Show/Open in FrostEditor through authenticated `editor.browse-assets`/`editor.open-asset`; Show clears a hiding browser search before selection. Added an explicit measured `stats.get` panel and optional two-second polling. Unexpected transport loss clears pending requests, reports, polling and inline metrics before replacement pairing.
- Inline performance values require explicit compiler macro-site identity plus a matching first-party build-source SHA256 receipt, trusted physical source and exact editor/captured bytes. The engine producer generates a bounded source receipt table through CMake input dependencies; absent/mismatched receipts suppress inline attribution while measured statistics remain available. No scope-name-to-function inference or invented timing values is used.
- Authored parser/hash/configuration regressions, production queued-export trust/project refusal, actual socket-loss cleanup with nonempty lenses, and later real-engine stats/browser/export receipts and three-process multiplayer ownership acceptance. Independent source review cleared the decoder, source receipts, lifecycle and final native admission fixes. Pinned formatting and whitespace inspection were performed; builds, tests, feature execution, WSL and runtime/performance acceptance remain deferred. No runtime exit criterion or binary release is claimed.
- Next: integrate with the other R14 content/asset/shader slices, then continue the roadmap. Runtime acceptance remains pending under implementation-first.
## 2026-11-20: R14 FEC-9b engine asset transaction consumer

- Authored typed bounded actual engine plan/lease/reversible-receipt parsing and composed normal file Rename/Move with source/.fmeta moves and engine reference before/after images in one preview/native REF1 transaction. Exact session/trust/physical project and raw input guards are checked; retained engine inverse receipts join native Undo/Redo and actual registry refresh/validation after settlement. Predecision refusals cancel leases; native PendingRecovery retains its lease through Resume. Uncertain post-settlement engine replies remain explicit reconciliation warnings/refusals.
- Added explicit restart recovery action and engine Rename/Move preflight: actual owned native journals settle before disconnected engine lease verification. The real recover command distinguishes absent lease from a verified retained before/after receipt; mixed state refuses. Authored same-process native Resume and native-journal restart with authenticated scripted stranded-lease fixtures cover the new seams, including no engine recovery request while the native obstruction remains. Independent Astra source review cleared the recovery follow-up; none of these tests were executed.
- Unsupported asset directory moves, source rename-plus-rewrite overlaps, dirty IDE inputs and open rewritten reference documents refuse. The producer admits persistent editor/headless sessions with all scenes/worlds closed and holds a native project mutation/process lock; one-shot contexts refuse. GUI/cross-process runtime acceptance remains unexecuted. No fallback or fabricated metadata refresh is used.
- Parser and native external-guard history regressions are authored. Independent Astra source review cleared the consumer after correcting nested-event-loop lifetime hazards; final admission uses bounded worker completion without GUI event pumping. Builds, tests, features, WSL and verification runners were not executed under the implementation-first override. Next: finalize paired-source review and later native/paired-engine acceptance.

## 2026-11-20: R14 selected-engine document schemas and validation slice

- Installed bounded actual document.schemas exports for the authenticated project's supported serializer shapes, with completion, hover and local structural findings. Malformed consumed keywords refuse the complete replacement. This covers exported .fmat/.fscene shapes, not all engine document types or the complete FEC-7 editing surface.
- Added captured-image document.validate and read-only document.validate-content actions publishing actual engine issues in Problems. Captured byte offsets map to UTF16 navigation; dirty edits, replaced physical identities, session loss and selected project changes revoke stale findings and schema profiles.
- Authored parser, dynamic-schema and HMAC-session UI regressions for envelope identity, unsafe locations, malformed nested schemas, Unicode coordinates, late dirty replies and disconnect/replacement loading. Independent Astra source review findings were fixed and rechecked. No builds, tests, feature executions or WSL were run; runtime acceptance remains deferred.
- Added New C++ Component for configured CMake executable membership: generated reflected field and actual registration module use the existing single REF1 creation/membership preview and Undo. Folder/library/solution profiles refuse before effects. Authored a disposable engine build/schema-export oracle; acceptance is not executed. Astra source review closed comment-splicing and control-byte findings.
- Added New FrostEngine Asset dialog for actual Scene/Prefab/Material and Behaviour/Physics/Test/Module generation through an Edit-only, mutation-permitted wrapper. Existing assets cannot be overwritten; the real FrostEditor owns sidecars and Undo. Session/project/trust are rechecked after the dialog. Authored seven-kind generator and modal trust-revocation regression sources; Astra source review passed.
- Source inspection found the document command descriptors lacked mandatory CLI examples/required example params, which would fail real registry admission. Corrected all four descriptors and authored isolated registration coverage; no execution was used to establish this source finding.
- Added captured .ftable/.fschema validation through the actual DataValidation file validators, retaining engine codes/messages and row/field/line locations. A read-only document.table-schema bridge resolves the captured Schema through the actual catalog and schema.info. Per-table inherited column/type/enum completion and documentation/default/range hover remain bound to that Schema reference, with bundled structural fallback after changes. Direct engine oracles and authenticated UI row-Problem regressions are authored; Astra source review passed, runtime remains deferred.
- Component shapes now preserve actual reflection documentation/defaults/bounds, entity/asset reference markers and accepted alternate scalar/vector/enum/flags encodings. This fixes default-output-only inferred type restrictions on valid serializer inputs. Dynamic extension metadata is checked before consumption, and POSIX traversal components cannot select a project profile. Actual reflection metadata and special float/flags regressions are authored; Astra source review closed the vector-string gap.
- Added actual-index asset type/path-prefix completion and exact-u64 handle/path/object navigation/hover, plus same-captured-document entity ID/name completion and exact declaration navigation. Actual index reset/republication revokes stale queries. Object completion updates authoritative Handle and Path atomically through standard additional edits, preserving multiline edits and unrelated fields. High-u64, filtering/revocation, ambiguous IDs and complete completion-commit-to-index resolution regressions are authored; Astra source review passed.
- Table column and nested field definition navigation follows actual schema.info declaredIn metadata to exact Columns/Fields Name tokens. Captured open schema text wins; closed project declarations use a bounded lossless reader with physical containment/identity checks and schema-generation cancellation. Inherited/open-buffer, revoked read, containment and size-limit tests are authored; Astra source review passed for valid engine schema nesting.
- Authored captured scene Parent hierarchy and generic supported-JSON Structure projection with exact ID/key selections, subtree-contained ranges and explicit duplicate/missing/unresolved/cyclic/depth/count refusal. Added project/schema/table/meta JSON syntax aliases. Offline completion/hover labels identify the real retained index snapshot; session-schema revocation withdraws live schemas while project/trust index revocation removes snapshot navigation. Hierarchy, bounds, generic outline and revocation-boundary tests are authored. Independent Astra review found a generic property key/whole-range containment issue; corrected it and authored recursive genuine-parser containment coverage. The combined hierarchy/snapshot slice is source-reviewed clear; no runtime execution occurred.
- Shared engine alias/test is committed as 3858746d atop the existing reviewed document schema/validation implementation. Next: finish shader/material validation and engine previews, and the remaining schema editing surface; no runtime exit is claimed.

## 2026-11-20 R13 C++ analysis implementation integrated

The default C++ bundle registers the Clang-backed index, native analyzer, preprocessor views and module actions. The SQLite index distinguishes build configurations. The analyzer emits SARIF for 33 AST checks and five control-flow checks. Idle, save and manual analysis share Workbench Problems publication and cancellation.

The preprocessor views show Clang's expanded output, macro events and includes. The module graph consumes P1689 scanner output and validates tracked inputs for each compile command before publishing results and navigating to a source. GPT-6 Astra reviewed the source changes and their combined registrations. Regression tests are in the repository. Execution, toolchain installation, corpus measurements and performance acceptance remain deferred.

## 2026-11-20: R13 normal preprocessor and module tools wired

- Explicit C++ actions now show actual expanded source, macro events and directed includes for a selected captured command, and actual pinned clang-scan-deps module relationships with unique interface-source navigation. The scanner consumes an owned private CDB without rewriting project commands. Missing tools and unsupported response/PCH/BMI/header-unit profiles refuse explicitly.
- Module freshness retains actual Clang preprocessor tracked-VFS receipts from every exact CDB row, bounded to 32 MiB total. All receipts and original command bytes are checked before/after scanning and before navigation, including headers outside project/include roots. Publication/navigation also retain active CDB, project/server/trust/cancellation and open-document identity/path/version guards. Snapshot result views remain labelled as snapshots.
- Authored normal Workbench action journeys cover actual import-to-interface navigation and refusal after an escaping included-header or original-CDB change. Independent Astra source review cleared the producer/client, scanner, final input closure, normal UI and authored journeys. Only source formatting ran. Builds, tests, feature execution, module compilation/navigation acceptance, clang -E equality and performance verification remain deferred.

## 2026-11-20: R13 CPP-13 actual preprocessor producer/client

- Added an isolated actual Clang preprocessor printer for one exact captured CDB command, callback-derived directed include edges and macro invocation/definition-token events. Full expanded source uses the Clang -E printer without line markers; definition tokens are not mislabelled as expanded tokens. The typed bounded client retains immutable input receipts and rejects unavailable/malformed responses.
- Authored a pinned clang -E -P output oracle, actual include/macro checks, changed-header refusal and ordinal-dialog project-switch regression. Independent Astra source review cleared producer/client/tests and UI admission source. No build, test, feature execution or WSL ran; clang -E equality remains an authored acceptance test. Combined preprocessor/module Workbench UI wiring continues in the next reviewed slice.

## 2026-11-20: R13 configuration index implementation checkpoint

- Added actual per-command Clang semantic indexing, persistent atomic configuration units, canonical symbol occurrences and relations, stale dependency exclusion, bounded queries and explicit rebuild/invalidate actions. Configuration identity retains the exact captured CDB ordinal; uncaptured/unindexed commands remain visibly outside coverage.
- Modal request admission retains project/server/trust/generation. Modeless navigation and derived queries retain query-time dependency receipts, validate on a background worker and recheck editor identity/path/version plus live admission before action. Save/reindex cannot bless old displayed coordinates.
- Storage, actual frontend/configuration, cancellation/refusal and modal-switch regression sources were authored. Independent Astra source review cleared this slice. Only source formatting ran; builds, tests, feature execution, WSL and performance verification remain deferred. CPP-8 baseline performance acceptance has not passed. CPP-13 and CPP-15 continue separately.

## 2026-11-20: R13 CPP-15 module scanner source implementation

- Added contained pinned-version clang-scan-deps execution over an exact captured arguments-form compilation database, explicit trust and mandatory pre/post current-context validation. Strict bounded P1689 decoding retains actual provider/import relationships; navigation resolves only a unique scanner-reported interface path. Relative scanner source paths, response-file commands and ambiguous providers refuse rather than infer a target.
- Module freshness uses real per-command CPP13 tracked-VFS dependency receipts before and after scanning and before navigation. Whole-project guessed closure was rejected during independent review because nested quoted includes can escape it; unsupported header-unit/opaque module profiles refuse.
- Added protocol unit cases and a later real pinned scanner/compiler fixture whose module name differs from its source filename; it scans relationships, precompiles the actual interface and compiles its importing consumer. No build, test, feature, native tool or WSL execution occurred. Workbench current-context integration is coordinated separately with CPP-8/13; independent Astra source review cleared scanner execution after correcting the actual LLVM version banner; receipt/UI followthrough review continues. Runtime module-build/navigation acceptance remains deferred.

## 2026-11-20: R13 native analyzer and Problems integration source

- Added isolated pinned-Clang `frost-analyzer`, source-owned AST/CFG inspection registry, exact configuration/dependency receipts, governed process orchestration, strict severity profiles and SARIF export/import. MISRA and Clazy are explicitly unsupported. Application deployment and both staging scripts include the native helper.
- Native module analysis publishes actual findings to Problems; editor idle/save jobs respect trust and Power Save. Editor snapshots, settings, provider/database identity and dependency bytes guard publication and export. Header edits analyze actual project TU configurations. Existing clang-tidy inspection remains separately available.
- Authored positive/control fixtures for every inspection, CFG mutation/alias/lifetime and cleanup-bearing return-move regressions, cross-configuration deletion-fix agreement, and a real application CFG-to-Problems/SARIF/stale-header journey. Independent source review cleared the requested AST/CFG and app/export joins. No builds, tests, feature executions, verification runners or WSL ran; runtime acceptance remains deferred.
- Next: integrate reviewed source and execute acceptance only when testing resumes. No blocking questions.

## 2026-11-14: R13 bundled C++ feature-host first vertical

- Normal C++ server selection now prefers the bundled isolated `frost-clang`, while explicit stock-server settings remain authoritative and missing bundles retain the existing stock fallback. The bundled choice must advertise its actual versioned feature-module capability before Running. Application builds and both platform staging scripts include the helper; its normal clangd mode resolves the staged pinned resource directory without changing explicit overrides, trust, synchronization or lifecycle behavior.
- Locator/capability and actual later definition-navigation tests are authored. ADR 0097 records the unchanged process/CRT boundary and the separate configuration-index, preprocessor and modules producer boundaries. These latter verticals remain to implement. No build, test, tool execution, indexing benchmark or journey was run.

## 2026-11-20: R15 workflow implementation integrated

R15 integrates independently of R13 and R14. The editor now offers Markdown preview with external resources blocked, anchored bookmarks, sticky scope labels, TODO search, history restore as an undoable buffer edit, and a paged read-only UTF-8 view for files of 128 MiB or larger. The shell supports floating editor groups and tools, persistent docking, Services, fullscreen, and temporary distraction-free mode. Indexed file search preserves recent-file order. Settings support previewed Visual Studio imports and native editor/keymap schemes.

Git commit checks retain the approved commands and staged input identity. Diff and three-way merge use editor documents and retain edits across asynchronous refreshes. Terminal profiles and OSC command markers consume the selected shell's actual configuration and output.

GPT-6.1 Sol authored the implementations and regression tests. GPT-6 Astra reviewed the source and the combined feature registrations. Runtime tests, large-file and search budgets, installation, and releases remain deferred. R12 is the last consecutive completed implementation round. R13 C++ analysis and R14 engine content remain in progress on their integration branches.

## 2026-11-20: R15 shell, indexed search, schemes and docking source checkpoint

- Search Everywhere uses immutable indexed file snapshots with cancellable bounded result retention; separator-only patterns retain fuzzy scoring, while empty queries preserve recent-file order. Those earlier search corrections were independently source-reviewed.
- Tool windows support owned floating hosts, drag docking and persisted side/mode/geometry. Hidden unpinned floating tools now restore their stripe access when shown. Services projects actual build, run and debug owners, with generation-checked debug Stop/navigation and no fabricated idle rows.
- Editor groups can float into owned windows and dock on native close without closing documents; split slots, floating mode and geometry round-trip in editor layouts. Fullscreen and distraction-free shell actions restore remembered chrome/tool visibility.
- Documented Visual Studio XML imports retain explicit font/color category selection and reviewable conditional application edits. Native scheme editing/import/export validates bounded JSON, editor color names/opacity and strict keymap semantics, exports through QSaveFile, and applies optimistic edits atomically.
- Authored regression sources cover floating editor ownership/layout, unpinned stripe restoration, Services empty state, shell mode restoration, native scheme round-trip, stale application edits and malformed/ineffective scheme values. Independent Astra source review is in progress; runtime builds, tests, feature execution, budgets and WSL remain deferred by user instruction. No R15 runtime acceptance or main merge is claimed.
- Next: resolve independent source findings and integrate the remaining R15 editor/VCS/terminal slices through the coordinator. No user questions block this branch.

## 2026-11-14: R15 bounded large-file product preview; runtime acceptance deferred

- New regular files at or above 128 MiB route through the product editor factory to a separate read-only UTF-8 byte-page view, without creating an empty editable document or invoking the inner editor. Existing editable load/reload/merge/hot-exit guards remain intact.
- Added IFileSystem retained native random-access readers with 64 KiB page bounds, 4 KiB positioned reads, native identity/size/write-metadata validation and cancellation. Lifetime-independent opener callbacks let background work outlive filesystem/view destruction without widget/host callbacks or GUI joins.
- The view has previous/next pages, 64-bit byte navigation, cancellable LF/CRLF line seeking without a whole-file line table, explicit encoding/unknown-line/page-edge constraints and surfaced read/identity errors. ADR 0105 documents this limited read-only profile; full mapped/editable large-file behavior remains outside this slice.
- Authored actual >1-GiB reader and 128-MiB product-factory fixtures plus UI encoding/navigation/cancellation/close/error tests for later execution. Independent GPT-6 Astra source review closed after encoding, opener-lifetime and authored-test corrections. No build, test, fixture generation, feature execution or benchmark ran, and no B15 or 1-GiB runtime acceptance is claimed.
- Next: integration and later runtime verification when the user resumes testing. No user question blocks this slice.

## 2026-11-20: R16 native coverage collection core

- Completed bounded actual llvm-profdata merge and llvm-cov baseline/LCOV export collection over an owned instrumented run or explicitly imported raw profiles. Strict parsing preserves line/branch counts, rejects contradictory/duplicate summaries, and reports missing instrumentation/tools rather than inferring counts. Tools use exact pinned-version admission; debuginfod is disabled.
- Binary, available source and raw-profile identities are captured/revalidated, project admission runs before subprocess launches and publication, and RunSession owns cancellation/output/deadline/tree cleanup. Source hashes describe observed snapshots and do not prove an arbitrary externally built binary used those source bytes.
- Authored parser/identity cases and a later genuine instrumented compiler/run/profile/export journey compared with independent llvm-cov show counts. Independent Astra source review cleared this core. No build, test, feature execution, probes or WSL ran. Normal configuration actions, gutters and native profiling continue separately; RUN-12 acceptance remains deferred.

## 2026-11-14: R12 Lua implementation integrated; runtime acceptance deferred

- Added explicit standalone Lua Script/REPL configurations, console stdin, and standalone lua-debug DAP using the same selected interpreter, arguments, environment and working directory. Lua 5.4.9 has an explicit offline Clang build recipe and optional staging, including Windows UTF-8 path resources. The recipe, interpreter and adapter have not been executed in this phase.
- Added actual Busted 2.2.0/LuaUnit 3.5 discovery and JUnit protocols, Unit Tests UI, selected Run/Debug and gutter routes. LuaUnit discovery interposes its genuine runner boundary before test bodies; missing/unsupported frameworks, invalid or incomplete reports and cleanup/decoding failures remain explicit errors. Frameworks are externally provisioned; no package installation occurred.
- Added shared Lua live/module templates, owned tree-sitter AST projection, bounded lexical scalar inline/local-closure extraction, and physically resolved module rename with literal require users, sidecars and project membership in one REF1 transaction. The conservative profile explicitly refuses dynamic environments, unsupported bindings/aliases, ambiguous module resolution and source-edit/move overlaps. Unchanged require bindings and absent destinations are checked against the proposed namespace; dirty buffers and original physical identities remain part of admission.
- Indexed host-input invalidation and generation-tagged refresh coalescing reduce unnecessary large-tree work. An explicit experimental EmmyLua Rust provider, Settings controls, pinned source ADR and opt-in comparison harness coexist with default LuaLS. No comparative runtime results, adoption recommendation or measured performance improvement is claimed.
- GPT-6.1 Sol implementations and the combined CMake/API/callback joins received independent GPT-6 Astra source review. Meaningful future tests cover actual interpreter/REPL/DAP, framework discovery/results/cancellation, AST-to-global-history composition, module/sidecar rename and a 2,000-module real LuaLS dirty-navigation oracle. Builds, tests, features, WSL, performance measurements and engine/standalone runtime acceptance remain deferred. No binary release was produced.
- R11 is on main (round merge 0e75569d, test namespace correction 5f982c1a). R13 analysis and R14 engine content continue; independent R15 Git/editor work has started in reused source checkouts. Continue the remaining implementation roadmap through R19 without treating this merge as a stopping point.

## 2026-11-14: R11 implementation integrated; runtime acceptance deferred

- Integrated atomic generated-file creation with project membership and retained Undo/Redo/recovery, shared live/file/module templates, actual C++ AST and clangd refactoring producers, class/header generation, explicit project-scoped signature editing, and recovered-AST Create from Usage. Create uses actual argument types, user-supplied implementation/return type where needed, captured header destinations, and strict candidate reparsing; unsupported profiles refuse explicitly.
- Integrated scoped clang-tidy export-fix previews against captured input overlays, separate published-diagnostic fixes, semantic completion/signature/inlay improvements, and actual Catch2/Boost.Test discovery/results with selected Run/Debug and gutter routes. Existing snapshot, trust, target, cancellation and transaction admission remain authoritative.
- GPT-6.1 Sol implementations and the final combined source joins received independent GPT-6 Astra source review. Meaningful test sources include real compiler/framework fixtures and a ten-operation AST-to-Workbench Undo/Redo component journey. Builds, tests, feature executions, WSL, performance measurements and engine-corpus acceptance remain deferred by the user. Source formatting and isolated encoding repairs were performed; no binary/version release was produced. Repository clang-format has no C# profile, so the changed C# source was retained without formatter rewriting.
- This checkpoint completes the R11 implementation phase within the explicit supported profiles documented by its producers; it does not claim runtime exit criteria passed. R12 Lua implementation and R13 C++ analysis continue, with independent R14 engine-asset work starting. Continue through the remaining roadmap rather than stopping at this merge.

## 2026-11-14: R11 explicit project-scoped Change Signature

- A composed component-fixture test now obtains ten actual AST proposals (signature, inline, extraction, safe delete and generators), applies each through the existing Workbench transaction API, and checks complete Undo/Redo history against exact images. It is authored and source-reviewed only; the PLAN engine-corpus journey and runtime acceptance remain deferred.
- Change Signature now accepts explicit parameter names, types, ordering, additions with caller-provided call expressions, and unused removals. The AST planner updates captured header declarations, source definitions and direct calls across all compilation-database configurations, then reparses and checks call bindings. Ordinary unique free functions and nonvirtual methods without bases are supported; defaults, overload/dependent contexts, address escapes, macro spelling, name/type capture and effectful existing arguments refuse with a reason. External callers remain outside the captured preview scope.
- The ordinary action opens a parameter-row editor; the simpler permutation action remains separately named Reorder Parameters. Multi-TU/header/member and semantic refusal regressions are authored. Independent Astra source review cleared the implementation, including type-name and declaration/reference macro guards. No builds, tests, helper execution or runtime acceptance occurred under implementation-first.

## 2026-11-14: R11 implementation continuing after R10

- R10 source is on `main` at `a51d9b99`. The remaining roadmap continues through R19; a round merge is a checkpoint, not a request to stop. Work remains implementation-first with bounded concurrent Sol implementers and focused independent Astra source reviews. Builds, tests, feature execution, WSL and performance runs remain off.
- R11's generated-file transaction now stages absent destinations, combines creation with project membership edits, and retains reversible native history and recovery. Clean generated-file views join editor Undo/Redo; dirty or format-changed views, conflicting aliases and foreign files refuse before effects. Existing parent directories are required. New tests cover native recovery, composed history and opened alias conflicts; they have not run.
- The Create source received independent review and is integrated on `codex/r11-integration`. C++ semantic refactoring, templates, generation/conversion actions and Catch2/Boost.Test work remain in progress. R11 is not yet implementation-complete or runtime-accepted; no new release has been built.

## 2026-11-14: R10 implementation integrated; execution deferred

- Added personal CMake kits, File API target/cache editing through configure, CMake declaration/target/variable completion and navigation, and configure debugging through an owned asynchronous local DAP transport. CMake language input reads are bounded and cancellable on the background scheduler; open editor snapshots take precedence. Standalone compilation-database and GNU Make workspaces, named/install targets and unambiguous Ninja object-file operations are wired into existing build, save, trust and run flows.
- Added MSBuild-backed property edits with evaluated-value tooltips, NMake intelligence, structured live diagnostics and binary-log recording/replay. Configuration selectors are inserted before the imports that consume them; unsupported import layouts refuse. Solution loading now uses an owned cancellable worker with complete-model publication, indexed evaluation results and explicit read-only approximate models on Linux. Model mutations, properties from both UI entry points and source-rename membership edits enforce that authority while ordinary source editing remains available.
- Added explicit dependency-manager setup for vcpkg, Conan 2 and Windows native NuGet local-feed restores. Operations retain the reviewed command/consent identity, check physical output containment, and integrate actual generated toolchains or native project properties. Native vcpkg integration refuses incompatible existing evaluated import hooks, including hooks supplied by imported property sheets.
- Added offline structural JSON editing profiles for presets, Lua configuration and engine documents, plus staged imports of supported local Visual Studio launch/task configurations. These are bounded profiles: no remote schema fetching, full engine semantic validation or invented executable products from compilation databases is claimed.
- GPT-6.1 Sol implementations and their combined API/source joins received independent GPT-6 Astra source reviews. Tests and fixtures were authored for project/configuration operations, 500-project loading and cancellation, actual later dependency restores, CMake debugging, JSON editing and import behavior. Builds, tests, feature execution, package-manager invocation, WSL, performance runs and verification runners remain deferred by the user's instruction. Source formatting and encoding repairs were the only local code-processing step; no binary or beta release was produced.
- The user paused work after reporting game frame-rate drops, then authorized resuming the same implementation-only plan. The resumed pass used fewer concurrent agents and disabled automatic Git maintenance for its Git operations. R11 starter work remains isolated and unmerged; this checkpoint delivers R10 source without claiming its runtime acceptance criteria have passed.

## 2026-11-14: R9 debugger implementation integrated; R10 in progress

- Added selectable Linux GDB native DAP with asynchronous version/transport preparation and Windows DbgEng launch/attach selection. The DbgEng adapter now implements conditional/hit/log/exception breakpoints, native value assignment and watchpoints, memory/register/disassembly/modules inspection, symbols/source maps, and thread command receipts. It preserves System32-only loading, read-only dump restrictions and a native-value fallback when the structured model is unavailable.
- Integrated capability-driven debugger views, register-group expansion, memory/disassembly paging and source navigation, persistent pinned watches, stale-stop/frame guards and final writer trust admission. Native thread commands report actual completion without inventing a persistent frozen-state observation. Exact call-target stepping is offered only by adapters that advertise it.
- Added bounded project/user/dependency Natvis discovery, original glm/ImVec visualizers, installed-STL/project-engine visualizer discovery, accepted-event-based reload watching, and Modules/symbol/source-map controls. Unsupported structured visualization remains visible; loaded state comes from the adapter. Symbol-server access requires the session's explicit opt-in.
- GPT-6 Astra source reviews covered the GPT-6.1 Sol implementations and their final integrated API/protocol/build-source joins. Tests were authored for real native launch/attach/watchpoint/value behavior, GDB sessions and visualizer projections, plus focused UI and failure-path regressions. No builds, tests, debugger sessions, WSL or performance runs were executed. The large-PDB latency/RSS target, 20-type visualization oracle and platform acceptance remain unverified; no beta binary was produced.
- R8 was pushed to `main` at `55b33a50`. Independent R10 implementations now cover CMake configuration/language/debugging, standalone projects, MSBuild properties/logging, solution scale, dependency managers and JSON/run-configuration support; those changes remain on their implementation branches until integrated source review.

## 2026-11-14: R8 implementation integrated; runtime acceptance deferred

- Implemented the shared refactoring transaction owner for disk edits, dirty buffers, source moves and project membership, with global Undo/Redo, retained native recovery records and retryable journal settlement. A failed dirty-buffer journal leaves the transaction pending; Resume retries durability without applying the text edit twice. Workbench actions publish views and language-service updates after settlement.
- Integrated selectable rename previews and asynchronous LibTooling conflict checks across compilation-database configurations. Captured source, buffer, include-directory and missing-include dependencies are checked before Apply. CMake membership edits and read-only ProjectHost `.vcxproj` rename plans join source and `.fmeta` moves in the same transaction. Unsupported dynamic project expressions are reported rather than guessed.
- Cross-language binding Apply covers indexed Lua, native registration sites and directly mapped literal `ExecuteString` chunks. Computed, macro and concatenated chunks remain explicit preview exclusions. Engine metadata refresh follows actual settlement; stale binaries require a rebuild and do not produce predicted metadata.
- GPT-6.1 Sol implementations received independent GPT-6 Astra source reviews. Regression sources cover semantic rename, previews, project planning, native recovery, dirty-buffer journal failure/retry and composed Workbench history. No builds, feature runs, test execution, WSL or verification runners were used in this continuation. Runtime correctness, the 50-file timing target, build-after-refactoring and Windows/WSL golden-corpus acceptance remain unverified under the user's implementation-first override.
- R5/R6 and R7 are already on `main`. R9 debugger implementations are being integrated separately; independent R10 project/configuration work has started. No new binary or beta release was built.

## 2026-11-14: R10 standalone C++ projects and native file build source

- Added explicit compile_commands.json and GNU Make project opening, recent/session identity, marker discovery and clangd database routing. Folder opening does not evaluate recipes or run a build. Existing per-folder native Run/Debug configurations remain the executable authority; compilation databases do not invent link products.
- Added a GNU Make backend for Build/Rebuild/Clean, literal targets and Install, sharing Save All, project trust, build/run/edit admission, contained process cancellation, streamed output and compiler diagnostics with other build paths. Missing Make reports tool unavailable. Make projects without a database retain clangd fallback flags; the IDE does not invent compile commands or automatically execute a capture tool.
- Added CMake named/install targets and Ninja single-file Build/Compile/Rebuild/Clean from the actual compilation database's unique object output. Build uses cmake --build; object clean uses native Ninja's target clean. Missing/ambiguous/outside outputs and other generators refuse explicitly; personal build wrappers do not silently receive file operations.
- Authored model/argv, application admission/save-cancellation/rebuild-failure, and native CMake command tests. Independent source review completed. No build, test, external tool, WSL or feature execution ran under the implementation-first override; runtime acceptance remains deferred.

## 2026-11-14: R11 provider conversions and live diagnostic fixes

- Added an explicit conversions action listing actual clangd rewrite/tweak choices and a provider-backed create/declaration-fix chooser. Admission is captured before the code-action request and retained through choice and execution; no replacement text or missing declaration type is inferred from titles or diagnostic prose. A recovery-AST create path is still separate remaining work when the provider has no creation action.
- Added a separately labelled published-project-diagnostic quickfix union. Every selected before-image is captured before queries; only unique or uniquely preferred direct provider fixes are chosen, duplicate edits coalesce, conflicts/versions/uncaptured targets/disk aliases refuse, and unresolved diagnostics remain reported. The normal module `code.fixInScope` action belongs to the separately owned real clang-tidy export-fix implementation; live diagnostics are not advertised as whole-module analysis.
- Unsupported LSP resource actions remain visible with explicit refusal metadata, never partial text edits. Shared target validation preserves generated-metadata/read-only/external-change protections. Existing custom signature UI now says Reorder Parameters rather than advertising unrestricted signature editing.
- Authored union/conflict/ambiguity/resource, controller routing and real-clangd conversion fixtures. Independent targeted source review passed; only changed-source formatting ran. No build, test or feature execution occurred. Full project signature editing, recovery-AST creation and the composed ten-operation journey remain tracked followups, not completed runtime acceptance.

## 2026-11-14: R11 actual class/header member generation source

- Added getters/setters, field equality, `formatTo` stream member templates and direct-base declared virtual override stubs from actual Clang record/field/method types. Generated members carry Doxygen stubs. Constructor/special-member/pure-override support continues through actual clangd actions with the same before-query semantic admission.
- Selected project headers are analyzed in their real captured translation-unit contexts; candidate bytes must agree across configurations and every supplied configuration reparses with immutable dependencies. Name collisions, insertion-time macros, unsupported template/field/base policies and missing receipts refuse. Override bodies are explicitly unimplemented throwing stubs: noexcept methods refuse, and exception-disabled/otherwise-invalid output fails candidate parsing. Ancestor virtual closure is not claimed. Formatting is a caller-instantiated stream template, not an invented `toString` implementation.
- Normal Generate menu and Find Action routes are wired, with authored header/member/override/refusal goldens. Targeted independent source review passed; only changed-source formatting ran. Builds, tests and runtime verification remain deferred. REF10, usage-driven declarations, project signature breadth and the composed scripted journey continue separately.

## 2026-11-14: R11 Move and safe-delete source checkpoint

- Normal C++ Move File now invokes the existing source/sidecar/project-membership transaction producer; it performs no separate filesystem move or post-move project write. Symbol move is not claimed by this file operation.
- Added canonical AST safe-delete for unreferenced automatic scalar locals and single internal free-function definitions. Every supplied compilation configuration is replayed; references, dependent overload candidates, using shadows, initializer effects, attributes, assembly and controlled declaration substatements refuse. File deletion is not simulated by emptying a file.
- Authored positive/refusal AST goldens and controller owner-dispatch tests. Targeted independent source review passed; only source formatting was performed. Builds, tests and runtime verification remain deferred by user instruction. REF9/10 and broader project signature support continue separately.

## 2026-11-14: R11 AST refactoring and authoritative clangd transaction checkpoint

- Added a read-only `frost-clang --plan-ast-refactoring` operation dispatcher, reusing the unchanged R8 immutable VFS capture policy and complete supplied compilation-database admission. Proposals carry atomic before/after images, input/absence/directory receipts and reparsed candidate configurations; they never write source.
- Added a bounded custom change-signature parameter-permutation profile, const-local/call inline profiles, and return-expression variable/constant/helper/field extraction profiles. Unsupported macros, escapes, ambiguity, side effects and identifier/type rebinding refuse. Custom signature currently requires an internal non-overloaded free-function definition in the selected source; project-wide declarations/member signature breadth is not claimed by this checkpoint. Applicability is visible in the custom preview.
- Normal Extract Variable/Method and Inline Variable use the actual clangd tweaks. Explicit C++ tweak/refactoring requests capture document text/LSP versions, project, server and trust before the code-action request; request-owned callbacks serialize semantic commands through terminal response. The actual returned WorkspaceEdit is previewed and applied as one REF-1 transaction. Uncaptured closed-file edits and LSP resource operations refuse explicitly. Automatic formatting/save actions retain their existing path.
- Authored real-AST goldens and regression refusals for dropped unused-argument effects, shadowed initializers and macro initializers; added typed transport and controller stale-selection tests plus a real-clangd inline fixture. Independent source review covered the operation fixes and routing. No build, test, feature execution, WSL or verification runner was run; runtime acceptance remains deferred under the user's implementation-first instruction.

## 2026-11-14: R7 implementation recovery on current main

- Recovered the existing R7 IDE implementation onto current `main`, preserving the older integration candidates and their staged/unstaged work. The recovered source includes authenticated engine Lua DAP, independent/compound sessions, mixed native/Lua debugging, the engine Unit Tests provider, recovered crash-artifact inspection, and AST-backed cross-language binding navigation/usages/rename previews. Current R5/R6 and header-hierarchy fixes remain in the base.
- Added the two missing composed acceptance test sources: real scene listing/selected results through the Workbench provider, and a real owned editor crash recovered into a read-only dump session. Their Windows adapter dependency is explicit. Existing engine corpus tests explicitly provision their separate crash and DbgEng helper targets.
- This continuation follows the user's implementation-first override: no build, feature execution, test, WSL or verification runner was run. Source review is the current evidence; runtime behavior and performance remain unverified. Rename application remains REF-1 work in R8, rather than an R7 preview claim.

## 2026-11-14: R5/R6 merged; implementation-first continuation

- R5/R6 source was merged and pushed to `main` as `6d101b16` at the user's explicit instruction. Engine R6 source `37cc258b` is published on `codex/r6-contract`; the corpus lock now selects it. The worktree was clean and GitHub's main ref matched the local merge. No build or test ran for the merge.
- Final combined Windows acceptance remains incomplete. Linux testing was cancelled and waived by the user after 40 passing cases; this is not a full pass. All verification processes were stopped. No new release was built.
- The user now requests implementation-first progress through the remaining rounds: write tests for later, use source review to assess correctness, commit incrementally and push implementation rounds to main. Builds, feature execution, test runs and verification-runner work remain off. The temporary override is recorded in `CLAUDE.md`; existing tests, budgets and architecture remain intact.
- Next: recover and finish the existing R7 IDE/engine source, then R8 refactoring transactions and producers. GPT-6.1 Sol agents implement; GPT-6 Astra reviews source. Runtime acceptance is deferred, not passed.

## 2026-11-14: User-authorized compilation limit removal and continued verification

- The user explicitly instructed that compilation must not be cancelled or failed automatically at 45 minutes because they are using the PC. The active wrapper had already loaded its deadlines into memory and had no live override mechanism. No manual cancellation, debugger patch or fabricated phase transition was performed. Its existing watchdog fired after build step 2,375/3,174; no test phase ran. The completed objects were retained. Final source, cache/tool/SDK, input and owned cleanup checks passed. This failed attempt remains recorded at `C:/FrostWork/builds/r6-engine/runs/linux-full-c905-33a240e1c8cb4839a6663685616167aa/`.
- A separate, independently reviewed runner now gives only compilation an explicit lease-owned mode without a wall-clock cutoff. The Linux supervisor, phase adapter/consumer and Windows host agree on that mode. Host heartbeat, cancellation, owned cleanup and the existing source/discovery/test limits remain enforced; finite phase limits are restored after compilation. The actual constructor/admission/phase-transition matrix passed 27/27 initially and independently. Four actual-adapter controls also passed initially and independently: normal lease-owned completion, the original bounded timeout, cancellation after a real worker starts, and real stale-host-lease cleanup. All receipts and input checks passed. Evidence: `build/engine-native-next/c905-lease-owned-build-proposal/controls/run-09db0447018d4508abcc7c9039639aca/` and `run-da1768a65932412998ed29e230f28d9f/`. Earlier runner versions and failed receipts remain intact.
- The final `c905311f` engine Linux Full continuation is active in the same incremental build directory, with the new compilation mode and unchanged compiler/jobs/source/test settings. Evidence: `C:/FrostWork/builds/r6-engine/runs/linux-full-c905-24c3effcc16a4cd08d9cd2b35bd59f9b/`. No Linux test pass, accepted engine pin, R5/R6 exit, `main` push or new beta is claimed. The earlier Windows Full 702/702 and Release compilation results remain valid at their recorded scope.
- The verified bounded R8 Prepare slice was committed and pushed as `e425ff7c`, following foundation `424fd2e5`. Its five-path commit preserved all 56 unrelated staged predecessor paths and all unrelated working bytes. The exact files have independent Windows 43/43 and Linux 44/44 focused passes on the recorded combined candidate; the minimal commit tree was source-reviewed, not separately built. Subsequent replacement/inverse and AST local-rename planning candidates are independently source-reviewed but uncompiled and unrun. Their authored tests are not acceptance results, and global Apply/Undo and R8 completion remain open.

## 2026-11-13: Linux supervisor recovery and R8 native preparation verification

- R5/R6 remain open; `main`, the published release and accepted engine pin remain unchanged. The ten root repair/documentation checkpoints through `7415b376` and the six-file R8 plan foundation `424fd2e5` are pushed to their feature branches. The foundation commit preserved all 56 unrelated staged predecessor paths; its footer distinguishes focused combined-tree evidence from an isolated-commit Full run.
- A second engine Linux Full attempt stopped during compilation, before tests, on an unlocalized supervisor `ESRCH`. Its indexed discovery remained within budget; source/tool/SDK and cleanup checks passed. Both failed Full attempts remain preserved. The subsequent supervisor repair treats disappearing proc entries narrowly and reconciles a failed pidfd wait only when the retained descriptor proves the process is gone. Unexpected identity contradictions remain fatal, with durable diagnostics. No test deadline or build budget changed.
- The first expanded supervisor control run passed eight cases but failed a test assumption that a naturally reaped child must produce `ESRCH`; supervisor cleanup succeeded. A separate control correction records the actual kernel outcome and labels deterministic injected errors explicitly. The corrected 12 controls passed initially and in Astra's independent repeat. Both observed natural wait `ECHILD`, children-file EOF, and a real held-stat `ESRCH`; injected paths remained separately labelled. Churn retained 1,540 process generations within the unchanged discovery budget. The exact Windows Job/WSL interruption check also passed initially and independently, including owned descendant exit, preservation of an unrelated process until its explicit cleanup, and unchanged inputs. Evidence: ignored `build/engine-native-next/esrch-reap-oracle-proposal/controls/` and `esrch-supervisor-proposal/controls/wsl-job-loss-diagnostic-8c3697d9bd04462487560fee18f44c96/` and `wsl-job-loss-diagnostic-204b00bc1ee543c7abb9ca84c96f0c9f/`. The final engine Linux Full retry is still pending; these are runner acceptance results, not engine test results.
- R8 Native Prepare passed 43/43 selected Windows tests twice, with no skips. The initial Linux launcher failed before starting the native supervisor because its shell file had CRLF endings; that failed receipt does not claim native cleanup proof. A separately reviewed LF entry then built 74 steps and passed 44/44 Linux tests with no skips in 0.39 seconds. An independent replay first stopped at admission because its guard rejected already-proven natural Windows helper exit. A separate, narrowly reviewed admission correction passed 46 independent pure controls and admits only the sealed original evidence with conclusive natural drain and all existing source/cache/binary/native proof checks. Astra's actual frozen Linux replay then passed the same 44/44 tests with no skips in 0.36 seconds, without configure or build. All final identity and owned cleanup checks passed. Evidence: `build/r8-native-prepare-linux-lf/runner/run-linux-20261113T222347Z-21328/` and `build/r8-native-prepare-replay-natural-drain/runner/run-linux-20261113T223516Z-29160/`. Failed receipts remain preserved. This accepts bounded native Prepare, not transactional Apply, global Undo or the R8 milestone.
- Separate final fuzz/staged-ASan runner proposals now have independent source review and 24/24 pure mock controls. Actual 600-second parser fuzzing and staged-ASan execution still require final source/build admission. R7's two additional composed acceptance tests are source-reviewed but uncompiled and unrun; the original integration and protected overlays remain intact. Remaining exit gates are recorded in ignored `build/r5-r6-final-remaining-gates.json`. No private work solution or live engine checkout was accessed.

## 2026-11-13: Header repair, incremental checkpoints and engine Release verification

- R5 and R6 remain open. The user requested sensible incremental commits and a push to `main` after each completed round. Nine focused commits are now pushed to `codex/r5-r6-completion`: search replacement (`bf65bc0d`), Windows ASan startup/crash reporting (`144bb98c`), physical path resolution (`4936648f`), engine admission (`12db31d4`), long-path launch handling (`7c866ffe`), project-window routing (`df0ec1d5`), real-tool fixtures (`064a1b04`), skip auditing (`fc86ded8`), and evaluated header hierarchy (`c9f20bf0`). Their messages state the actual focused verification and pending combined gates. `main`, the existing release and the accepted engine pin are unchanged.
- The first eight checkpoints changed Git history/index metadata only: all 3,126 working source files stayed byte-identical after each commit. The repair tree had already passed 154 focused Windows ASan cases twice, including Astra's independent repetition. The search repair additionally has an actual old-code assertion failure followed by a passing exact fix and 28/28 search tests. These are focused results, not a replacement for Full, WSL or corpus acceptance.
- The reported missing headers concern a Visual Studio solution on a separate work laptop. The user explicitly denied access to that private solution. Investigation and testing used owned synthetic projects only. A concrete model defect disconnected headers after an authoritative empty evaluation and failed to reattach them when they returned; newly evaluated files also ignored the loaded filter/folder policy. The repair restores parent edges and lookup indexes, preserves other projects/item kinds, and retains the existing membership boundary without a filesystem scan. It does not establish the cause on the unavailable work laptop.
- The old product implementation failed all three intended assertion cases in the model, streamed provider and explorer. The repaired candidate passed 44/44 selected Windows tests with zero skips in 7.41 seconds; Astra independently repeated 44/44 with zero skips in 6.89 seconds. Real MSBuild evaluation covered two projects across four configuration/platform pairs, both `.sln` and `.slnx`, imported/wildcard/shared/header-only items, an owned scratch build and reload. Explorer coverage checks visibility and the exact path emitted by its `openFile` signal. All source, tool, dependency, compiler/cache, binary and owned-process guards passed. Evidence: ignored `build/header-tree-investigation/runner/run-20261113T211616Z-4996/` and `runner-green-replay/run-20261113T212248Z-31136/`. All 3,146 root source files then matched the independently tested candidate byte for byte before the header commit. No released-GUI comparison or Linux header runtime pass is claimed here.
- Engine Windows Debug Full on source manifest `9135ca49` passed 702/702 CTest entries with no CTest skips in 5,065.26 seconds. Its mandatory real LuaLS case passed all 42 assertions. Source, executable, tool/archive and original SDK inventories were unchanged; owned cleanup passed. Astra independently reconciled the discovery, results, log and provenance. The 35 internal messages remain classified explicitly: 31 opt-in timing checks, one optimized-only check and three platform/filesystem conditions, with no missing mandatory LuaLS check. Evidence: `C:/FrostWork/builds/r6-engine/runs/windows-full-9135-e7b9ac12e6a14d8a9ddaf9a77f90c43b/`.
- The final engine manifest `c905311f` differs from that Windows Full source by one independently reviewed whitespace-only formatting correction. All 50 touched C++ files pass the pinned formatter. The Windows Release `FrostTests` compilation on `c905311f` passed in 38 minutes 26.9 seconds with zero compiler warnings/errors, MSVC 19.44 and warnings-as-errors intact. Astra independently checked the receipt and actual executable hash. All source/SDK/cleanup guards passed. This is compilation evidence, not Release test execution. Receipt: `C:/FrostWork/builds/r6-engine/runs/windows-release-c905-FrostTests-build-3d72a55460024bf391d6eebbf183a127/windows-release-c905-FrostTests-build-provenance.json` (SHA-256 `c3d79fda1d929cb0f6b302486046e056fa63617dc194281aefa26acb56357ca5`).
- The first GCC Linux Debug Full attempt on final engine source `c905311f` stopped at build step 229/3,659 because the supervisor exceeded its child-discovery deadline after retaining 813 process identities. No test phase ran. Source, compiler/tool/SDK and bounded cleanup checks passed. Astra identified growing historical scans and per-child durable receipt rewrites as concrete scaling problems; a separate indexed/batched discovery repair is being prepared with the existing deadlines and identity checks preserved. Evidence directory: `C:/FrostWork/builds/r6-engine/runs/linux-full-c905-22b4631f88d1459f968fda421917fd29/`. The failed evidence is retained; no Linux pass or new immutable engine pin is claimed. After a successful Linux gate: engine documentation/final source review and pin, combined IDE Windows/WSL Full and corpus/journeys, extended parser fuzzing, staged sanitizer checks, isolated project acceptance, and release/signing/updater checks remain required. The private work solution and live engine checkout remain excluded.
- Parallel R7 source work remains unaccepted at runtime. A source audit maps all seven exit criteria to authored implementations and tests. Astra identified two missing composed acceptance cases: real engine scene-test commands through the Unit Tests widget, and a real crash through the notification/action into a real read-only dump session. Sol is authoring those in a separate candidate while preserving the existing R7 tree and runner. Production binding-rename Apply/global Undo remains assigned to R8 by PLAN; read-only previews and disposable-clone rebuild oracles do not claim that functionality.
- The R8 structural plan foundation has independent Windows 32/32 and Linux 31/31 focused passes, with zero skips. The final independent Linux replay also passed its wrapper and cleanup checks; the earlier wrapper failure is preserved. Native Prepare and CMake membership-edit candidates have source-reviewed runners but have not run. This does not complete R8 or provide transaction Apply/global Undo. The R7 engine already contained the final formatting correction, so its reviewed carry was a no-op that preserved all 6,118 source files and Git state.

## 2026-11-13: R5/R6 recovery and continued roadmap work (in progress)

- The user resumed R5/R6 completion and authorized continuing through R7 and later rounds. Fresh GPT-6.1 Sol implementation agents and independent GPT-6 Astra reviewers recovered the saved work. No round exit, new release or new source push is claimed by this entry. The existing build 24 release is preserved.
- Recovery found a discrepancy in the November 11 handoff: its described shorter-install refusal and renamed GUI tests were absent from the current source. The narrowly authorized ADR 0012 refusal contract is now restored, alongside mandatory successful long-launch-spelling tests backed by short physical installations. The onscreen matrix initially failed when cells shared the same executable backing file; independent physical copies per cell passed all original length/form and success assertions. This supports fixture interference, without claiming a proven Windows mechanism. Separate physical long-install cases retain strict documented-refusal checks.
- Root passed the current focused ASan selection 33/33 in 19.67 seconds; Astra independently repeated 33/33 in 19.86 seconds with zero skips. Source tree `6b599a2ae7c1d2990d28587fba897357a95adce9` and binary hashes remained stable during repetition. Discovery/JUnit identity, ASan first-import order, real heap/global/native fault reports, dump handling and all new GUI cases passed. Evidence: ignored `build/r5-asan-resume-focused-r8-20261113*` and `build/astra-asan-current-20261113T152259-27984/`. This is a focused pass, not the full ASan or milestone gate.
- The complete ASan build exposed and repaired three test compilation defects: missing defining headers for owned asynchronous processes and tool windows, and a shadowing R2a loop variable. Astra reviewed each minimal correction. The subsequent full run on tree `7e7f7a8becb0965172a6eea62547d47a8ca71edc` finished in 1,298.84 seconds. Independent JUnit reconciliation records 3,996 passes, 14 failures, 20 skipped cases and two additional disabled entries. All 20 skipped cases launched and emitted output; none were dependency-not-run cases. The original log-only audit reported 19 because the staged LuaLS test uses skip return code 77 without its usual log marker; its reason is Debug-only instrumentation. The reviewed audit now merges the actual JUnit skip records and lists all 20, preserving the missing-pinned-tool failure policy and separating disabled cases. Sol passed 65 tooling tests; Astra independently passed nine focused checks and replayed the original evidence. No missing pinned-tool skip was found. No ASan memory-error report was found in the captured log. This is a failed gate, not acceptance. Evidence: ignored `build/r5-r6-asan-all-20261113T154432-29788/` and the `r4` driver log.
- Full-run follow-up separates actual defects from setup and test issues. The missing pinned managed server is now provisioned from its verified offline archive. Astra independently passed both repaired Python controls with zero skips. Source-reviewed restart fixtures preserve their original assertions using independent short physical installations; the relocated attach helper now receives its required adjacent ASan runtime. An open-document search-path bug is also repaired: replacement retains the exact matched document path, with a Windows case/separator regression and unchanged clangd timeout. These native fixes still need compilation and runtime verification; the exact clangd failure cause remains unconfirmed.
- Three previously skipped directory-alias controls now have reviewed Windows junction fixtures: watcher non-following and the two ordinary project-alias broker/dirty-tab cases. Original names, assertions and POSIX symlink behavior are preserved. The three remaining final-file symlink controls cannot be replaced by directory junctions or short names without changing their semantics and remain explicit Windows capability gaps. The broader focused ASan runner enforces mandatory discovery, zero skips, owned-process cleanup and binary/source provenance. Its compilation temporarily disables shared compiler-cache dispatch and restores the original cache policy afterward.
- The broader focused rebuild on tree `6edda93df28a8378290b4b899de9f422bb77dd60` collected three failed compilation edges: two users of the new junction helper lacked a direct UTF header, and the engine helper regression lacked its target's private header search path. No tests ran. Both minimal corrections are now applied and source-reviewed, without public API exposure or duplicated production code. The failed run restored the original cache policy and compiler flags and left no owned processes. Earlier launcher failures occurred before configuration; reviewed process-only PowerShell execution and module-context fixes preserve compiler PATH and sanitizer options. Actual A/B probing identified Python-mediated PowerShell 7 module-path inheritance in the native PowerShell 5 host. Evidence: ignored `build/r5-r6-asan-focused-repairs-20261113T164022Z-37572/` and the managed-import repair records. A new focused run remains required.
- The next focused Windows ASan run built all 45 incremental edges and passed 144/148 selected cases with zero skips on tree `4d6e84ea89f86b0e5814865aa7d665ec03b28d21`. Source and image hashes stayed unchanged, cache policy was restored, and owned-process cleanup passed. Restart, attach, search-path, physical identity and engine admission regressions passed. Four cases failed: clangd inherited an incompatible parent compilation database; two ordinary-alias broker cases timed out; and the managed debugger fixture had empty cached adapter inputs despite a verified installed payload. The reviewed clangd fixture now owns its compilation database, and explicit managed inputs plus generated-config verification are prepared. A diagnostic-only two-case broker run is being prepared without changing its assertions or deadlines. Evidence: ignored `build/r5-r6-asan-focused-repairs-20261113T170920Z-2156/`. This remains a failed focused gate; independent repetition and final platform gates remain open.
- The bounded broker diagnostic reproduced both failures and identified a native/Qt identity mismatch: real NTFS junctions and a known IO control resolve to the same physical target, while Qt canonical paths retain the alias and produce distinct IPC keys. Astra cleared a two-file repair using physical identity for broker routing and existing-view matching while retaining the dirty view's original spelling. Temporary diagnostic instrumentation is removed in the final patch; original timeouts and assertions remain. Diagnostic evidence is retained under `build/r5-r6-broker-diagnostic-20261113T173604Z-9184/`. An ignored runner file was edited after execution began; the captured executed runner matches the approved version, and the run correctly failed its explicit input-hash comparison. Cache restoration and owned-process cleanup succeeded. This is causal failure evidence, not a clean acceptance pass. The final repair still requires rebuilt runtime verification.
- The final broker/clangd/managed repair tree `384b88fdceb3f163ea58a94ebe629320c7cb5c81` rebuilt all 66 incremental ASan edges and passed the expanded selection 154/154 with zero skips in 204.19 seconds. Astra independently repeated 154/154 with zero skips in 198.90 seconds. All four prior focused failures are resolved; eight ordinary broker cases now pass, including dirty alias-tab reuse and real-target startup routing. Both runs verified source and explicit runner inputs, executable/plugin hashes, managed fixture configuration, original cache-policy restoration and empty owned process jobs. Evidence: ignored `build/r5-r6-asan-focused-repairs-20261113T174503Z-26648/` and `build/r5-r6-asan-focused-repairs-20261113T175026Z-38612/`. This closes the focused repair gate, not Full/WSL/corpus or either milestone.
- Engine identity and containment incorrectly used the deliberately alias-preserving `canonicalPath` API as physical identity. A separate fail-closed `physicalPath` operation and its engine call sites are now implemented and source-reviewed across 25 files, preserving document semantics, lexical trust keys and signed wire paths. Real directory aliases, same-parent NTFS short-name retargeting, permanent revocation and helper admission regressions are authored. Astra found and verified a repair to recheck the lexical root during every helper admission. Windows and POSIX runtime verification remains pending.
- The isolated engine's initial Windows Full run completed 702 tests: 696 passed and six failed. Recovery repaired a later C++20 test compile error. Manifest `887d401a764753e2da926ec33753b34b20cc914fc4fe4928e708a96fd8480738` rebuilt successfully in 10 minutes 41 seconds. Affected suites passed 8/8; Astra independently passed 53 runtime cases and 1,571 assertions on matching binaries. The isolated WSL snapshot was synchronized and hash-checked. No new engine pin is accepted.
- The quiet engine Runtime and Export reruns then passed in 489.01 and 94.88 seconds at their unchanged 600-second limits, with both source guards passing. To prevent the observed oversubscription, Astra reviewed a two-suite `RUN_SERIAL` scheduling change using the existing CTest mechanism; assertions, labels, fixtures and timeouts are unchanged. Updated engine manifest `23d4fb4f9c5ef1b26130be1fa6e07c81158eadab9f8dfe710e48e5df223ce77c` is synchronized to the isolated WSL snapshot and is the candidate for final platform gates.
- Windows Full on `23d4` passed 702/702 CTest entries in 4,927.63 seconds with zero CTest skips, unchanged 6,084-file source inventory and no remaining owned engine processes. Runtime and Export passed in 473.03 and 105.91 seconds. Internal message auditing found a mandatory LuaLS check had skipped because its environment variable was unset. The subsequent real pinned LuaLS run failed three checks (36/39 assertions passed): generated annotations contain syntax errors and an undefined type, and the project/sample checks report additional field/type mismatches. LuaLS also generated 20 standard-library metadata files in its SDK installation; pinned archive files remained unchanged, but the strict post-inventory check correctly failed. Those diagnostics and files are preserved. Generator/fixture corrections and isolated tool staging are under review; Release, Linux and accepted final-source engine gates remain open. Evidence: `C:/FrostWork/builds/r6-engine/` full and LuaLS supplemental logs.
- The engine LuaLS correction now has independent source approval and is applied across 20 files in the isolated R6 engine: truthful generated collection annotations, binding-owned indexed metadata, precise return/optional types and preserved negative-input assertions. Implementation manifest `09ddc0c683155aa6822295a9c346782c47b4720c8f62a1879459da4636512743` contains 6,084 files and matches the isolated WSL snapshot. Build, generated-document review, real LuaLS repetition and final platform gates remain pending. Separately, the pinned Linux managed language server was provisioned offline and verified (228 server files; existing debugger payload 25 files), resolving a known final-platform setup gap without application-runtime claims.
- Astra reviewed recovered sanitizer/overlay changes and saved WSL/fuzz runner identities without a source blocker. Combined Windows/WSL Full and Release gates, engine corpus and journeys, extended fuzzing, instrumented staging and project acceptance remain required. Heavy builds and runtime verification remain serialized.
- Preserved R7 integration conflicts are resolved in its separate worktree and scoped source reviews are clear. A concrete CTest-provider tab-container cast was repaired with checked provider resolution and expanded real-tool regression source. Root and Astra passed the synthetic staging controls 25/25 each; actual R7 runtime remains pending. Later predecessor fixes have been carried into that candidate with exact import evidence and scoped review. The newest root native fixes await runtime verification before being carried across. R8 disposable-file probes now have reviewed native observations on Windows NTFS and WSL ext4. Linux exercised no-clobber rename, inverse restoration, conflicts and lease limitations; Windows sharing controls worked, but its tested relative rename sequence failed before publication and is under bounded diagnosis. These observations are not product or round acceptance. Stronger draft filesystem guarantees are not treated as accepted requirements.
- Additional R7 binding, rename and engine-test admission fixes now have a reviewed 22-file scratch implementation. A combined 59-path predecessor/import proposal passed independent preservation review and retains three pre-existing unstaged candidate files; it has not been applied. The two newest root compilation fixes must be included when refreshing that proposal. R8 now has a separate `E:/dev/FrostIDE-r8-plan` worktree with a reviewed six-file, Qt-free operation-plan and structural-validator slice at tree `5738d915105978638414ddff106443178dfe63e5`. Its 15 tests are authored, not executed. Native Apply, platform authority, protocol freeze and round acceptance are not claimed.

## 2026-11-11: R5/R6 completion resumed; sanitizer repairs and first engine runtime evidence

- The user resumed completion of R5 and R6 before the next dated beta, with Sol implementation and independent Astra verification. Work continues on `codex/r5-r6-completion`, based on pushed source `d11a2b03bb2850a8f915c469bc6f20deabfaefd6`. The previous build 24 release candidate and existing tag are preserved. Neither round is declared complete by this entry.
- Actual Windows ASan rebuilds identified and repaired three causes: the runtime import library followed Qt imports in final images; LLD tail merging placed a valid Crashpad string in an ASan global redzone; and the manually instrumented Crashpad build lacked its sanitizer integration macro, then redundantly invoked the unconditional ASan exception reporter. The reviewed changes put the runtime first, disable LLD tail merging only in affected ASan links, preserve that flag through libsodium's configure step, and let the pinned ASan dispatcher apply its existing exception policy. Native dump assertions remain unchanged. New active-Crashpad controls verify real heap overflow, global overflow and default native-fault reports. No sanitizer, warning, budget or assertion was disabled.
- The coherent focused ASan run passed 26 of 27 cases. The remaining failure is `FrostProcess.GuiStartsTheCrashHandlerThroughTheShortLink`; bounded isolated diagnostics reproduce a launcher restart error and a runtime-loading error through a junction, while a matched short physical copy starts. Root passed both relocated-helper regressions. Astra independently reran the 26 passing focused cases with zero skips, explicitly excluding the unresolved GUI case. This is not a full ASan pass. Evidence: ignored `build/r5-asan-resume-focused-r4.log`, `build/r5-asan-resume-focused-r4.xml`, `build/astra-asan-current-26-20261111T174241/`, and the `build/r5-asan-gui-*` diagnostic directories.
- Follow-up diagnostics locate the long-install failure before launcher hardening and before ASan loads; native junction queries report `STATUS_BUFFER_OVERFLOW` when the executable's backing directory is long. No speculative workaround was adopted. ADR 0012's recorded user decision at lines 525-530 explicitly freezes further 260+ install-path work and requires a clear refusal for future failures. Applying that existing decision, the reviewed launcher change adds shorter-install guidance. Two renamed `...OrDocumentsRefusal` cases preserve their success assertions and additionally require the exact parent-owned access-denied refusal, correct linked-image identity, actionable text, exit 4 and no owned processes. The outcome is recorded as a documented refusal, not successful startup. The missing-plugin case retains its plugin-error assertions with the existing hard-link fixture pattern; the onscreen success matrix is unchanged. Source review is clear; actual build/runtime verification remains pending. Diagnostic evidence: ignored `build/r5-gui-launcher-diag/runtime3/` and `runtime4/`.
- The isolated R6 engine worktree `E:/dev/FrostEngine-r6` now builds its actual Windows Debug tests, editor and runtime. Source manifest `76a5890df8eac883f5b068c45715143ee04d1a5bb09c451333dc15a51de0b30b` includes independently reviewed canonical-project identity fixes and explicit JSON string conversions required by MSVC/doctest. The three new canonical-path regressions pass with 138 assertions. The full Debug suite is running; Release, native WSL and independent runtime repetition remain pending. No unverified engine commit has been pinned in the IDE. Evidence: `C:/FrostWork/builds/r6-engine/`.
- The user selected FrostIDE itself for project acceptance. A source-reviewed, isolated automation driver is ready to exercise actual open/edit/build/run/test/debug against a fresh same-source project copy, with exact process, breakpoint and selected-test oracles. It has not run yet. The pinned isolated engine supplies scale coverage; the live engine checkout remains untouched. This automation will not be recorded as a journey personally performed by the user.
- Native WSL verification preparation now includes an explicit Release leg alongside the existing Full/tidy/corpus legs, continuous mirror locking, per-invocation CTest evidence and source identity checks. Astra reviewed the wrapper; native shell syntax and eight mock/metadata controls pass. These are preparation checks, not Linux application acceptance. The published signed updater floor is build 24; the reviewed next-package plan reserves build 25 and refreshes the floor and completion date before packaging. No new package has been built or published.
- Next: resolve the GUI startup failure; complete engine platform gates and repin its accepted source; run combined Windows/WSL Full, tidy, corpus and journeys, extended parser fuzzing, actual ASan staging and project acceptance; then build, verify and package the next dated beta. Current-source milestone verification and release artifacts remain outstanding.

## 2026-11-11: Windows C++ release candidate 2026.11.11.0-beta, build 24

- The user requested a feature freeze and a usable Windows package before the usage limit, with Round 6 as the source boundary. The reviewed R6 integration was applied to the existing root checkout and its valid incremental Release build cache on branch `codex/r6-release-2026-11-11`. Claude/Gemini predecessor work and the reviewed R5 fixes are included. R7 work remains isolated and is not included in this package. Late managed, Notepad++, Unity-fixture and relocated ASan-helper test repairs were ported with independent review; legacy v1 engine fixtures were excluded because R6 has replacement v2 suites.
- The actual Release build passed after three narrowly reviewed compiler repairs: the schema's five-state vocabulary uses a constexpr array instead of a static owning set, a diagnostic regular expression has automatic lifetime, and a shadowing locator variable was renamed. No warning or test was disabled. Product source tree `d6d40908480dd007c79c200739d0627097041c48` was frozen for verification. Root passed 19/19 focused tests with zero skips in 13.06 seconds; Astra independently repeated 19/19 with zero skips in 12.93 seconds. These cover real CMake/MSBuild build, diagnostics, run/debug/step/stop, clangd editor features, native child cleanup, loader policy and local engine protocol/run-configuration checks. Frost-lint passed 3,124 files with zero violations.
- Release staging passed its tool, notice and symbol checks. Actual staged `--version`, `--selftest`, bundled clangd `--version`, and bundled LLDB adapter/library version checks all passed under private desktops, fresh profiles and a System32-only PATH; owned jobs were empty and desktops closed afterward. The portable stage contains 2,057 files (387.4 MB). The updater ZIP is 174,913,810 bytes, SHA256 `9bf41dc292f1aae272ad3ea9e425f1c795aa5adced4d4649efbfccec9772a6d8`; the separate symbol archive contains the matching application symbols. Output: `E:/FrostBuilds/releases/2026.11.11.0-beta/`. Evidence and preparation scripts: ignored `build/r6-release-2026-11-11/` and the release's `evidence/` directory.
- Published signed build 23 was checked before choosing build 24. Both update manifests and detached Ed25519 signatures were generated with the existing key matching the application's effective public key, with archive size, hash and release URLs verified. The `upload/` directory contains the five required assets. Existing stable-updater discovery requires a normal/latest GitHub release tagged `v2026.11.11.0-beta`; no assets, commits or tags were uploaded by this session.
- This is a focused Windows Release candidate, not a completed R5/R6 milestone gate. The preceding frozen-R5 Full run passed Debug (3,833 actual passes), Release (3,902), fuzz smoke (16/16) and eight corpus cases, but ASan failed 472 cases (452 Qt/CRT allocator, 18 crash-handler startup, two relocated-helper cases). The remaining cold CPP6 run was interrupted when the user prioritized packaging; prior independent cold-index evidence is retained below. A bounded allocator comparison reproduced the default failure and timed out under broader RTL hooks, so no sanitizer policy fix was accepted. Full WSL, the remaining full gates and real R6 FrostEngine/J4 acceptance remain pending. All feature and diagnostic work is frozen for handoff.

## 2026-11-11: R6-next source integration with the frozen R5 predecessor (runtime unverified)

- The isolated `E:/dev/FrostIDE-r6-next` worktree combines frozen R5 tree `3f76ba96ffee69830509c70fddcc5114d37891d9` with captured R6 source tree `c4020459497c880ab36ca02e64940aed337af258`. Original R5, R6, R7 and repair worktrees remain separate. The integration evidence and exclusive lane inventory are retained under the root worktree's ignored `build/r6-next-integration/` directory.
- Documentation preserves the complete R5 verification history and R6 source handoff below. The UI run target retains both the R5 result-tree and R6 engine configuration tests. Exact diagnostic-provenance lint entries retain the moved LiveDiagnostic message, parsed inspection findings and authenticated engine diagnostics. C++ integration remains separately owned.
- Source comparison confirms `tools/stage.ps1`, both verification scripts, their staging/control tests and the libsodium overlay match the frozen R5 versions. ASan staging retains pinned runtime provenance and staged hashes; tidy and targeted TSan retain default-on controls and fail-closed tidy summaries. R6 corpus targets retain locked platform presets, the independent Python authentication oracle and shared desktop/build locking. The Debug-only J4 journey and its helpers retain their captured R6 source. These comparisons establish source preservation only.
- This entry records source integration only. R5 combined Windows/WSL Full and remaining acceptance gates are pending. R6 remains unbuilt and runtime-unverified. Independent combined-source review, serialized builds/tests and mandatory real-engine corpus/J4 evidence remain required before acceptance.

## 2026-11-11: R5 independent resource passes and fail-closed verification defaults

- Astra independently passed both resource gates on frozen tree `b69687491c3ab1e17a12765c0a5ab10f7c6114f8`, with zero skips. Strict cold CPP6 retained all 3,754 entries, completed indexing in 1,140,879 ms, wrote 7,401 fresh shards, and passed all ten real navigation oracles. Native peak RSS was 4,278,276,096 bytes against the unchanged 4,294,967,296-byte cap. CPP4 completed its 1,289-TU concurrent-build workload in 607,245 ms, wrote 3,742 shards, and recorded native peak RSS 3,640,799,232 bytes and combined sampled peak 3,485.6 MiB. Test wall times were 1,143.93 and 609.91 seconds. Both tests' owned processes exited. Complete independent evidence: ignored `build/astra-r5-cpp6-cold-r14-detail.log` and `build/astra-r5-cpp4-cold-r14-detail.log`. These confirm the focused resource candidate; combined milestone gates remain pending.
- The candidate now implements ADR 0078 decision 10's R5 exit transition: tidy and targeted TSan default on, with existing explicit PowerShell false settings faithfully forwarded to Bash. Full TSan remains mandatory in Full regardless of the targeted switch. Astra also found and Sol repaired a pre-existing verification-truth bug: missing tidy summaries or explicit `tidy FAILED` output now fail either script even if the helper exits zero. Nonzero exits still fail; legitimate existing success variants remain accepted. This does not claim the hardening backlog or R5 is already closed.
- Root passed all 10 native PowerShell control tests and 11 native WSL Bash control tests on `d07d9525f1d77f84d4bfee45748907f7c6337ee4`, with no skips. Astra independently repeated both sets, 10/10 in 2.900 seconds and 11/11 in 0.595 seconds, checking matching source hashes and fixture bytes in a fresh ext4 control-suite tree. Tests exercise actual parameter binding, production tidy blocks, failure propagation and unchanged Full sanitizer dispatch. Evidence: `build/r5b-verification-{ps,sh}-tests-r15.log` and `build/astra-r5-verification-{ps,sh}-tests-r15.log`. These are script-control tests, not full Linux application verification.
- The pinned Qt 6.12.0 source archive required for real RelWithDebInfo staging is now provisioned at `C:/FrostWork/staging-inputs/r5-asan/qtbase-everywhere-src-6.12.0.tar.xz`, 51,220,268 bytes, SHA256 `a951bd163c7b80fc6b8c88d7668fb56abf91c152373e13c10666763238131307`. Evidence: `build/r5b-qt-source-r15.log`. Actual instrumented application staging/selftest remains pending after the ASan application build.
- Next: frozen-tree Windows Full with tidy/corpus, native WSL Full with tidy/corpus, real ASan stage/selftest, the four 600-second parser fuzz runs, and all remaining milestone journeys/UAT evidence. R6/R7 remain unbuilt source work. R8 has independently reviewed planning/contracts/IO options only; its concrete platform spikes and implementation remain pending. No milestone exit, acceptance commit or merge is claimed.

## 2026-11-11: R5 strict cold CPP6 pass; independent repetition and remaining gates pending

- The required Windows pre-execution residency policy with eight workers and low background-index priority passed the unchanged strict cold CPP6 gate on staged tree `fe9a91bd92242c447e5537dd099157fdfc9d2f02`. All 3,754 raw compilation-database entries were retained; indexing completed in 1,168,634 ms against the 1,200,000 ms deadline and wrote 7,401 fresh shards. All ten real navigation-oracle comparisons passed. Total test time was 1,171.73 seconds, with no skips. Evidence: ignored `build/r5b-cpp6-cold-r12.log` and retained full output `build/r5b-cpp6-cold-r12-detail.log`.
- Independent native counters observed peak resident memory of 4,278,288,384 bytes, strictly below the unchanged 4,294,967,296-byte cap, both after indexing and after queries. The applied/read-back quota was 4,278,190,080 bytes with flags 6. Peak private commit was 7,841,779,712 bytes and the final page-fault count was 46,622,539: this is resident-memory enforcement, not a private-commit cap. The timing margin is only 31,366 ms. Independent Astra cold repetition and the CPP4 concurrent-build gate remain required before resource-policy acceptance.
- R6/R7 remain source-only, unbuilt and unaccepted. The ignored non-UI integration audit now includes the latest residency/peak changes and found no field-dropping ProcessSpec forwarding in the inspected R6/R7 wrappers. R6 has an executable acceptance inventory; R8 transaction/admission/semantic contracts are being prepared and independently reviewed, without product edits or runtime acceptance. Full stable-tree Windows/WSL, Release, ASan application, tidy, corpus/journeys and extended parser fuzz gates remain pending; no round exit or merge is claimed.
- The separate CPP4 concurrent-build gate then passed on `581ac71ad2663ded21eed6869779f73c7d7042e3`: 1,289 translation units, 621,021 ms against 720,000 ms, 3,742 shards, native clangd peak 3,716,571,136 bytes and combined sampled peak 3,555.1 MiB. The governor selected six workers for this workload. Total test time was 623.01 seconds, zero skips. Evidence: `build/r5b-cpp4-cold-r13.log` and `build/r5b-cpp4-cold-r13-detail.log`. Both resource gates now have root passes, with independent Astra repetitions still pending.
- A source-only ASan preflight found normal build/discovery/test DLL deployment intact, but `tools/stage.ps1` omitted the runtime when explicitly staging an instrumented build. Sol added cache-driven, pinned-SDK/build-sidecar provenance checks before destination mutation, runtime copying, and final staged-hash validation. Four focused regression methods extend the existing staging suite; Astra cleared the two-file source change. Root and Astra each passed all 24 staging-script tests with zero skips in 22.606 and 21.991 seconds (`build/r5b-asan-stage-tests-r14.log`, `build/astra-r5-asan-stage-tests-r14.log`). Root's first direct-Python invocation inherited an incompatible PowerShell module path and failed because Get-FileHash was unavailable; the retained r13 log records that invocation error. The unchanged tests passed under their required Windows PowerShell 5 environment. Real instrumented RelWithDebInfo staging/selftest remains pending after the ASan application build.

## 2026-11-11: R5 faithful peak verification, second cold failure and ASan loader diagnosis

- The complete Debug rebuild of staged tree `4030deb5823b37b469dcacf48065588cc9df6d34` passed. Root then passed 64 focused tests, including the native allocate/release-before-first-sample regression and real-clangd metric lifecycle checks. Astra independently passed the same 64 with zero skips in 11.50 seconds. These establish the new OS-peak accounting behavior, not cold-index budget compliance. Evidence: ignored `build/r5b-debug-os-peak-build-r9.log`, `build/r5b-os-peak-and-tidy-tests-r9.log` and `build/astra-r5-os-peak-tests-r9.log`.
- Pinned LLVM Windows source shows that `low` and `background` both use background scheduling, while only `background` explicitly requests EcoQoS. A seven-file Windows-only candidate selected four workers with a 2 GiB admission reserve and `low` priority; Linux retained six workers, its 1 GiB reserve and `background`. Astra reviewed the actual policy/boundary changes. The focused build passed, root passed 31 tests, and Astra independently passed the same 31 with zero skips in 12.43 seconds on staged tree `14f3ffe0f7d4664437455cf269ad3f3a704cbaf8`.
- The unchanged cold CPP6 gate still failed after 1,203.12 seconds on that candidate: all 3,754 raw entries retained, indexing incomplete at 1,201,234 ms, OS peak 3,579,645,952 bytes. No ten-symbol oracle queries ran after the fatal completion assertion. Memory stayed below the cap during this incomplete run; this is not an accepted memory/timing result. Evidence: `build/r5b-cpp6-cold-r10.log`. A Windows continuous pre-execution residency-limit candidate is isolated and under source review, with native quota/cleanup tests required before another full cold run. It is a residency policy, not a committed-memory cap or a portable enforcement claim. No deadline, cap, source set or oracle is relaxed.
- The actual ASan configure attempt got past the repaired compiler/linker step but failed executing Autoconf's probe. Exact recorded-command reproduction showed native exit `0xC0000135` and MSYS exit 127 with the scrubbed PATH; adding only the detected pinned LLVM ASan DLL directory made both instrumented probes exit zero. No API-set DLL copying is needed. Astra approved an ASan-only seven-line overlay change requiring that exact runtime DLL and prepending its directory only during configure; the helper restores PATH afterwards. Full dependency configure/build verification is still pending. Evidence: `build/r5b-asan-configure-r9.log`, `build/r5b-asan-r9-evidence/` and `build/r5b-asan-loader-probe-r9/results.json`.
- Frost-lint found a stale exact-site allowance for the reviewed diagnostic message move. Its single-site context now matches `std::move(d.message)` while preserving the provenance/path/declaration/count checks; Astra approved the one-line metadata correction. The ASan and lint corrections are now integrated for verification. The IO residency fallback remains separate, unbuilt and unaccepted, including its new helper header; do not accidentally stage it with these small fixes. R5 remains open, and R6/R7 remain unbuilt source work.
- Subsequent verification: frost-lint passed all 3,070 files with zero violations (`build/r5b-frost-lint-r11.log`). The official ASan preset configuration then succeeded, including actual libsodium configure/build/install and the remaining dependency packages; configure took 248.9 seconds and generation 6.3 seconds (`build/r5b-asan-configure-r10.log`). This clears the dependency configuration blocker, not the ASan application build or test gate.
- The separately reviewed 19-file Windows residency candidate is now integrated for native verification. It applies and reads back a hard resident-working-set ceiling before the child's first instruction, preserves creation-time job/handle containment, and retains ownership through failure cleanup until actual exit. The service requests a page-aligned ceiling below the unchanged configured cap and admits a host-bounded eight-worker candidate only with this required launch policy; Linux retains its previous admission behavior. Independent corpus diagnostics assert native lifetime peak and report private/commit/page-fault/elapsed evidence. Native IO and service tests must pass before another cold run. No runtime quota enforcement, cold completion, or round acceptance is claimed by source review alone.
- Native verification found that a successfully applied/read-back 128 MiB OS quota still produced a kernel lifetime peak one page above that value. The tests now request a lower 112 MiB quota while retaining their original strict 128 MiB peak budget and full 256 MiB allocation/write/read workload; no above-budget tolerance was added. Documentation distinguishes OS policy from measured lifetime peak without asserting a cause or universal overshoot bound. The actual API succeeded without privilege adjustment. Root passed all seven native quota/cleanup cases and 34 governor/real-clangd cases; Astra independently passed the same sets with zero skips in 2.17 and 10.63 seconds. Focused tidy passed 22 translation units in 11.5 seconds. Evidence: `build/r5b-residency-{build,native-tests,service-tests}-r12.log`, `build/astra-r5-residency-{native,service}-r12.log` and `build/r5b-tidy-residency-r12.log`. This validates launch/measurement contracts on staged code tree `df195788d9963d588cdbf81eb5d64319603619f5`; the full cold CPP6 and CPP4 gates remain required before resource-policy acceptance.

## 2026-11-11: R5 tidy convergence and cold-index memory/timing failure (in progress)

- The full Debug build passed on staged candidate `b6e3d8633ac25fda25e065c233d60ff8c314d477`. Earlier compilation attempts exposed unnecessary virtual destructors on three final concrete classes and an unused test helper; Sol corrected them and Astra reviewed the ownership contracts. Root passed 20 focused tests. Astra independently passed 21 app/UI tests, 19 watcher/status/save-action tests and nine planner tests, all without skips. Evidence: ignored `build/r5b-debug-tidy-build-r8.log`, `build/r5b-tidy-focused-r8.log` and `build/astra-r5-tidy-*-r8.log`. These filenames identify verification attempts, not milestone R8.
- Full tidy checked 977 translation units in 488.7 seconds and failed with 11 findings in nine files, down from 802. The scoped upstream-source exclusion and all ownership-sensitive changes received independent review. Sol prepared the remaining call-site/signature corrections; Astra approved their source. They are now integrated with the measurement changes below but still require compilation, runtime and tidy verification.
- The strict cold CPP6 run failed after 1,203.88 seconds: all 3,754 raw compilation-database entries were retained, indexing remained incomplete at 1,201,192 ms, and sampled peak RSS reached 4,955,873,280 bytes against the unchanged 4,294,967,296-byte cap. Its ten navigation oracles did not run because the completion assertion failed. The actual command used six workers and a fresh scratch cache; more than 6,300 new shards were observed. Earlier direct OS high-water readings independently demonstrated the breach. Evidence: `build/r5b-cpp6-cold-r8.log` and `build/r5b-cpp6-cold-r8-os-peak*.json*`. Neither the earlier warm navigation pass nor CPP4's smaller first-party cold pass establishes compliance for this raw database.
- Sol implemented a separate OS-peak query using Windows `PeakWorkingSetSize` and Linux `VmHWM`, preserving current RSS and combined-current accounting. Missing peak data is an explicit error; current process/governor/round identity guards reject stale validation, and historical breaches remain visible. Both corpus gates now require a fresh valid peak after queries. A native allocate/touch/release-before-first-sample regression distinguishes historical peak from current memory. Astra approved the source and pinned formatting passed; execution remains pending. Admission constants are unchanged while a fix for both memory and timing is investigated. The observed six-worker run was CPU-bound, so reducing concurrency alone is not assumed to meet the existing deadlines.
- R6 and R7 remain unbuilt, unaccepted source work. Ignored integration inventories record exact overlap and semantic merge requirements. R8 has a source-readiness plan and independent architecture review only; it has no implementation or runtime acceptance. Next: build and test the integrated measurement/tidy delta, verify the ASan dependency repair, resolve cold-index resource compliance without weakening any cap/deadline/oracle, then complete stable-tree Windows/WSL Full, corpus/journeys and 600-second parser fuzz gates. No round exit, merge or acceptance commit is claimed.

## 2026-11-11: R5 focused repair verification and full-tidy follow-up (in progress)

- The first seven repairs are integrated in the main worktree's staged candidate `7d385ab57f50afd1534834bb9a952714c8739f89`. The focused Debug build passed after completing the regression launcher's required asynchronous forwarding interface. Root passed 28/28 governor, Problems, project-edit and process self-tests, then J3 and the real inspection corpus 2/2. Astra independently passed the same 30 tests with zero skips and all 15 symbol checks. The Debug freeze marker appeared in the top three frames for 26/27 independent samples, with the unchanged 300 ms workload and oracle. Evidence is in ignored `build/astra-r5-repairs-{debug,corpus,symbolize}.log`.
- CPP6's existing navigation test passed in 11.01 seconds using the shared on-disk index. This is useful navigation evidence but does not establish the repair under the original cold-index memory pressure. A separately named cold variant now copies every raw compilation-database byte into a fresh scratch directory, retains all original absolute command directories and flags, and requires its own newly written index shards. It preserves all ten tool oracles, the 20-minute index deadline and the 4 GiB cap. Astra approved the source; the cold variant is not built or run yet. The existing CPP4 cold-index benchmark passed: 1,289 TUs, 620,245 ms against 720,000 ms, 3,742 shards, peak clangd 3,412.9 MiB against 4,096 MiB and combined 3,426.4 MiB against 8,192 MiB. Its wall time was 622.50 seconds; this evidence is for the focused repair candidate before the tidy changes.
- Eight Sol workers addressed the 741 owned-source/test/tool tidy findings in disjoint paths in the isolated repair worktree. Three Astra reviewers inspected ownership, callback reentrancy, coroutine captures, initialization order, parser bounds and unchanged test assertions/budgets. Review caught and corrected an early cancellation-token move and an encoding regression. A strict byte audit found no invalid UTF-8 or changed non-ASCII characters across 361 changed files. Both the save-action and actual UI coroutine-factory lifetime regressions are independently source-clear, including safe failure against the old implementation. These tidy repairs are not compiled or runtime-verified.
- The remaining 61 findings were in pinned third-party translation units. The existing M1 integration handoff explicitly required excluding those sources before re-enabling tidy, and ADRs 0023/0051 preserve upstream vendoring. The planner now excludes only repository-root `third_party/tree-sitter/`, `third_party/grammars/` and `third_party/libvterm/`; owned wrappers, adapters and similarly named paths remain checked. Astra reviewed the scoped fix and full/changed/header/extra-database selection regressions. Tidy checks and vendored bytes are unchanged; planner regression execution remains pending.
- Next: finish cold-index evidence, integrate the independently reviewed tidy delta, compile and run its focused regressions, then rerun combined Windows/WSL Full, required corpus/journeys and extended parser fuzzing. Release CapScale and ASan dependency repairs still need runtime verification. Neither R5 nor the isolated R6/R7 source work is accepted or committed.

## 2026-11-11: R5b fourth gate findings and isolated repairs (runtime pending)

- Windows Full r4 finished against frozen tree `7b5632a55bcee64f56b1ee0f2151fb17c4a53cf6`. Debug has one project-edit sharing violation, Release has one `DiffPerf.CapScale` fixture failure, ASan configuration failed in libsodium, and the J3 corpus journey completed its functional checks but recorded one 294 ms GUI stall against the unchanged 250 ms limit. The initial status claim that Debug passed was incorrect. Final results: Debug 3,814/3,843 (28 skipped, one disabled); Release 3,882/3,908 (25 skipped, two disabled); ASan configure failed; fuzz 16/16; corpus 28/31 with no skips. Format, frost-lint, licences, feature metadata and source/test ratchet passed. There is no overall passing verdict.
- Final checks exposed two further blockers: full clang-tidy found 802 findings across 344 files (1,000 TUs, 583.5 s), and Debug freeze symbolization had the marker in the top three frames for only 10/27 samples. Release self-checks passed 15/15; Debug passed 14/15. The earlier public claim that both configurations' self-checks passed was incorrect. Matching-PDB Debug stacks are retained in ignored `build/r5b-debug-freeze-r4-full-stacks.txt`; Debug STL atomic helper depth is under investigation. Static findings and the freeze case need fixes and independent review without weakening checks.
- Fuzzing passed 16/16 with zero skips. The real full-engine index completed 1,289 translation units in 663,882 ms against 720,000 ms, writing 3,742 shards; peak clangd RSS was 3,331.8 MiB against 4,096 MiB, combined 3,345.3 MiB. These are results for the frozen pre-repair tree, not acceptance of the new changes.
- Later corpus results found two more failures: CPP6 navigation recorded peak RSS of 6,003,642,368 bytes against the 4,294,967,296-byte cap (1,177.73 s test wall time), and the inspection corpus returned clang-tidy exit 1 with `Error: no checks enabled.` The governor now includes its configured RSS cap and known host availability in startup worker admission, with a 1 GiB shared reserve and the existing 512 MiB per-worker estimate. The default 4 GiB cap admits six workers instead of eight. Astra approved the arithmetic, boundary regressions and accurate ADR limitations; actual peak memory and timing remain unverified, and this does not throttle an already running process.
- Read-only queries of the pinned clang-tidy from the corpus module confirmed its default `clang-diagnostic-*` configuration enables no checks. The inspection corpus now explicitly enables the supported `modernize-use-nullptr` and `modernize-use-using` rules while retaining project configuration, the equivalent real CLI oracle and SARIF validation. Production defaults are unchanged. Astra approved the source and preserved oracle assertions; execution is pending.
- Repairs are isolated in `E:/dev/FrostIDE-r5fix`, branch `codex/r5-gate-fixes`, with the frozen R5 tree staged as its baseline and repairs unstaged. No commits were created. Preserve the original verification tree until its run finishes, then integrate this exact delta and rerun the required gates.
- `DiffPerf.CapScale` generated 2^21 lines and about 83 MB per side but constructed them through the normal 64 MiB admission default. The fixture now explicitly admits its actual per-side byte size, retains the default line limit, and fatally checks construction and line counts. Original bytes, ten edit positions, all sizes, all Q4 work caps and every exactness/degradation/apply oracle remain. Product defaults and shared helpers are unchanged. Astra independently approved the source.
- Project-edit admission previously allowed owned MSBuild/project-host and clangd fallback readers to overlap exclusive definition-file writes. It now reserves first, prevents new reader launches, asynchronously joins active and retired readers, revalidates admission and starts the transaction; safe completion resumes evaluation, while unresolved recovery retains its reservation. A deterministic real restrictive-handle regression covers a single worker, cancellation-before-join, GUI responsiveness, deferred real evaluation, trust revoke/regrant and shutdown. The original failure log does not identify the blocking PID. Astra approved the production and corrected regression sources; they have not run.
- The libsodium make-port compiler driver received three literal quoted direct-linker ASan options from Autoconf. The overlay removes only the exact detected-compiler-derived block for its ASan dynamic-CRT driver path, preserving sanitizer compiler flags, pins and unrelated options and refusing unexpected formatting. Astra approved the diff and seven standalone CMake contract probes. No dependency configure/build has yet verified the repair.
- Matching-PDB freeze samples place J3's stall in Lua inspection completion, repeated diagnostic copies, row construction and Problems-model vector growth. The repair removes implicit optional/vector copies, reserves capacity and moves owned rows/strings while preserving snapshot APIs and diagnostic fidelity. Astra approved the source and row-fidelity regression. Bulk publication remains GUI work; the actual J3 freeze gate must establish timing. Evidence remains in ignored `build/r5b-j3-r4-{triage.json,full-stacks.txt}` and the build's journey-evidence directory.
- Next: integrate the six reviewed repairs and run focused tests while isolated source work fixes the additional static-analysis and freeze findings. Independent reruns and stable-tree Windows/WSL Full, corpus/journey and extended parser-fuzz acceptance remain required. R6 and R7 remain unbuilt and unaccepted source work in their isolated worktrees. No test, timing budget, skip policy or pinned tool requirement was weakened.

## 2026-11-11: R5b Release fixture diagnosis and interrupted third gate

- Full r3 passed Debug: 3,815/3,843, with 28 reported environment skips and one disabled test. Release built successfully; its earlier script-suite, static-initializer and sampler-stress failures passed. The run was stopped during Release after new failures, so it has no overall passing verdict and no ASan, fuzz, corpus or WSL acceptance.
- The real gutter-debug acceptance stopped at a verified breakpoint but selected an optimized inline Google Test frame instead of the fixture declaration. A standalone pinned lldb-dap probe confirmed the exact source request and breakpoint hit: the top two frames are Google Test comparison helpers, followed by the selected `Fixture_Passes_Test::TestBody` at fixture line 14. Evidence is in ignored `build/r5b-run10-probe-release.json` and `.log`. The repair gives only this debugger fixture the established debuggee flags in every configuration, retaining product Release optimization and every source/case assertion. Astra independently approved the diff and passed the unchanged test in Debug 1/1 (20.44 s) and Release 1/1 (12.13 s), zero skips; logs are `build/r5b-run10-astra-{debug,release}.log`. The fixed declaration breakpoint selects the generated test constructor at fixture line 14; this is not claimed as entry to the body. The standalone probe left no contained processes.
- `DiffPerf.MaxLinesBounded`, `DiffPerf.Pathological` and `SchedPerf.InteractiveDispatchP99UnderBackgroundSaturation` also exceeded their unchanged budgets. At the time, measured CPU use was 100%, with a separate export from the user's live engine tree consuming the host. That workload was not touched. With the host quieter, the unchanged tests passed 3/3 in 5.23 s, then Astra independently passed 3/3 in 9.08 s with zero skips. Astra measured scheduler p99 47.6 microseconds against 1,000, the large diff best 19.190 ms against 50, and every pathological best at or below 19.666 ms against 50. Evidence: `build/r5b-perf-quiet-r1.log` and `C:/FrostWork/builds/r5b-codex/astra-perf-trio{,-detail}.log`. These reruns support resource interference in the earlier failures; neither diff/scheduler code nor any budget was changed.
- The failed run's partial evidence is preserved in ignored `build/r5b-release-r3-interrupted.log` and `build/r5b-win-full-r3.log`. Only this task's verified process subtree was terminated. Next is the fourth stable-tree Windows Full gate (`build/r5b-win-full-r4.log`), followed by WSL Full, corpus/journeys and 600-second parser fuzz acceptance. R7 source-only work is isolated in new worktrees while R6 remains unbuilt; neither later round is accepted.

## 2026-11-11: R5b stable integration candidate for final gates

- **Pre-gate handoff.** R5b implementation and focused independent review are complete; the full Windows/WSL/corpus acceptance is still required. This entry records the stable candidate before those gates. Their final results belong in the acceptance commit's verified footer; no Full result is inferred from these targeted checks.
- **Release gate repairs.** The strict COFF initializer recognizer passed 14 fixtures and both existing archives, independently verified by Astra with additional unknown-relocation rejection probes. Debug and Release Winsock runtime checks both passed. The Windows script suite passed under the correct Windows PowerShell 5 environment (32.43 s, unchanged 120 s budget); both clangd cases passed serially with unchanged assertions/deadlines. PowerShell 7 module-path contamination explained the separate serial staging failures; the earlier broad-run timeout remains a contention observation, not a proven code defect.
- **Diagnostics race and acceptance.** Module metadata/unwind lifetimes are now pinned after resumption; bounded native unwinding rejects unowned metadata. Explicit allocation-free sample outcomes avoid heap work while a target remains suspended. Only transient image disappearance permits up to three fresh attempts, with a scheduling yield after all attempt resources are released. The earlier attempt's frames are discarded. Astra independently passed Debug 11/11 and Release 11/11, then 20/20 separate Release stress processes on the original churn workload: 4,682–4,976 valid captures of 5,000, 107–113 ms, zero failures/skips, unchanged requirement of more than 4,500 captures. Evidence: `C:/FrostWork/builds/r5b-codex/astra-sampler-yield/results.json`, its XML/log files, and `astra-diag-yield-{Debug,Release}.log`. These are targeted results, not a Full verdict.
- **Stable-tree commands.** The ignored `build/r5b-check.ps1` driver invokes official Windows `-Full -Tidy -Corpus -WindowsOnly` with six build jobs and four test jobs, clearing the global Qt platform override. The next driver log is `build/r5b-win-full-r3.log`. Follow with official WSL `--full --tidy --corpus`, then the four required parser targets at 600 seconds. Heavy phases stay serialized; R6 sources stay in their isolated worktrees until R5 acceptance. No test threshold, timeout or mandatory tool requirement has been waived.

## 2026-11-10: R5b verification follow-up and parallel R6 sources (in progress)

- **R5 is not complete.** The second Windows Full attempt passed Debug (3,806 passed, 29 skipped, one disabled) and built all 1,537 Release targets. Release reported failures in `tools.windows_scripts`, `io_no_static_init`, `WorkbenchClangd.ReadinessFollowsCompileCommandsAndIndexing`, `WorkbenchClangdSpawn.APresetSwitchRestartsClangdOnceAndSwitchingBackLoadsThatConfigurationsShards`, and `ThreadSampler.NeverDeadlocksUnderHeapAndLoaderChurn` before the run was deliberately stopped. Its partial output is preserved in ignored `build/r5b-release-r2-interrupted.log`; the driver log is `build/r5b-win-full-r2.log`. Release has no passing overall verdict. ASan, fuzz, corpus and WSL remain pending.
- **Fixes and diagnosis.** The Release initializer checker mistakes optimized Asio lowering/data relocations for unapproved calls. Sol is adding a strict pattern/guard check with negative mutation coverage; Astra reviews it, with no general Winsock/atexit exemption. Four other failures are being rerun serially in `build/r5b-release-failures-r3.log`; the sampler passed once but its earlier access violation is still under investigation. No timeout or assertion has been weakened. The host was measured at 100% CPU while another test tree outside this task was running; that observation is not a substitute for diagnosing failures.
- **User-authorized R6 overlap.** Implementations are isolated in `E:/dev/FrostIDE-r6` (`codex/r6-integration`) and `E:/dev/FrostEngine-r6` (`codex/r6-contract`). Sol workers have authored the session, authentication, heartbeat, policy, UI, editor/player launch and acceptance sources. Astra's engine static review is clear after fixes; app lifecycle and native DAP integration remain under review. No R6 build, runtime test, commit, push or corpus repin is accepted. See that IDE worktree's progress entry and ADR 0087. Preserve the R5 verification tree and pinned corpus while R6 work continues; integrate verified R5b before the R6 combined gate.

## 2026-11-10: R5b Gemini recovery (work in progress; under verification)

- **Recovered state.** R5a remains the last integrated milestone slice (`36ccb3d`, `R5a: integrate FND-12b, CLANG-0, FND-14, FND-18, CPP-4, FND-16, FND-11`). The original R5b drafts are preserved in `.claude/worktrees/r5-ux-4-cpp-9`, `.claude/worktrees/r5-cpp-6`, `.claude/worktrees/r5-cpp-10-ref-3-11`, and `.claude/worktrees/r5-run-10`. They are uncommitted drafts on the R5a base; no draft is claimed complete or merged. Do not reset, clean, or overwrite these worktrees. The worktrees share R5a as their base; record exact ownership and branch state before any integration.
- **Recovered evidence.** Gemini session `C:/Users/admin/.gemini/antigravity-cli/brain/206e0899-a084-4eff-aab7-9eba5a1d8b42` contains CPP-6 test output at `.system_generated/steps/176/output.txt` (57 passed, 4 failed) and a later edit at `steps/190/output.txt`; the later edit is not evidence that the failures were fixed. Session `.../brain/e6f3e0b5-44fe-4ef2-b51a-6a1624e37949` contains UX worktree edits at steps 182–183. Session `.../brain/e32eb1c7-a20f-426b-bf1e-f9038baed40e` contains CPP-10/REF work and build/clang-tidy exploration; its captured FrostEngine compile database reports an invalid PCH and an unused compiler argument, so inspection acceptance remains unverified. Session `.../brain/220bce8f-b721-43be-a9c9-e83a4a390712` contains RUN-10 worktree searches and test-source references, not a verified acceptance result. `C:/Users/admin/.gemini/antigravity-cli/log/cli-20261110_063304.log` records Gemini quota exhaustion and executor exits around 21:17–21:18. These artifacts are historical evidence only; inspect current worktree contents before relying on a session output.
- **R5b status.** The recovered source is uncommitted on `r5b/codex-resume`, based on R5a. UX-4/CPP-9, CPP-6, CPP-10/REF-3/REF-11, and RUN-10 remain **under verification**. The original worktrees remain untouched. Builds use `C:/FrostWork/builds/r5b-codex`; the pinned corpus is `D:/FrostWork/corpora/frostengine-12b8c6de4c38`, never the user's live project. One heavy build runs at a time. Fresh GPT-6.1 Sol workers implement fixes; independent GPT-6 Astra reviewers inspect the diff and re-run targeted tests, as requested by the user in the desktop-app continuation.
- **Evidence so far (not an exit gate).** The combined Debug build is green (`build/r5b-build-r9.log`). Independent Astra language checks passed 23/23 with zero skips, including real quick fixes/tweaks and compilation, inspection path regressions, clang-tidy, official SARIF validation, and Code Vision (`C:/FrostWork/builds/r5b-codex/win-clangcl/r5b-astra2-lang.log`). The UI/run/app reviewer independently passed 83 unique targeted tests after fixing the two failures, including real selected Google Test run/debug, trust revocation, combined exact filters, inline geometry, and interrupted doctest reports (`C:/FrostWork/builds/r5b-codex/astra-final-regressions.log` records the final reruns). Earlier SARIF validator Python checks passed 6/6. These focused results do not replace the combined Windows/WSL and corpus gates below.
- **First broad Windows attempt.** Debug completed with 3,802 passed, four failed, 29 skipped, and one disabled test. Three launcher failures were caused by the local wrapper globally forcing `QT_QPA_PLATFORM=offscreen`; clearing that override restored the native launcher test environment, and Astra independently passed all three. The other failure was the explicit suite-tag registry missing the new suites; exact mappings were added without changing its kind, tag, or scheduling-lock assertions. Its three metadata checks passed. The Full attempt was stopped before completing Release; sanitizer, corpus, and WSL evidence from that attempt is not claimed. Environment skips are listed in `build/r5b-win-full.log`, and the skip checker reported none for a missing pinned tool. A fresh combined run is required.
- **D32 harm register: invented usage classifications (owner CPP-6).** Removed the draft `Navigation.ClassifyUsageDistinguishesReadWriteCallAndDeclaration` test and the classifier assertions in `Navigation.FindUsagesGroupsClassifiesAndFlattensLocationsFromLspReferences`. They asserted lexical guesses, not clangd results. The replacement contract retains every real reference and exact range/line context with an unclassified Reference label. `Navigation.*` tests and `cpp6_navigation_corpus_test.cpp` compare real LSP responses; corpus verification is still pending. This replacement follows PLAN D32 and ADR 0078 decision 6; no other test expectation is waived.
- **Next and required gates.** Finish the build fixes and independent targeted re-runs, then run one coordinated final Windows and WSL gate on the stable tree. Claude's R3 workflow used Quick plus Corpus and WSL TSan; R5 additionally requires Full (ADR 0078), the parser fuzz duration, real-tool corpus/journey evidence, and orchestrator-run UAT-1 before exit. Do not claim R5 complete, merge, or mark matrix rows complete until that evidence exists. The headless `frost inspect` matrix row remains in progress for CPP-11. No history rewrite is authorized by this recovery note.
- **Review follow-ups.** Code Vision counts refresh on file attach/edit; background-index completion or another translation unit changing does not yet trigger a refresh. Counts are real server responses, but may remain stale until the current file refreshes. Inspect Code normally receives absolute clang-tidy paths; unresolved relative findings need a future location-policy review. These limitations must not be described as implemented freshness or path-resolution guarantees.
## 2026-11-11: R6 retained acceptance migration (runtime unverified)

- Source review found two R0 app cases still assumed the superseded one-shot engine helper. Their R6 versions now use an explicitly labelled authenticated persistent-session peer while retaining the actual pinned LuaLS, pre-trust zero-authentication/wire/launch checks, unsaved immutable validation buffer, unchanged disk/dirty state, push-only engine state and exact child launch accounting. `R0Engine.EngineHelpersRunBesideARunningLuaLsForTheSameFrostProjFolder` is replaced by `R0Engine.PersistentSessionPeerRunsBesideARunningLuaLsForTheSameFrostProjFolder`; the trust case keeps its name. This records the obsolete protocol assertions removed under the D32 rule, not a new runtime pass.
- Astra reviewed both R6 and R7 variants. R6 keeps its synchronous Play contract; the separately migrated R7 version requires pending-operation receipt and matching committed push. Preserve this unstaged R6 change when integrating the earlier staged R6 snapshot into R7. No build or test ran; R5 remains the active acceptance gate.

## 2026-11-11: R6 source integration and final static review (runtime unverified)

- App integration, editor/player adapters, cancellation, native DAP target binding and regression sources are authored. CMake now registers the new libraries' sources, native DAP tests, real-loopback app session target, three mandatory real-engine corpus targets and the Debug-only `j4_engine_session` journey. Real sockets are labelled integration; filesystem discovery and protocol doubles remain unit tests.
- Astra's engine static review is clear after command-line migration and independent auth-oracle deadline fixes. The actual OS `server.info.processId` delta was also reviewed. The IDE session, IO cancellation, diagnostic provenance, app lifecycle/native DAP and test migration source reviews are clear. The final real-engine app discovery refusal regression (`RealEngineRefusesDiscoveryForAnotherProject`) also passed focused independent source review. No static review is reported as runtime acceptance.
- Mandatory real corpus sources now cover exact old unsaved-buffer validation and result/log navigation behaviors, actual toolbar Step, owned player Run/Stop, explicit replacement pairing after full restart with a same-project distractor, and external-process survival after IDE shutdown. Socket-peer tests are named accurately and do not stand in for real engine/process evidence. External full restart requires Refresh/select/Pair; automatic reconnect never adopts an arbitrary new instance.
- Local source checks: engine SourceLint passed 2,543 files; IDE frost-lint passed 3,072 files with zero violations; diff checks passed. The narrow EngineDiagnostic parser registration and Problems conversion allowance retain authenticated event provenance. These checks precede any R6 compilation.
- R5 remains the active verification round. Its static-initializer checker and diagnostics module-unload race fixes passed independent targeted verification. Full r3 passed Debug and its Release script suite, initializer check and original sampler stress case. The run was stopped after a Release debugger-fixture failure and three performance-budget failures during an unrelated live-engine workload's measured CPU saturation. The fixture-only repair passed independent Debug/Release reruns; quiet performance reruns and the combined gate remain required. There is no complete Full verdict. R6 has not been built, runtime-tested, committed, pushed or repinned. Engine build output is prepared at `C:/FrostWork/builds/r6-engine` through the worktree's `build` junction; no build ran.
- R6 metadata preflight compared 21 changed/new gtest sources across 15 targets against the staged R5 exact suite registry; no additional registrations were needed. The new app real-engine discovery refusal case brings that corpus source to 11 cases. Only source/format checks ran.
- Read-only R7 preparation found concrete prerequisites: real engine Lua debugger acceptance must replace the historical loopback-double failure baseline as completion evidence; multi-session breakpoint verification must be scoped per debugger; the ADR 0081 Natvis/DbgEng prerequisite needs an explicit implementation decision; cross-language rename preview must remain read-only until R8's transactional apply. R7 implementation has not begun.

## 2026-11-10: R6 parallel implementation (unverified)

- **Authorization and isolation.** The user explicitly authorized implementing R6 while R5 is still being verified. IDE work is isolated in `E:/dev/FrostIDE-r6` on `codex/r6-integration`, initially based on R5a `36ccb3d`; the verified R5b changes must be integrated before R6 verification. Engine work is isolated in `E:/dev/FrostEngine-r6` on `codex/r6-contract`, based on pinned engine `12b8c6de4c3805a9d1e84b86ddbb70b6999bb2dc`. The R5 verification tree and pinned corpus are unchanged by this implementation work. No R6 commits, pushes, corpus repins, builds or runtime tests have been accepted.
- **Worker model and ownership.** GPT-6.1 Sol workers own separate concerns: AutomationServer protocol/authentication; Windows/Posix transport and Python clients; editor state/discovery and schema policy metadata; persistent IDE EngineSession; command policy; project content/view; toolbar/console/Problems; run configurations; app integration; and mandatory real-engine acceptance. Independent GPT-6 Astra agents review engine protocol/transport and IDE integration. Root coordinates CMake and serialized heavy verification.
- **Implemented source, awaiting execution.** Persistent session and mutual HMAC v2, network-thread heartbeat, per-instance discovery and actual state/log/diagnostic events, explicit schema command opt-in policy, project-content/view, toolbar/console/Problems components, typed editor/player run configurations, and regression/acceptance sources are present. App integration, player automation and cancellation wiring are still being completed. Static review is not runtime acceptance.
- **Authentication decisions.** V2 is the secure default; legacy bearer authentication requires explicit compatibility opt-in and is never an automatic fallback. Server and client proofs bind role, project, instance, generation and challenge nonces. Production clients must migrate together, including `frostctl`, screenshot tooling and the IDE helper. The separate Lua DAP token protocol is outside this R6 migration. Protected startup/discovery credential delivery is kept private and must never reach ordinary logs, console output or evidence.
- **Truth constraints.** Engine state comes from authenticated push events, not polling or local button clicks. Native debugger state cannot be inferred from an unresponsive main thread. `.frostproj` format 1 does not declare project modules; the view states that limitation rather than substituting API namespaces. Scene assets come from actual `assets.list` Scene entries; `scene.list` alone lists only open scenes.
- **Verification next.** Finish app/player integration and static reviews, then wait for the R5 heavy gate to finish. Verify the engine on Windows and WSL with its mandatory warning-free/test/format gates, review and land it, then repin isolated corpora. Merge the verified R5b IDE predecessor, build and independently re-run targeted R6 tests, then run combined Windows/WSL and mandatory corpus/journey acceptance. Missing tools or engines fail the R6 corpus tests; optional legacy fixture skips do not establish acceptance.
- **Status.** R6 is in progress. No runtime pass count, milestone exit, complete feature-matrix status or verification footer is claimed.

## 2026-11-10: R5a integration (God-file split II, shared LLVM /MT engine, parser fuzzing, ResourceGovernor, indexing at scale, IHttpClient and SafeUpdater)

- **What changed for you.**
  - **God-file split II (`FND-12b`)**: split the 5 remaining oversized implementation files by concern (`src/ui/workbench/src/workbench.cpp` -> 5 `.cpp` files + `workbench_internal.hpp`; `src/debug/src/debug_session.cpp` -> 4 `.cpp` files + `debug_session_internal.hpp`; `src/build/src/cmake_service.cpp` -> 3 `.cpp` files + `cmake_service_internal.hpp`; `src/ui/editor/src/editor_view.cpp` -> 2 `.cpp` files + `editor_view_internal.hpp`; `src/ui/debug/src/debug_controller.cpp` -> 2 `.cpp` files + `debug_controller_internal.hpp`), each at most 772 lines, with zero behavior change and no public API renames.
  - **Shared LLVM 23.1.4 `/MT` engine (`CLANG-0`, ADR 0083)**: built the Qt-free `frost-clang` executable (`src/clang/`) linked against the pinned `/MT` LLVM 23.1.4 static archives (`clangdMain`, `clangDaemon`, `clangDaemonTweaks`, `clangdSupport`, `clangTooling`, `clangASTMatchers`, `clangRewrite`). In LSP mode, `FrostFeatureModule` registers into `clang::clangd::FeatureModuleRegistry`, advertises `frostClangFeatureModule` in `initialize` capabilities, and answers custom JSON-RPC requests (`frost/clangInfo`, `frost/spikePing`) over stdio. In LibTooling mode (`--rewrite-symbol`), it uses `ClangTool`, `MatchFinder`, and `clang::Rewriter` to AST-rewrite symbols in C++ files while preserving comments and string literals, verified on both platforms in `clang_spike_tests`.
  - **Hardening legs (`FND-14`)**: added the `x64-windows-clangcl-fuzz` `/MT` triplet (`triplets/x64-windows-clangcl-fuzz.cmake`), fuzzer + ASan-instrumented `yyjson` and `pugixml` targets in `cmake/FrostFuzz.cmake`, and 4 new parser fuzz targets (`json_parser`, `sln_parser`, `presets_parser`, `natvis_parser`) with seed corpora under `tests/fuzz/corpus/`, verified in `win-clangcl-fuzz` (`16/16` libFuzzer + ASan runs) and `win-clangcl-asan`.
  - **`ResourceGovernor` (`FND-18`) and indexing at scale (`CPP-4`, ADR 0084)**: `frost::sched::ResourceGovernor` probes host CPU cores, physical/swap RAM, and child process RSS (`GetProcessMemoryInfo` / `GlobalMemoryStatusEx` on Windows; `/proc/meminfo` and `/proc/[pid]/status` on Linux), governs `clangd -j`, `--background-index-priority=background`, and `--pch-storage=disk`, coordinates exclusive heavy legs (`Build`, `BackgroundIndex`, `Inspection`) with an in-process mutex and cross-process file lock, and tracks high-water-mark RSS against configurable caps (`4,096 MiB` `clangd` cap, `8,192 MiB` combined cap). `ClangdService` and `Workbench` track `backgroundIndexProgress`, `.idx` shard counts, and peak RSS. A full cold background index of all `1,289` first-party FrostEngine translation units alongside a concurrent `cmake --build` under the build lock completed in `594,435 ms` (`<= 720,000 ms` ADR 0084 budget), writing `3,742` `.idx` shards with `3,333.2 MiB` peak `clangd` RSS (`< 4,096.0 MiB` cap) and `3,346.6 MiB` combined peak RSS (`< 8,192.0 MiB` cap).
  - **`IHttpClient`, network policy and consent (`FND-16`, ADR 0085)**: added Qt-free `frost::update::IHttpClient` backed by native WinHTTP on Windows (`http_client_win.cpp`) and `CURL::libcurl` on Linux (`http_client_curl.cpp`), `NetworkPolicy` (offline by default: `isOffline() == true`), and `PolicyGatedHttpClient` gating the first outbound request in a session behind `ConsentPromptCallback` and refusing requests with `0` transport calls when offline or unconsented.
  - **Safe updater with rollback (`FND-11`, ADR 0085)**: added `frost::update::SafeUpdater` (`safe_updater.cpp`) and wired asynchronous off-GUI-thread update checks, downloads, and installation into `workbench_update.cpp`, `update_check.cpp`, and `update_download.cpp`. `SafeUpdater` verifies payload SHA-256 and size, backs up `installDir` to `backupDir`, runs `--selftest` (`QT_QPA_PLATFORM=offscreen`) via `IProcessLauncher`, and on any health-check failure automatically rolls back `installDir` to the previous version and verifies that the previous version starts cleanly.
- **Merged into `r5a/integration`**:
  - `r5/fnd-12b` (`dbb0e6a`: `FND-12b`),
  - `r5/clang-0-fnd-14` (`25c14df`: `CLANG-0`, `FND-14`),
  - `r5/fnd-18-cpp-4` (`c395733`: `FND-18`, `CPP-4`),
  - `r5/fnd-16-11` (`c4e42f9`: `FND-16`, `FND-11`).
- **Exit criteria (R5a subset of R5):**
  - Full background index of the pinned FrostEngine clone finishes within the baseline recorded in the `CPP-4` ADR (`ADR 0084`), with peak `clangd` RSS under the governor cap, while a `cmake` build runs under the build lock: **met** (`ClangdIndexCorpus.FullBackgroundIndexUnderGovernorAndConcurrentBuildStaysWithinBaseline`, `ResourceGovernorTest.*`).
  - `CLANG-0`: a `FeatureModule` linked into `clangd` built against the `/MT` LLVM 23.1.4 SDK answers a custom request, and a LibTooling tool rewrites a fixture: **met** (`ClangSpike.*` in `clang_spike_tests`).
  - `FND-14`: the ASan (`clang-cl`) unit-test leg is green and parser fuzzing (`json`, `sln`, `presets`, `natvis`) finds no crash: **met** (`fuzz.*` and `fuzz_replay.*`).
  - `FND-16` / `FND-11`: the no-network test passes with networking off, the consent prompt gates the first request, an update installs, and a failed health check rolls back to the previous version and that version starts: **met** (`HttpClientTest.*`, `SafeUpdaterTest.*`, `WorkbenchUpdate*`).
- **Next:** complete `R5b` (`UX-4`, `CPP-9`, `CPP-6`, `CPP-10`, `REF-3`, `REF-11`, `RUN-10`) to close Milestone R5.

## 2026-11-10: R4b integration (FrostEngine Contract v2 A, engine-aware Lua, Lua DAP conformance and j3_frostengine_lua)

- **What changed for you.**
  - **Exact 64-bit handles and the `frost::engine` layer (`FEC-1`, `FER-1a`)**: `frost::engine::EngineHandle` and
    the Qt-free `frost::engine` library preserve full 64-bit entity/asset handles above $2^{53}$ across JSON
    serialization (`json.cpp` stores exact `int64_t` and `uint64_t` values without `double` conversion). On the
    engine side (`12b8c6de4c3805a9d1e84b86ddbb70b6999bb2dc`), `FrostEditor schema.export` exports Contract v2
    component types, fields, Lua API entries, `ComponentName` aliases, cost tags and `std::source_location` C++
    binding locations, validated by `frost::engine::parseSchemaDocument` and `SourceResolver`.
  - **Engine-aware Lua (`FEC-10b`)**: `EngineLuaHostProvider` implements `ILuaHostProvider` (`LUA-13`), warming and
    caching `FrostEditor schema.export` off the GUI thread (`prepareLuaPlanTask` on `sched::Lane::Background`),
    generating `frost_schema.lua` EmmyLua/LuaLS `@meta` stubs under the per-user state directory (never inside the
    workspace), and writing a merged `--configpath` override when `.luarc.json` is present in the workspace so
    `workspace.library` includes the generated stubs alongside the project's `.luarc.json`. `Go to C++ Binding`
    (`navigate.cppBinding` / `Workbench::gotoCppBinding`) resolves the Lua symbol at the caret against
    `schema.export` and opens the exact C++ `file:line` from `source_location`.
  - **Lua DAP conformance suite (`LUA-11a`)**: `tests/debug/lua_dap_conformance_test.cpp` runs 30 deterministic
    scenarios across 11 categories against the current FrostEngine Lua debug endpoint (`luaDebugAdapterFactory`)
    with zero skipped cases and verifies the live pass/fail outcomes (`10` passing, `20` failing baseline) and the
    pinned `corpora.lock.json` SHA against `tests/debug/lua_dap_conformance_baseline.json` ahead of `FER-8`/`FER-9`.
  - **`j3_frostengine_lua` automated journey (`FND-7c`)**: `tests/journeys/j3_frostengine_lua.py` drives the real
    Debug `frost` binary over the automation endpoint against the pinned FrostEngine corpus (`12b8c6de4c38`),
    verifying component completion (`Transform` and `Rigidbody2D`) against the live `FrostEditor schema.export`
    oracle, `Go to Definition` into the generated `frost_schema.lua` stub, `Go to C++ Binding` into
    `PhysicsScriptModule.cpp` at the `source_location` line, live module creation (`require`) and runtime version
    `didChangeConfiguration` without a LuaLS restart, `Inspect Code` (`lua.inspect`, run off the GUI thread) against
    the `lua-language-server --check` oracle, and zero UI stalls over 250 ms (`FND-9b`).
- **Merged into `r4b/integration`**:
  - `r4/fec-1-fer-1a` (`a5d3bb6`: `FEC-1`, `FER-1a`),
  - `r4/fec-10b` (`c116358`: `FEC-10b`),
  - `r4/lua-11a` (`ea31afc`: `LUA-11a`),
  - `FND-7c` (`tests/journeys/j3_frostengine_lua.py` and async Lua warmup/inspect on `r4b/integration`).
- **Exit criteria (R4b subset, completing all of Milestone R4 with R4a and R4c):**
  - `j3_frostengine_lua` on the pinned clone: engine-API completion items for a component equal the entries
    `schema.export` lists for it; Go to Definition on an engine call opens the generated stub, and Go to C++ Binding
    opens the `file:line` from `source_location`: **met** (`journeys.j3_frostengine_lua`,
    `CorpusEngineContract.LuaCompletionAndNavigationMatchSchemaExportOnPinnedClone`,
    `WorkbenchLua.SchemaExportMetaStubsCompleteAndNavigateToStubAndCppBinding`).
  - `FEC-1`: a FrostEngine handle above $2^{53}$ survives the IDE<->engine round trip: **met**
    (`CorpusEngineContract.EntityIdsAbove2To53RoundTripExactlyThroughTheEngine`, `EngineHandle.*`).
  - `LUA-11a` conformance suite runs against the existing engine Lua endpoint and records a baseline list of
    failures, with no skipped cases: **met** (`LuaDapConformance.*` in `lua_dap_conformance_tests`).
- **Next:** start Milestone R5 (`CLANG-0`, `FND-12b`, `FND-18`, `CPP-4`, `CPP-6`, `UX-4`, `CPP-9`, `CPP-10`,
  `RUN-10`, `REF-3`, `REF-11`, `FND-11`, `FND-16`, `FND-14`).

## 2026-11-10: R4c integration (C++ stock clangd sweep, format on save and editor essentials)

- **What changed for you.**
  - **C++ stock clangd feature sweep (`CPP-5`)**: `LspClient` and `EditorInsightBinding` request LSP 3.17 document
    links (`textDocument/documentLink`), folding ranges (`textDocument/foldingRange`) and clangd's AST tree
    (`textDocument/ast`, bounded at `kMaxAstDepth = 256` with a `(deeper nodes omitted)` truncation indicator).
    `EditorView` underlines document links, shows their target in the tooltip, opens them on `Ctrl+click` without
    firing ordinary go-to-declaration, and merges language-server folding ranges into `foldCandidates()` for the
    active document version. `LanguageController::showAst` (`code.showAst` / `Show AST (clangd)`) opens `AstViewPopup`
    and selects a node's source range on activation.
  - **Formatting and actions on save (`REF-12`)**: `editor.formatOnSave` and `editor.optimizeImportsOnSave` (both
    `false` by default, configurable per project) run `formatEditsForSave` and `includeCleanerEditsForSave` before
    saving C/C++ buffers, applying edits as single undo steps or notifying why an action was skipped (server not
    running, version not yet diagnosed, or timeout) without blocking the save.
  - **Editor essentials and the 52 unregistered keymap actions (`UX-3`)**:
    - Pure editor commands (`frost::text::editor::essentials`) and `EditorView` integration (`editor_view_essentials.cpp`):
      Split Line, Start New Line Before, Toggle Overwrite mode, Paste Without Formatting, Paste from History (ring of
      recent clipboard entries), Find Word at Caret, Move to Page Top / Page Bottom (with and without selection),
      Jump to Matching Brace, Move to Code Block Start / End (with and without selection), Move Statement Up / Down
      over real tree-sitter syntax nodes, and Auto-Indent Lines.
    - All remaining unregistered keymap actions across `default`, `visual-studio`, `visual-studio-2022` and
      `resharper` are now registered (`kKnownGaps` reduced to `0` with `static_assert(kKnownGaps.empty())`),
      including numbered bookmarks (`bookmarks.toggle1..9`, `bookmarks.goto1..9`, `bookmarks.toggleMnemonic`,
      `window.bookmarks`), `navigate.selectIn`, `window.maximizeToolWindow`, `build.project`, `code.reformatFile`,
      `run.runContext`, `run.debugContext`, `debug.viewBreakpoints`, `vcs.quickPopup`, `window.git`, and
      `tools.runAnything`. Future-epic actions (`code.smartCompletion` -> `CPP-14`, `refactor.copy` -> `REF-8`,
      `debug.smartStepInto` -> `DBG-3`, `agent.atMention` -> `UX-17`) are registered and explicitly disabled naming
      their owning epics per ADR 0078.
- **Merged into `r4c/integration`**:
  - `r4/cpp-5-ref-12` (`a0ce925`: `CPP-5`, `REF-12`),
  - `r4/ux-3` (`b5dcb9a`: `UX-3`).
- **Exit criteria (R4c subset of R4):**
  - C++ format on save equals the `clang-format` CLI output on 5 FrostEngine files: **met**
    (`CorpusCppEditor.FormatOnSaveEqualsTheClangFormatCliOnFiveEngineFiles`,
    `ClangdE2E.FormattingAndTheSaveActionsEqualTheClangFormatCliAndRemoveTheUnusedInclude`,
    `WorkbenchClangd.CppEditorFormatOnSaveIsOffByDefaultAndWhenOnEqualsTheClangFormatCli`).
  - clangd semantic tokens, inlay hints, signature help, document links, folding ranges and AST work in the clone:
    **met** (`CorpusCppEditor.SemanticTokensInlayHintsSignatureHelpLinksFoldsAndAstMatchClangdOnTheClone`,
    `ClangdE2E.LinksFoldingAstInlayHintsAndSignatureHelpMatchClangdsAnswers`,
    `WorkbenchClangd.CppEditorLinksFoldsInlayHintsAndTheAstViewComeFromClangd`).
  - The keymap coverage test shows every bound action registered (`0` unregistered actions across all 4 shipped
    keymaps): **met** (`KeymapCoverageTest.*` in `tests/input/keymap_coverage_test.cpp`).
- **Follow-ups** (owning epic):
  - `CPP-5`: `EditorView::reloadFromDocument()` clamps existing insight ranges when reloading the underlying
    document; `m_documentLinks` could similarly be clamped or cleared there for completeness (`m_languageFolds` is
    already gated by `m_languageFoldsVersion`).
  - `UX-3`: `ToolWindowManager::maximizeActive` and `LanguageController::reformatFile` are wired over tested
    primitives (`setSize` and `requestFormatting` with `std::nullopt` range); dedicated unit test cases for those
    two entry points can be added alongside future shell/formatting tests.
- **Next:** complete `R4b` (`FEC-1`, `FER-1a`, `FEC-10b`, `LUA-11a`, `FND-7c`) to close Milestone R4, then proceed
  to R5.

## 2026-11-10: R4a integration (Lua in the IDE and .fmeta-safe file operations)

- **What changed for you.**
  - **LuaLS workspace protocol (`LUA-3`)**: creating, renaming or deleting a `.lua` file notifies the running
    `lua-language-server` via `workspace/didChangeWatchedFiles` so newly added modules resolve in `require()`
    without restarting LuaLS. Changing Lua runtime or workspace settings sends `workspace/didChangeConfiguration`
    to the running server. Server-initiated `workspace/configuration`, `window/workDoneProgress/create`,
    `$/progress`, `workspace/semanticTokens/refresh`, `workspace/inlayHint/refresh` and `workspace/diagnostic/refresh`
    are handled end-to-end, and multi-root workspace folders update through `workspace/didChangeWorkspaceFolders`.
  - **Lua configuration, runtimes and `.luarc.json` (`LUA-4`)**: `frost::lang::readLuaRc` and `writeLuaRc` parse
    and update `.luarc.json` (preserving unrelated user keys on write), and `SettingsLuaPage` (`Settings >
    Languages > Lua`) configures Lua runtime version (`Lua 5.1`..`Lua 5.4`, `LuaJIT`), package path, library roots
    and globals.
  - **Lua host extension points (`LUA-13`)**: `ILuaHostProvider` and `LuaHostRegistry` allow host engines to
    contribute runtime versions, globals and library directories in deterministic provider order without coupling
    `LuaService` to any specific engine. `FrostEngineLuaProvider` implements the interface for FrostEngine.
  - **Lua code insight (`LUA-5`)**: hover, signature help, Find Usages (`textDocument/references`), Structure view
    (`textDocument/documentSymbol`) and inlay hints (`textDocument/inlayHint`) are routed through `LuaService` in
    `LanguageController` and `EditorInsightBinding` when a `.lua` file is active, verified against the real bundled
    LuaLS 3.19.1 oracle.
  - **Lua diagnostics and Inspect Code (`LUA-6`)**: `inspectLuaDirectory` and `Workbench::inspectLuaCode`
    (`code.inspectLua` / `Code > Inspect Lua Code...`) run `lua-language-server --check` via `IProcessLauncher`
    behind the workspace trust gate, parse the exported JSON check report, and publish findings into the Problems
    panel with clickable file/line navigation.
  - **Lua semantic tokens and formatting (`LUA-7`)**: LuaLS semantic tokens highlight `.lua` buffers without
    applying C++ `#if 0` inactive-region dimming (`markInactiveRegions = false` for Lua), and document/selection
    formatting (`textDocument/formatting`, `textDocument/rangeFormatting`) applies LuaLS edits to the buffer.
  - **`.fmeta`-safe file operations, phase A (`FEC-9a`)**: renaming, moving or deleting an asset inside a
    FrostEngine `Assets/` tree atomically plans and executes the matching `.fmeta` sidecar operation with rollback
    if the sidecar step fails, refuses standalone `.fmeta` rename/move in the Explorer, and runs the real
    `FrostEditor assets.find-references --project <root> --asset <rel>` CLI via `IProcessLauncher` to warn about
    every referencing asset.
- **Merged into `r4a/integration`**:
  - `r4/lua-3-4-13` (`4d38c34`: `LUA-3`, `LUA-4`, `LUA-13`),
  - `r4/lua-5-6-7` (`15b158c`: `LUA-5`, `LUA-6`, `LUA-7`),
  - `r4/fec-9a` (`9871b61`: `FEC-9a`).
- **Exit criteria (R4a subset of R4):**
  - Creating a new Lua module in the clone makes `require` resolve without a restart (`didChangeWatchedFiles`), and
    changing the runtime in settings re-sends `didChangeConfiguration`: **met**
    (`CorpusFrostEngine.ANewModuleInTheSampleResolvesWithoutARestartThroughTheHostApi`,
    `LuaServiceRealTest.WatchedFileCreationAndConfigurationUpdateReachRunningLuaLsWithoutRestart`).
  - Inspect Code on a scripts folder equals the `lua-language-server --check` output for that folder: **met**
    (`LuaServiceRealTest.InspectLuaDirectoryMatchesDirectLuaLsCheckOracle`,
    `WorkbenchLua.InspectLuaCodePublishesProblemsMatchingLuaLsCheckOracle`).
  - Renaming or moving a script with a `.fmeta` sibling moves the sibling, and the engine CLI `find-references`
    run warns about every referencing asset it reports: **met**
    (`CorpusFrostEngine.FmetaSafeRenameAndMovePreserveSidecarsAndWarnWithEveryOracleReference`,
    `FrostEngineAssetsTest.*`, `WorkbenchProjectEdit.FrostEngineAssetRenameMovesFmetaSidecarAndWarnsOnReferences`).
- **Follow-ups** (owning epic):
  - `LUA-3`: `LspClient` and `LuaService` support `workspace/didChangeWorkspaceFolders`, while a change in the set of
    multi-root workspace folders in `Workbench::refreshLuaConfiguration` restarts `LuaService` so nested project
    folders stay ordered before the checkout root in LuaLS.
  - `LUA-6` / `FND-9b`: `Workbench::inspectLuaCode` currently awaits `runToCompletion` for `lua-language-server --check`
    synchronously on the caller thread; moving the batch check onto a background task with progress reporting belongs
    with the async inspection runner in `R5` (`CPP-6`).
  - `FEC-9a` / `FEC-9b`: `FrostEditor assets.find-references` runs synchronously with a 30 s bound after an asset
    rename/move/delete, and copy/paste/duplicate do not auto-pair `.fmeta` sidecars (only rename, move and delete are
    in `FEC-9a` scope); `R14` (`FEC-9b`) upgrades asset move/rename to a background refactor preview that updates
    referencing scenes/prefabs.
  - `.gitignore`: changed `/build/` to `/build` so a Windows directory junction at `<worktree>/build` (which WSL
    sees as a mode `120000` symlink) is never staged by `verify_stamp.py tree`.
- **Next:** complete `R4c` (`CPP-5`, `REF-12`, `UX-3`) and `R4b` (`FEC-1`, `FER-1a`, `FEC-10b`, `LUA-11a`,
  `FND-7c`).

## 2026-11-09: R3 integration (DD-2: an MSVC solution as the daily driver; UAT-1 as j2_msvc)

- **What changed for you.** FrostIDE now opens a Visual Studio solution (.sln or .slnx) the way Visual
  Studio does: after you trust the folder, MSBuild itself evaluates every project, and the Solution Explorer
  shows exactly the files MSBuild sees, placed by the .filters files. clangd gets the same compiler flags
  MSBuild would pass (GetClCommandLines), so code insight follows the active configuration: switching
  Debug|x64 to Release|x64 restarts clangd and `#ifdef NDEBUG` blocks flip. The Configuration Manager edits
  project mappings with minimal changes to the .sln/.slnx. Add, remove and rename of files go through
  MSBuild's own project-editing API and SolutionPersistence, so the project file changes only on the edited
  lines. Build, Rebuild, Clean and Build > Compile (Ctrl+F7) run the real MSBuild.exe, and the error list is
  what MSBuild reported. The Debugging page of Project Properties saves Command, Arguments, Working Directory
  and Environment into the `.vcxproj.user` file (never the shared project). F5 builds the startup project and
  debugs it under lldb-dap; the C++ throw breakpoint can be limited to types (for example only
  `std::runtime_error`), and std::vector, std::string, std::map and the other STL containers show their
  elements. Run configurations gained before-launch tasks, compound and attach configurations. The Visual
  Studio 2022 and ReSharper keymaps are offered in Settings > Keymap (the launcher and the default keymap are
  unchanged). A malicious repository opened before trust runs nothing of its own.
- **Merged into `r3/integration`** with `--no-ff`: R2's final tree (`r2/integration` 34fdcd1, as the
  orchestrator asked, since `main` receives the same R2 merge later; one conflict, corpora.lock.json: R2's
  re-pinned engine without the Linux cacheVariables, plus R3's R2a entry), and in order:
  `r3/sln-4-5-7` (SLN-0, SLN-2, SLN-3, SLN-4, SLN-5, SLN-7), `r3/sln-6` (SLN-6), `r3/sln-9-11` (SLN-9, SLN-11), `r3/sln-14-run-5` (SLN-14, RUN-5),
  `r3/dbg-0-2b-4a` (DBG-0, DBG-2b, DBG-4a) and `r3/fnd-8-9b-ux-21` (FND-8, FND-9b, UX-21). The conflicts were
  registrations only (source lists in src/project, src/build, tests/build, two includes in the Project
  Properties dialog, the tag registry in tests/tools/test_verify_support.py) and keep both sides.
- **FND-7b, the j2_msvc journey** (`tests/journeys/j2_msvc.py`; `journeys.j2_msvc_synthetic`, label
  integration, and `journeys.j2_msvc_r2a`, label corpus). It drives the real Debug frost.exe through the
  automation endpoint and covers UAT-1's four steps (open, edit, build, debug) with oracles only:
  - open: the .slnx and then the .sln before trust (nothing evaluates, the root is untrusted), trust, and per
    project the Solution Explorer's files equal `MSBuild.exe -getItem` for the project configuration the
    solution maps Debug|x64 to (parsed from the .sln/.slnx itself);
  - clangd's database is the Debug|x64 GetClCommandLines one; Release|x64 and back restart it on theirs;
  - edit: a line typed in the editor and saved is on disk; Ctrl+F7's error list equals MSBuild's own
    errors-only and warnings-only file loggers for the same `-t:ClCompile -p:SelectedFiles=`; Undo restores
    the file byte for byte and the compile succeeds;
  - build: Rebuild's error list equals MSBuild's record of a Rebuild, Clean removes the program, Build makes it;
  - debug: Set as Startup Project, F5 builds and stops at the first breakpoint, the throw filter stops only at
    the std::runtime_error (not the std::logic_error thrown before it), the breakpoint on main's last line
    stops, Locals show the vector's, string's and map's elements (the map's pairs expanded as a click does),
    and the exit code equals the program's own when run alone;
  - every journey ends with "no UI stall over 250 ms" from its own freeze reports.

  On R2a (Notepad++) it runs open, trust, explorer, edit, Ctrl+F7, Undo and a Rebuild of Lexilla in a shallow
  scratch clone of the pin (the pinned clone is only read). Notepad++ does not link at the pin, so no debug.
  The endpoint gained `solution`, `solution.configuration/build/compile/startup`, `debug.state` (with the
  Breakpoints tab's rows and the console's tail), `debug.breakpoint/exception/continue/stop/locals/variables`,
  `editor.type/undo/save` and `run.debug` (ADR 0080's method list in automation_endpoint.cpp).
- **Integration fixes** (cross-slice; each with a test):
  - **F5 ran past every breakpoint after an incremental relink.** lldb 23.1.4 refuses a PDB whose size is not
    a whole number of MSF blocks, which link.exe leaves when it relinks a Debug program in place
    (LinkIncremental, on by default for Debug): lldb-dap says "Symbols not found." and the program runs to its
    end without a word. Found by j2_msvc (SLN-0's App.pdb: 1,677,312 bytes for 271 blocks of 4096; the same
    bytes padded to a block boundary read fine). FrostIDE does not change your link settings; the Debug console
    now says that the program's symbols could not be read, so its breakpoints cannot bind, and names the full
    link that avoids it. ADR 0081 item 8. Test: `DebugSessionTest.AProgramWithoutSymbolsIsNamedOnce`.
  - **The spawn log hashed each launched executable on the launching (often UI) thread at Debug-build
    speed**: starting lldb-dap froze the UI for 0.6 s. sha256Hex uses Windows' CNG SHA-256 on Windows (the
    portable FIPS 180-4 code stays for Linux and as the fallback). Test: the FIPS vectors in
    `SpawnLog.*` (spawn_log_test.cpp), now through CNG.
  - **The debugger forgot how a session ended**, so nothing could show the exit code once the session object
    was gone: `DebugController::lastOutcome()` keeps the outcome (exit code, error, build failed, stopped).
    Tests: `DebugUiTest.LastOutcomeKeepsTheExitCodeAfterTheSessionEnds`, `DebugUiTest.LastOutcomeRecordsAStoppedSession`.
  - The Visual Studio 2022 and ReSharper keymaps (UX-21) and Ctrl+F7 (SLN-9, a build-module default that neither
    keymap overrides) met for the first time: the keymap picker test expects `build.compileFile` on Ctrl+F7 in
    both (`Workbench.*Keymap*` in workbench_test.cpp).
  - The journeys' spawn-log reader retries the moment FrostIDE's atomic rewrite holds the file (a sharing
    violation failed a step on R2a).
  - **The Build output froze the UI during a burst of build output** (j2_run, after R2's re-pin rebuilt
    FrostEditor from scratch: stalls of 3.0 s and 0.95 s, all in BuildOutputPane's per-line insert and
    scroll, with one posted event per line). The pane now records each line in its log at once and gives
    the view every waiting line on the next event-loop turn in one edit block and one scroll; `editor()`
    inserts waiting lines first. Test: `BuildOutputPane.ABurstOfLinesReachesTheViewInOneEditAndOneScroll`
    (2001 lines: one contentsChange, one scroll, order, styles and a late diagnostic's underline);
    `BuildOutputPane.FollowsTheTailUnlessScrolledUpAndClears` now lets the event loop run before its scroll
    checks and also asserts the range grew (stricter, not weaker).
  - **The Git Log window froze the UI for 0.4 to 0.6 s when it filled** (j2_run on FrostEngine's history,
    in every run once the build-output stalls were gone): its table inserted the 300 commits row by row,
    and its three ResizeToContents columns measured every row on each layout pass (1807 cell measurements
    for 300 rows). It now inserts the rows in one call and sizes those columns from the rows in view (173
    measurements). Test: `GitLogToolWindow.FillsTheCommitTableInOneInsertion` (one rowsInserted for 300
    commits and for the search filter, row order and texts, fewer cell measurements than rows).
  - **The gutter's run marker normalised every CMake source on each diagnostics refresh** (j1_cmake: 0.36 s
    on the UI thread for a file with `main` in FrostEngine's model). The owner search now normalises a source
    only when its file name matches (`lang::mayHaveDocumentKey`). Test:
    `Uri.TheFileNamePrefilterKeepsEveryPathWithTheKeyAndRejectsOtherNames`.
  - **`CMakeService::state()` waited for the service lock**, which the service thread holds while it starts
    a step (directory and query writes, process creation, the spawn log's first digest of cmake.exe): the UI
    thread waited 0.32 s in j2_run. state() now reads the copy published with every change, without the lock.
    Test: `CMakeServiceTest.StateAnswersWhileAStepIsBeingStarted` (a configure held inside its process start;
    it fails against the old locking state(), checked by hand).
  - **A full build starved the UI thread.** j2_run's Run rebuilds FrostEditor after j1_cmake's Clean; ninja
    ran 26 cl.exe on 24 hardware threads at normal priority (100% CPU for 5 minutes), and painting stalled
    for 0.25 to 3.1 s (every report marked unreliable: even the above-normal watchdog woke late). Every
    BuildSession (CMake configure and build, MSBuild, managed builds) now starts its tool below normal
    priority (`ProcessSpec::belowNormalPriority`: Windows BELOW_NORMAL_PRIORITY_CLASS, which the compilers
    inherit; POSIX niceness +10 right after posix_spawn, best effort). Tests:
    `RealProcessLauncher.BelowNormalPriorityLowersTheChildAndOnWindowsItsDescendants`,
    `BuildSession.StartsTheToolBelowNormalPriority`. The gate's scheduled task now runs at task priority 4
    (normal), as a user starts FrostIDE; the default, 7, ran the whole gate below normal, so the UI and the
    build competed as equals there (question 7 below).
  - Test fixture: `WorkbenchGit.CloneRunsOffTheGuiThreadWithTheResolvedGitAndOpensTheClone` failed to remove
    its work directory once the build tree moved to C:, the volume of %TEMP%: git's local clone then
    hard-links the source repository's read-only object files instead of copying them writable, and the
    work directory went before the TempRepo that clears them. `WorkDir` now makes its tree writable before
    removing it, through the helper `frost::test::makeTreeWritable` that TempRepo already used inline.
  - **Closing a project froze the UI while Git worked** (j2_run, 0.6 s: `std::jthread::join` in
    `SerialQueue::~SerialQueue`, reached from `GitController::~GitController` on the UI thread while a git
    process was starting). The controller now closes its callbacks' gate first (no worker posts to it
    afterwards), cancels the running operation and hands the service to the Workbench, which destroys it on
    the pool and joins those threads only in its own destructor (FND-9b). Test:
    `GitUiE2E.ADestroyedControllerHandsItsServiceToTheRetirerAndItsCallbacksStayClosed`.
  - **The Linux build and tests of the R3 slices** (first run in WSL at the integration): Windows-only code
    left an unused parameter and fields (`SolutionEvaluation::run` on POSIX) and two helpers only Windows
    calls (`matchesSelection`, `trimmedOutput`), each an error under -Werror; Ctrl+F7's file match normalised
    only Windows paths, so `/work/...` matched nothing (`pathKey` falls back to the platform's rules;
    `ServiceTest.CompileCompilesTheFilesEvaluatedIdentityWithItsProject`); and j2_msvc joined a .sln's
    `Core\Core.vcxproj` as one Linux file name (`solution_relative`; `journeys.support`).
  - **tools/verify.sh copied the worktree's `build` junction** (a symlink in WSL) into the ext4 mirror, so the
    Linux build trees landed on /mnt/c behind it and moc's relative includes broke. `mirror_source` now
    excludes `/build` whatever its type and removes a copied link. Test:
    `VerifyShTest.test_mirror_never_copies_a_build_link_and_removes_a_copied_one`.
  - `tools\verify.ps1` lost the debug leg's failed test names, because the corpus leg reruns ctest in the
    same tree and rewrites LastTestsFailed.log (the last run hid `GitE2E.CommitRetainsRecoveryIndexWhenReadingItFails`
    behind the corpus failures). Every ctest leg now prints its failed tests, keeps them in
    `Testing\Temporary\FailedTests-<label>.log` and lists them again above the summary line. Test:
    `VerifyPs1Test.test_get_ctest_failures_matches_the_fixture_table` (tests/tools/test_verify_scripts.py).
- **Tests replaced or removed (D32)** in the slices, each because it asserted the behaviour the epic replaces:
  `Workbench.ProjectPropertiesDebuggingPageIsReadOnlyAndWritesNothing` became
  `Workbench.ProjectPropertiesDebuggingPageSavesToTheUserFileOnly` (SLN-11);
  `WorkbenchProjectEdit.AddsExistingSourceThroughProjectMenu`'s byte expectations of the old regex planner
  became the construction API's output, and the VsRenameDemo SLN-6 placeholder assertion became "No project
  file was changed" (SLN-6); `BuildShortcuts.TheTableHasOneBuildSolutionEntryAndParses` expects the third
  default, Ctrl+F7 (SLN-9); `Workbench.CompoundRunInTheRunConfigurationsDialogIsDisabledNamingRunFiveAndStartsNothing`
  became `...AddsAConfigurationAndStartsNothing` and `RunConfigurationsDialog.CompoundRunsAreDisabledNamingRunFive`
  became `RunConfigurationsDialog.CompoundAndAttachConfigurationsNeedAWorkspace` (RUN-5: both asserted the
  "until RUN-5" placeholder); `Workbench.ProjectDialogsAreReadOnlyAndWriteNoProjectFile` dropped its
  Configuration Manager read-only assertions (the disabled column, the SLN-6 note, no OK button), because
  SLN-7 makes the dialog editable, and its writes are tested in
  `workbench_configuration_manager_test.cpp`; `LldbDap.LaunchArgumentsCarryTheResolvedRun` no longer
  expects Windows launches without initCommands (DBG-4a sends the step-in setting there too; the case
  without them is still asserted). The integration replaced or removed none.
- **Exit criteria:**
  - j2_msvc on R2a and the synthetic solution; explorer counts equal MSBuild's; .sln and .slnx both load:
    **met** (`journeys.j2_msvc_synthetic`, `journeys.j2_msvc_r2a`; also
    `R2aCorpus.NotepadPlusPlusEvaluatesThroughProjectHostAndItemCountsEqualTheOracle`).
  - clangd flags equal GetClCommandLines for Debug|x64; Release|x64 restarts clangd and flips NDEBUG: **met**
    (`ClCommandLinesReal.ProjectHostGetClCommandLinesEqualsMsBuildExeForDebugAndRelease`,
    `ClCommandLinesClangd.ClangdBuildsAWithMsBuildsGetClCommandLinesAndNdebugFlipsTheInactiveRegion`,
    `WorkbenchConfigurationManager.SwitchingAndRemappingRestartClangdOnTheNewDatabaseAndFlipNdebug`, j2_msvc).
  - add/remove/rename through SolutionPersistence/MSBuild with a minimal git diff, the build passing afterwards:
    **met** (`ProjectEditReal.AddRenameAndRemoveChangeOnlyTheirElementsAndTheSolutionStillBuilds`,
    `R2aCorpus.NotepadPlusPlusEditsChangeOnlyTheirLinesAndTheEditedFilesCompile`).
  - Build, Rebuild, Clean and Ctrl+F7 use the real MSBuild.exe; the error list equals MSBuild's: **met**
    (`MsBuildBuild.*`, `MsBuildCompile.CompilesOnlyTheFileAndTheErrorListEqualsMsBuildsLog`,
    `R2aBuild.CompileRebuildsOnlyTheFileAndTheErrorListEqualsMsBuildsLog`, j2_msvc).
  - Set as Startup Project writes .vcxproj.user; F5 debugs; the _CxxThrowException filter for
    std::runtime_error; STL containers show their elements: **met, with one deviation**. The Debugging
    properties are written to .vcxproj.user (`R2aBuild.TheUserFileFrostIdeWritesIsWhatMsBuildEvaluates`), but
    the startup project itself is kept in FrostIDE's run settings, because Visual Studio keeps it in the binary
    .suo, not in the .user file (question below). F5, the filter and the STL display: `MsvcThrowFilter.*`,
    `MsvcDebug.StlContainersShowTheirElements`, j2_msvc's debug steps.
  - The DBG-0 ADR records the numbers: **met** (ADR 0081: FrostTests, FrostEditor and FrostRuntime). The
    integration built FrostTests and FrostRuntime in the R3 pin's clone and re-ran `tools/dbg0/run-dbg0.ps1`
    on all three: DbgEng reaches `main` in 0.6 to 1.6 s with 221 to 463 MB, lldb-dap in 26 to 48 s with
    1.3 to 2.6 GB (FrostRuntime.pdb 929 MB: 0.6 s / 221 MB against 26.4 s / 1,331 MB).
  - The malicious repository runs no process before trust: **met** (`journeys.trust_malicious_repo`).
  - No stall over 250 ms in the j1/j2 freeze reports: the last step of `journeys.j2_msvc_synthetic`,
    `journeys.j2_msvc_r2a`, `journeys.j1_cmake`, `journeys.j2_run` and `journeys.trust_malicious_repo`.
    j2_run passes only after the Build output, Git Log, state(), build-priority and Git teardown fixes
    above. The gate ran with a 12-compiler limit (below); j1_cmake and j2_run were also run once without
    it, non-elevated: j2_run (the full engine rebuild) **met**; j1_cmake failed its first run on one
    309 ms stall, reported as unreliable (the watchdog itself woke late), in `WindowsFileSystem::readFile` from
    `DocumentEditorFactory::open` as the first source opened right after the 19.7 s configure (no compiler was
    running, so the limit does not apply), and **met** on its second run. So the criterion does not depend on
    the 12-compiler limit, but synchronous document reads on the UI thread can still stall under load (FND-9b
    follow-up below). Under the saturated disk of the earlier runs, single stalls of 0.3 to 2.3 s
    appeared in UI-thread file I/O that predates R3 (FND-9b follow-up below).
  - UAT-1 covered by j2_msvc: **met** for the synthetic solution (all four steps). On R2a open, edit and build
    only (Notepad++ does not link at the pin). **UAT-1 on the user's work solution: pending for the user**
    (the orchestrator performs it and reports in plain language).
- **Verification:** the commit's footer carries the gate's summary lines. Windows ran
  `tools\verify.ps1 -Quick -Corpus -WindowsOnly -Jobs 8 -TestJobs 6 -BuildDir C:\FrostWork\builds\r3-int\win-clangcl`
  non-elevated (a RunLevel Limited scheduled task at task priority 4, normal; corpora under
  `D:\FrostWork\corpora`; FrostTests prebuilt in the engine clone; `CMAKE_BUILD_PARALLEL_LEVEL=12` as the test
  machine's environment, so the engine rebuild FrostIDE starts after j1's Clean, a `cmake --build` without
  `-j`, runs at most 12 compilers beside the user's other work, measured at 12). WSL then ran
  `tools/verify.sh --quick --tsan-quick --corpus` on the same tree.
- **Follow-ups** (owning epic):
  - DBG (lldb-dap 23 on Windows): `DapReal.PauseThenContinueThenPauseAgain` failed once in a full gate (no
    second stop within 90 s: lldb-dap accepted the second pause and never sent "stopped"); it passed 30 runs
    alone and 3 runs of the whole DapReal suite in parallel. If it recurs, the session should re-send pause
    when no stop arrives.
  - RUN-5: MSBuild run configurations refuse before-launch tasks (run_configuration.cpp); compound
    configurations run but cannot be debugged (DBG-10).
  - UX-21: the Visual Studio 2022 and ReSharper keymaps are chosen in Settings > Keymap only; there is no
    first-run keymap picker (the launcher stays as it is).
  - FND-8: "runs nothing of its own" means no process of the repository's own; FrostIDE's own git and clangd
    still run in restricted mode as PLAN 3.5 allows.
  - SLN-9: Ctrl+F7 picks the file's project from the static solution model, not the evaluated one
    (build_service.cpp).
  - SLN-5: the explorer waits for the whole solution's evaluation, and every project edit restarts it.
  - SLN-7: the Configuration Manager writes the .sln/.slnx without checking for an unsaved tab of the same file.
  - SLN-14/CMK-3: toolchain discovery has no caller yet.
  - SLN-6: some refusal texts name the wrong owner epic; publishProjectEdit drops the unloaded projects'
    state from the model it republishes.
  - j2_run's cleanup cannot tell a `.frost/` folder a killed earlier run left in the pinned engine clone from
    one that was already there (verify-final3 failed on such a leftover; removed by hand).
  - DBG-14 (R6) or an lldb fix: debugging after an incremental relink (ADR 0081 item 8). Until then FrostIDE
    only says why breakpoints do not bind.
  - DBG-4a: map and unordered_map elements show the pair's type until expanded; std::array has no formatter;
    lldb shows a breakpoint line that starts with an inlined call as an inlined frame (whose Locals are empty)
    in optimised builds.
  - SLN-9: a linker's relative origin (LNK4006's `a.obj`) is resolved against the project folder into a path
    that does not exist; the error list shows it, but Navigate goes nowhere.
  - FND-9b: UI-thread file I/O stalls under a saturated disk (seen in the journeys: opening a document reads
    it on the UI thread (LoadService::load from DocumentEditorFactory::open), font reads in
    ensureEditorFonts, safeWrite's temp file on save, FormatMessage in an .editorconfig read error, the trust
    dialog's path checks, painting). Each run shows a different one; none is in R3 code paths except the trust
    dialog (FND-8). On POSIX, desktop autogroup scheduling can cancel the builds' nice +10 against processes of
    other sessions; MSBuild's `-m` worker nodes may not inherit the priority (not measured).
  - VCS (restricted mode, FND-8): in an untrusted repository the restricted status hashes every tracked file
    with `git hash-object` on each refresh (Notepad++: about 43 git processes every 9 s for 24 minutes while a
    stuck build waited), a heavy load on large repositories.
  - safeWrite (R0 storage): a file owned by another account (for example one an elevated clone created) cannot
    be saved by a non-elevated FrostIDE ("owner or group cannot be preserved"). Visual Studio saves it.
  - The R0 exit tests that stalled under I/O starvation in the debugger slice's run (R0ToolAblation,
    R0Navigation, R0Trust CMake): watch them in this gate.
  - VCS (M5): after `git commit`, the HEAD re-read has a 2 s bound; under a saturated machine it timed out
    once (`GitE2E.CommitRetainsRecoveryIndexWhenReadingItFails`, passed alone) and the commit was reported
    as "could not determine whether the commit completed" (conservative: the recovery index is kept).
  - CMake (CMK, R1 code): CMakeService still does file I/O and starts processes while holding its lock, so its
    other getters (progress, model, lastConfigure) can wait behind a slow start; only state() is lock-free.
  - Gate environment: a build tree reached through a junction fails 13 Workbench and RealPty tests, because
    the product refuses reparse points in project and test paths (the first run of this gate, with
    `<worktree>\build` a junction to C:). The gate therefore passes the real C: path as `-BuildDir`.
  - FND-6b: `corpora.py engine --configure` never builds, and the doctest corpus test builds FrostTests
    itself inside ctest's 3600 s corpus limit; a fresh clone needs FrostTests built before the tier (done by
    hand for this gate). `corpora.py engine` should build the corpus tests' targets.
- **Questions for the user:**
  1. Startup project: keep it in FrostIDE's run settings (Visual Studio keeps it in the .suo), or also write
     it somewhere Visual Studio reads?
  2. Incremental links (ADR 0081 item 8): should F5 build with `LinkIncremental=false` (deviates from your
     build), keep only the console note until DBG-14, or should FrostIDE give lldb a padded copy of the PDB?
  3. FND-8 logs restricted-mode launches in the spawn log but PLAN 3.5 lists them as allowed; is the CMake half
     of FND-8 (presets hooks) enough as tested, or do you want a CMake configure-time sandbox later?
  4. Configuration Manager wording and automatic .vcxproj edits: the slices write .sln/.slnx and project files
     only on explicit actions; is "Add Existing Source" behind the trust gate what you expect?
  5. The older "visual-studio" keymap now sits next to the new "Visual Studio 2022" one: retire it?
  6. Compound configurations cannot be debugged yet (DBG-10, deferred): fine for R3?
  7. Builds now run below normal priority so the IDE stays responsive (applied as the recommended default).
     On a busy machine other normal-priority work, such as a game, then goes first and the build takes
     longer. Do you want a setting to build at normal priority?
- **Next:** independent review of `r3/integration` (one review, at most one fix pass), then merge R3 into
  `main` after R2's merge there; then R4 (Lua) per the R-ladder.

## 2026-11-08: R2 integration (DD-1: FrostEngine run, test and debug)

- **Merged into `r2/integration`** (d224431) with `--no-ff` on top of RUN-1 (`r2/run-1-model`):
  `r2/run-2-3-ui` (RUN-2, RUN-3), `r2/run-7-ctest` and `r2/run-8-doctest` (RUN-7, RUN-8), and `r2/dbg-1-2a`
  (DBG-1, DBG-2a). Each slice had its own independent review, plus a fix pass where the review found blockers.
- **Integration fixes** (c5c3994; all of them Linux or corpus problems that the slices' Windows runs could not show):
  - RUN-7/RUN-8 cancel tests (`TestRunnerCancel.CancelEndsCTestAndEveryProcessItStarted`,
    `DoctestRunner.StopEndsTheRunningProgram`) never saw their process trees on Linux. The process-table oracle
    read `/proc/<pid>/stat`'s comm, which the kernel truncates to 15 bytes. It now uses the `/proc/<pid>/exe`
    basename when comm is a prefix of it (`tests/run/process_table.hpp`).
  - `RunLaunchPlan.UsesTheProgramsFolderWithoutAWorkingDirectory` expected `tools/..` to fold lexically on
    Linux. POSIX normalisation keeps `..` on purpose (symlinks), so the expectation is now per platform.
  - `CorpusFrostEngine.TheUnitTestsWindowListsRunsAndLocatesTheEnginesDoctestCases` passed only where an
    earlier run had left FrostTests built (`corpora.py` never builds). On a fresh tree it waited out its
    30 min limit. It now builds FrostTests first, and fails as soon as ctest lists no doctest suite.
  - The TSan quick leg failed to compile `tests/diff/perf_test.cpp` (-Wunused-variable on the allocation counter
    under sanitizers). The counter now exists only in unsanitized builds.
  - `corpora.lock.json` gained per-platform `cacheVariables`, passed at engine configure and checked by
    `engine_problem`. Linux sets `FROST_WARNINGS_AS_ERRORS=OFF`, because the pinned engine trips
    `-Wunused-lambda-capture` under clang 23. Test: `EngineTest.test_engine_problem_names_a_cache_variable_the_lock_sets_otherwise`.
- **Verification** (Windows gate run non-elevated through a RunLevel=Limited scheduled task):
  `Verified: win debug 3500/3528 (28 skipped, 1 disabled), win corpus 12/12, format ok, frost_lint ok,
  licensecheck ok, featurecheck ok, ratchet ok`. WSL: `debug 3312/3369 (57 skipped), tsan-quick 818/823
  (5 skipped), corpus 9/11`. The run's format failure (2 files of these fixes) has been fixed since.
  - **Run gates non-elevated.** Elevated, 25 crash-handler and FrostProcess restart tests fail by design
    ("frost runs elevated; no crash handler is started"; the short-link restart is refused).
- **Input-lag investigation** (the drag freeze reported 2026-11-08). The meter used before the reboot was broken:
  - its 48-byte INPUT (x64 needs 40) made SendInput inject nothing, so its readings showed only real hand movement;
  - relative moves under "Enhance pointer precision" could land on 0 px.
  
  `E:\FrostBuilds\diag-input-lag\cursor_latency_abs.ps1` (v3.1) uses absolute moves and an own WH_MOUSE_LL
  hook, and drops samples that real mouse events disturbed. With it, every test group was measured one at a time,
  and also mid-run: build, unit, Qt UI, real-tool integration, lldb, corpus with the journeys, and WSL. None of
  them degraded the input path: hook median about 0.08 ms, cursor about 0.3 ms, maximum under 1.2 ms, 0 lost
  moves. The next step needs a live freeze: run the probe and `lagmeter.ps1` while it happens.

- **Cross review** (one independent agent; it re-ran `-L '^(mod\.run|mod\.debug|lldb)$'`, 299/299, which includes
  104 DapReal scenarios against the exit criterion's 60). Two blockers, fixed in one pass, each with a
  regression test that fails without its fix:
  - **B1, a use-after-free and a stale "(running)" tab.** CMake target tabs in the Run tool window (which
    outlives the CMake integration) held the integration's raw `this`. A finished tab's Rerun, Stop or input
    after closing and reopening the folder called into freed memory. After `shutdown()` stopped a running
    target, its tab still said "(running)". The handlers now hold a QPointer. On destruction and shutdown,
    `CMakeIntegration::detachTab()` finishes an active tab as stopped and `RunToolWindow::detach()` clears its
    handlers. A detached tab's Rerun no longer falls back to the owner's Rerun. Tests:
    `WorkbenchCMake.TheTargetsTabOutlivesItsIntegrationInertAndNeverStillRunning` (checked to fail with the
    fix removed) and `RunToolWindow.ADetachedTabCallsNoHandlerAndDoesNotAskTheOwner`.
  - **B2, data loss.** A run-configuration store that could not be read (damaged, a newer version, a read
    error) was overwritten by the next Run/Debug Configurations OK or `run.edit`. Saving is now refused
    (Corrupt, with the reason) until a reopen reads the store. Test:
    `WorkbenchRun.AStoreThatCouldNotBeReadIsNeverOverwritten`.
- **Review of the fix diff** (a second independent agent; Windows mod.run, mod.ui and mod.app 962/974 in its
  elevated session, where the 12 failures are the by-design FrostProcess restart and self-test refusals). One
  truth-rule blocker, fixed: a target that `shutdown()` stopped after it had started ended with "Stopped before
  the program started". The tab now says "Stopped: FrostIDE ended the program when the project closed (its
  exit code was not collected)". The lifetime test checks that line.
- **Review follow-ups** (deferred under the review budget):
  - RUN-3: after a refused save, the edit stays in memory and differs from disk until the folder is reopened.
    RunController's tab handlers capture a raw `this`, which is safe only while it outlives the Run window.
  - RUN-10: pending tests keep the previous run's verdict after an errored or stopped run, with no "stale" mark
    (`test_results_tree.cpp:259`).
  - RUN-10: the Unit Tests summary counts NotRun as failed (`unit_tests_window.cpp:458`).
  - RUN-2 hardening: CMake launch ids skip `uniqueRunConfigurationId`, so targets whose names clean to one id
    share their edits (`cmake_integration.cpp`, the launch id).
  - RUN-3: console input is enabled without asking the session whether it takes input.
  - DBG-2b: exception filters exist only for lldb-dap sessions; CoreCLR and Mono have no filter UI (the old
    combo's ids did not come from the adapter).
  - FND-6b: the doctest corpus test injects into the clone in place under a restoring guard, not on a scratch
    branch. Also, `engine_problem` does not notice a cacheVariables entry that was removed from the lock.

- **Launcher-first startup restored** (a fix on this branch). R0's "apply shown settings" commit wired
  `general.reopenLastProject` into startup with a default of on, so every start skipped the user's stripped-down
  launcher. The setting is now off by default (opt-in). Test: `Workbench.StartupShowsTheLauncherUnlessReopenLastProjectIsOn`.
- **FrostEngine on Linux (the former blocker), fixed upstream by us.** The pin did not compile with clang 23
  (an override destructor with a laxer exception specification, which MSVC accepts) and had 12 `-Werror` warning
  sites in the engine. FrostTests then hit doctest's `__LINE__` naming on clang 22+ (several TEST_CASEs from one
  macro line). Two commits on FrostEngine `main` (8fd4628, 499e734) fix both; the whole engine, FrostTests
  included, builds on Linux with `-Werror` (0 warnings), and FrostTests registers 8484 cases. The pin is now
  499e734, and the Linux `FROST_WARNINGS_AS_ERRORS=OFF` workaround (cacheVariables) is removed from the lock.
- **History rewrite (user order, 2026-11-09).** Every Co-Authored-By and Claude-Session line was removed from
  FrostIDE (358 commits) and FrostEngine (1334 commits) with git filter-repo. Trees, authors and dates are
  unchanged (checked per commit); backups are in `E:\FrostBuilds\backup`. Commits carry no attribution line
  from now on (ADR 0078 amended).
- **UAT-1 passed 6/6**, run non-elevated (Medium IL) through automated checks against the real tools on the
  pinned corpus (the user asked the orchestrator to perform it). New checks: `CorpusFrostEngine.DebuggingFrostEditor...`
  (steps 5 and 6 on the real FrostEditor, oracles from the pinned lldb CLI) and j2_run's restart step (step 2).
  Observed: 5 presets equal cmake's; 12 run configurations equal cmake's 12 executables; FrostEditor's edited
  arguments survive a FrostIDE restart; Run streams output and Stop leaves no process; the Unit Tests list equals
  ctest's 699 tests with doctest cases; the debugger stops at EditorApp.cpp:55 and steps, stack and Locals match
  lldb; a false condition does not stop, a true one does, the logpoint prints, and C++ throw stops in
  EditorPreferences::Load. Limits: steps 4-6 ran in the in-process workbench rig, and shortcuts were run as their
  bound commands.

### Next
- R2 follow-ups above (RUN-10, RUN-2, RUN-3, DBG-2b, FND-6b); the Step Into comment in
  `src/debug/include/frost/debug/debug_session.hpp` (MSVC Debug builds stop on the callee's `{` line), owned by
  R3's debugger slice.
- R3 (DD-2, the MSVC solution daily driver) runs on `r3/integration`, based on this branch.

## 2026-11-08: R1 integration (DD-1a: FrostEngine C++ on CMake presets and Lua basics)

- **Merged into `r1/integration`** with `--no-ff`, in this order, on top of FND-12a (270f796, the god-file
  split, already on the branch): `r1/fnd-6-7a-harness` (FND-6, FND-6b, FND-7a), `r1/cmk-4-cpp-3` (which carries
  `r1/cmk-1-2-15`: CMK-1, CMK-2, CMK-15, then CMK-4 and CPP-3) and `r1/ux-23-fec-10a` (UX-23, FEC-10a). Each slice
  was implemented in its own worktree and reviewed by an independent agent that re-ran its tests; the two
  review blockers (harness: two tests that failed on Linux; directory roles: node_modules and Unity's folders
  walked again) were fixed on their branches (1ebafe1, 40be3cb) before the merge. Two textual conflicts, both
  registrations (the app corpus/endpoint test definitions in `tests/app/CMakeLists.txt` and the label registry
  in `tests/tools/test_verify_support.py`), resolved by keeping both sides.
- **Integration fixes** (cross-slice; each with a test):
  - **The IDE configured FrostEngine with Visual Studio's bundled cmake and Ninja**, not the pinned ones, so
    j1's "pinned cmake and Ninja" step failed and the shared corpus build tree's `CMakeCache.txt` named Visual
    Studio's tools while `corpora.py engine` still called it ready (harness review follow-up). The CMake tool
    search now has a pinned-SDK step after the settings and before Visual Studio, the rule the clangd, LuaLS
    and lldb-dap searches already follow: `<FROST_SDK>/cmake-<pinned>/bin/cmake` and
    `<FROST_SDK>/ninja-<pinned>/ninja`, versions from `sdk/sdk.lock.json` (`cmake_toolchain.hpp`; origin
    "pinned SDK"; without FROST_SDK nothing changes for users). Test:
    `CMakeTools.ThePinnedSdkComesAfterTheSettingsAndBeforeVisualStudioAndPath`. `corpora.py engine_problem` now
    also compares the cache's `CMAKE_COMMAND` and `CMAKE_MAKE_PROGRAM` with the pinned tools (the `engine`
    command, `engine --configure`, which now passes `-DCMAKE_MAKE_PROGRAM=<pinned ninja>` because a cached make
    program survives a reconfigure, and j1's setup), and the engine stamp's time is UTC (FND-6b follow-up).
    Test: `EngineTest.test_engine_problem_names_a_cache_of_other_tools_when_given_the_pinned_ones`. The corpus
    tree was reconfigured with the pinned tools.
  - **Ctrl+B on a forward-declared class went to the forward declaration.** j1's Frost-Runtime step (caret on
    `GameContent` in `RuntimeApp.cpp`) landed on `class GameContent;` in `LoadTest/BotRuntime.h` while clangd's
    definition is `Runtime/GameContent.h:55`: clangd's `textDocument/declaration` answers with the first
    (forward) declaration, deterministically without an index (checked with a plain LSP client). FrostEngine
    forward-declares most classes, so Ctrl+B/F12 on a type name was mostly useless. Go to Declaration or Usages
    now passes over a declaration that is only a forward type declaration (`class X;`, `struct API X;`,
    `enum class E : int;`, `friend class X;`, one-line template heads) for the definition clangd reports, as
    Rider and CLion go to the class itself; a function's prototype is still preferred (navigation.hpp). Tests:
    `NavigationModel.RecognisesForwardTypeDeclarations`,
    `NavigationModel.AForwardTypeDeclarationGivesWayToTheDefinition`, and j1's three Go to Definition steps.
  - **Linux-only failures of the combined tree** (each slice passed alone; the first combined WSL run found
    them): `cmakeCompilerFrontend` named the front end through `io::fileName`, which needs a native absolute
    path, so a Windows reply's `E:/llvm/bin/clang-cl.exe` read on Linux gave GNU flags; it now takes the last
    component after either separator (`CMakeCompileDatabase.NamesTheFrontEndFromTheCompiler`,
    `ClangClCommandsUseImsvcAndEndTheOptions`). `Workbench::setDirectoryRole` accepted `<root>/../outside` on
    Linux (the check compared the spelling); it now normalises and refuses a path that still holds `..`
    (POSIX normalisation keeps it) (`WorkbenchFind.DirectoryRolesDecideWhatTheProjectTreeAndFindInFilesWalk`).
    `WorkbenchTest.FileSystemViewListsSpeedSearchesOpensAndRefreshes` (written before UX-23) expected build/
    hidden; with roles (loaded where `/proj` is a native root, i.e. on Linux) build/ is Generated, so listed
    but never descended: the test now expects that on POSIX and still asserts nothing below build/ is listed.
  - **j1's two literal `--preset` steps** (written by the harness slice against the intended behaviour of
    CMK-2) contradicted CMK-1/CMK-2's reviewed design, documented in `cmake_profile.hpp` ("Command lines"):
    FrostIDE resolves presets itself and runs the result (so what it shows and checks is exactly what runs,
    with any cmake 3.21+). Both steps now check the property with cmake as the oracle instead of the spelling
    of the command line: the configure's switches (spawn log) must apply every cache variable, the generator,
    toolset and platform that cmake's own `cmake --preset windows-debug` writes (oracle: the cache cmake writes
    into a scratch build directory for the preset before an initial-cache script stops it), and a build from
    the clean tree with `cmake --build --preset windows-debug --target FrostTestDetachedChild` must run the same
    Ninja edges as the build's own command line (a Ninja dry run cannot show them: FrostEngine's
    CONFIGURE_DEPENDS globs stop it at the regeneration edge). Tests: the two j1 steps and
    `OracleParsingTest.test_the_preset_oracle_compares_every_preset_variable_and_the_generator`,
    `test_ninja_edges_drop_the_counters_and_the_housekeeping_and_sort`. **Question for the user:** the R1 exit
    text says "`cmake --build --preset` reports errors"; FrostIDE builds the build preset's resolved command
    (proven equal by the oracle above), not the literal `--preset` switch. Keep this, or run `cmake --preset`?
- **What changed for the user.**
  - CMake presets are complete (CMK-2): configure, build, test, package and workflow presets with includes,
    conditions, inheritance, macros and user presets, listed exactly as `cmake --list-presets=all` lists them
    (user-file presets first), with a Presets tab in the CMake tool window; files cmake refuses are refused.
    Test, package and workflow presets are listed but not runnable yet (R2+ epics).
  - A configure preset with several build presets gives one profile per build preset, which builds what that
    build preset builds (CMK-1). Stale File API replies (another source tree, no new reply, a failed configure,
    a reply older than its inputs, a moved build directory) no longer pass for the model.
  - Configure progress (CMK-15): the CMake tool window shows the phase, elapsed time, an indeterminate bar and
    Stop; the status bar shows a cancellable "CMake" task. Reconfiguring FrostEngine records no GUI stall over
    250 ms.
  - clangd reads an IDE-owned compile-commands directory per configuration under the profile cache (CPP-3),
    never the build tree, so its index shards stay per configuration: a preset switch restarts clangd once and
    switching back loads that configuration's shards. Visual Studio generators get a database synthesized from
    the File API codemodel (CMK-4). A header listed by two or more targets gets a resolve-context selector in
    the status bar; choosing a target switches the header's diagnostics to that target's flags without a restart.
  - With the pinned SDK on FROST_SDK, the IDE runs the pinned cmake and Ninja ahead of Visual Studio's bundled
    ones.
  - Ctrl+B / F12 on a forward-declared class goes to the class definition.
  - Directory roles (UX-23): build trees (presets' binary dirs, folders with a CMakeCache.txt, build/, out/,
    .cache/, cmake-build-*), node_modules and a Unity project's generated folders are Generated, VCS folders
    Excluded; the project tree, Go to File, Find in Files and the file watcher never descend into them (on Linux
    no inotify watches there). "Mark Directory as" in the File System view overrides a role. MSBuild output
    names are Generated only beside a project file, so FrostEngine's tracked `Renderer/Debug` sources are
    searched again.
  - FrostEngine Lua (FEC-10a): LuaLS gets the engine's globals and runtime version from `Docs/ScriptingAPI.md`
    and projects' `.frost/lua-api` folders as libraries: no undefined-global for engine globals, a misspelled
    global still flagged.
  - Tooling: real-tool tests fail instead of skipping when a pinned tool is missing, and verify audits every
    skip (FND-6); `corpora.py engine [--configure]` keeps one configured engine per pin and preset under a build
    lock, `wsl-fetch` provisions the WSL clone, `-Corpus` fails on a missing engine (FND-6b); a Debug-only
    automation endpoint (ADR 0080, absent from Release, symbol probe) drives the j1_cmake journey with JSON
    evidence (FND-7a).
- **Tests replaced or removed (D32).** No test was removed.
  - Replaced as asserting behaviour cmake does not have: `CMakePresets.EvaluatesEveryConditionType`
    `{"vendor", true}` became `{"vendor", false}` (cmake 4.4 ignores a preset that uses `$vendor{}`; backed by
    the real-cmake `oracle/conditions` fixture). The order of `CMakePresets.ReadsTheFixtureFolder` and
    `CMakeProfiles.FromTheFixturePresets` changed to user presets first, cmake's order (backed by the
    `CMakePresetsOracle` listing test).
  - j1's "the configure ran cmake --preset" and "the build ran cmake --build --preset" (spawn-log spelling,
    never on `main`) became the two oracle steps above.
  - FND-6: the tool-missing `GTEST_SKIP`s (lldb_session, lldb_dap, ignore_rules_git, workbench_cmake x2,
    workbench_msbuild x2, workbench_clangd x3) and `skipTest`s (test_verify_support, test_verify_scripts) became
    failures (stricter).
  - Adapted without weakening: the clangd database waits (`clangdSettledOn`, two in `workbench_cmake_test`, the
    corpus wait) now require origin == build directory and directory != build directory; `cmake_service_test`
    uses a launcher that writes the File API reply real cmake writes (the service now refuses a configure that
    writes none).
- **Harm register changes.**

  | Harm | Status |
  |---|---|
  | `EvaluatesEveryConditionType` asserted a `$vendor{}` preset as enabled (CMK-2) | removed (oracle-backed) |
  | Shared corpus build tree reconfigured with Visual Studio's cmake/Ninja while reported ready (FND-6b) | removed (pinned-SDK step; engine_problem checks the tools) |

- **R1 exit criteria** (PLAN.md section 7, R1):
  1. j1_cmake through the automation endpoint on the pinned clone (Windows, windows-debug): **met**,
     `journeys.j1_cmake` 16/16 steps (presets equal `cmake --list-presets=all`; configure; the pinned cmake and
     Ninja; the configure applies what `cmake --preset` applies; clangd runs on the IDE-owned database; Go to
     Definition in Frost, Frost-Runtime and Frost-Services equals clangd's own `textDocument/definition`; a
     seeded error in FrostTestDetachedChild shows in Problems at its line and opens it; the fix rebuilds; Clean;
     the build runs the same Ninja edges as `cmake --build --preset`). See the deviation question above.
  2. The same journey on WSL ext4 with linux-debug: **met**, `journeys.j1_cmake` 16/16 steps on the WSL clone
     (`/home/frosty/FrostBuilds/corpora/frostengine-8237e1ecfeb9`, linux-debug, pinned cmake, Ninja and clang;
     evidence `build/linux-clang/journey-evidence/j1_cmake-linux-20261108T093845.json` in the ext4 mirror).
  3. A preset switch changes the CDB directory and restarts clangd once with shards loaded: **met** on a fixture
     with the real cmake, Ninja and clangd
     (`WorkbenchClangdSpawn.APresetSwitchRestartsClangdOnceAndSwitchingBackLoadsThatConfigurationsShards`); not
     exercised on the FrostEngine corpus (follow-up, FND-7a).
  4. A header used by two targets offers a resolve context and diagnostics follow it: **met**
     (`WorkbenchClangdSpawn.AHeaderResolveContextChoiceChangesItsDiagnostics`, real clangd).
  5. Find in Files and the watcher never traverse build/ or .cache/, counts equal git ls-files: **met**
     (`CorpusFrostEngine.FindInFilesTheProjectTreeAndTheWatcherCoverExactlyWhatGitListsAndNeverEnterBuildFolders`:
     6073 = 6073).
  6. FrostEngine .lua: no undefined-global for engine globals, a misspelled one flagged: **met**
     (`CorpusFrostEngine.LuaLsReportsNoUndefinedGlobalForEngineGlobalsAndStillFlagsAMisspelledOne`, LuaLS
     3.19.1).
  7. -Corpus counts a missing pinned engine as a failure: **met**
     (`EngineTest.test_the_engine_command_reports_a_missing_engine_as_a_failure`, the corpus-tier checks in
     `test_corpora.py`); the lint against `D:\dev\FrostEngine-AI-Claude` in tests: **met** (R0-close,
     `test_frost_lint.py`, confirmed).
- **Corpus tier** (`ctest -L '^corpus$'`, FrostEngine at 8237e1ec, engine configured with the pinned tools on
  both legs): Windows 8/8 (the seven `CorpusFrostEngine` tests and `journeys.j1_cmake`, 16/16 steps, evidence
  `build/win-clangcl/journey-evidence/j1_cmake-windows-20261108T094408.json`); WSL 8/8 through
  `tools/verify.sh --quick --corpus` (j1 16/16 on linux-debug). No corpus test skipped; both clones git-clean
  afterwards; no clangd, LuaLS, cmake, Ninja or ctest left running.
- **Open follow-ups** (owning epic in brackets; none blocks the merge):
  1. [CPP-3] The owned database copy is refreshed only when the IDE publishes a new CMake model; a cmake re-run
     outside the IDE, or a regeneration during a Ninja build, leaves clangd on a stale copy (watch the build
     tree's compile_commands.json or refresh after builds, with a test).
  2. [CPP-3] `chooseResolveContext` builds the overlay command without checking that the model describes the
     active configuration (guard it like `updateResolveContext`); `ResolveContextButton` has no ui-level test;
     `resolve-contexts.json` is never pruned. Layout wording: `<cache root>/compile-commands/cmake-<name>[-<config>]-<fnv>`
     where the cache root is the workspace's `compileCommandsCache` folder.
  3. [CMK-2] The presets reader reads past unknown fields, which cmake refuses ("Invalid extra field"); add a
     refused-oracle fixture. [CMK-1] A reply whose codemodel source directory differs by spelling (subst drive,
     junction, 8.3) hides the model; the "no new reply" check assumes a fresh index file per configure; jobs,
     configuration, cleanFirst, verbose and native options of build presets have no real-cmake comparison yet
     (j1 compares the edges of one target).
  4. [CMK-15] A CMake activity started before the tool window exists or while it is hidden drives only the
     status-bar task; check that the progress row catches up.
  5. [FND-7a] j1 seeds the compile error in the shared clone in place (under the build lock, restored in every
     outcome); consider an overlay. `AutomationEndpoint` never drops disconnected clients. Extend j1 with a
     preset switch on the corpus (exit criterion 3) and the WSL run.
  6. [FND-6] `frost_lint.py skips` exits 0 with "skips not-run" when LastTest.log cannot be read, so the audit
     passes silently; verify.sh's `grep ... | tail -1 || echo` fallback never runs; R0-close follow-up 5 (fixed
     settle windows in R0Trust, R0ToolAblation, fallbackAgreesWithClangd, the spawn tests, the cancel test) is
     still open. The managed/.NET, Unity, R2a and WorkbenchEngine skips are counted as environment skips (to be
     decided).
  7. [UX-23] Open documents below Generated or Excluded folders (configure_file headers under build/, CPM
     sources under .cache/) get no external-change reloads (saves stay guarded); `.git` is Excluded, so Git
     status follows external commits and checkouts through the 1.5 s poll instead of watcher events; bin/obj/
     Debug/Release folders without an MSBuild project are traversed; `directory-roles.txt` has no ADR; Windows
     still receives events below build/ and filters them (buffer overflow under a large build is possible); the
     Library role has no scope filter or tree marker.
  8. [FEC-10a] `discoverFrostEngineLua` runs on the GUI thread (reads the ~1 MB ScriptingAPI.md; the corpus open
     stall test still passes) and lists build/; no test drives `Workbench::startLua` end to end on the corpus.
     [FEC-10b] The corpus has no `.frost/lua-api` stubs, so `workspace.library` is covered by unit tests only.
  9. [CMake test-runner epics, R2+] Test, package and workflow presets are listed but not runnable.
  10. Deferred by the round's plan: Release-build stall measurements (CMK-15), macOS, full FrostEngine builds.
- **Verification.** The combined tree is verified with `tools\verify.ps1 -Quick -Jobs 8 -TestJobs 8` on both
  legs; the real summary line is the `Verified:` footer of the `r1/integration` head commit, which records this
  tree. Not merged to `main` and not pushed.
- **Next:** the independent review of the combined tree, then the merge to `main` (D23) and the R1 sign-off
  (exit criteria above); then R2 per PLAN.md section 7. **Blockers:** none. **Questions for the user:** the
  literal `cmake --build --preset` deviation above.

## 2026-11-07: R0-close (R0 exit acceptance and the 16 R0 follow-ups)

- **Merged into `r0/close`** with `--no-ff`, in this order, each implemented in its own worktree and approved by
  an independent reviewer with no blockers: `r0c/project`, `r0c/language`, `r0c/tooling` (its last fix,
  `stage.ps1` cleanup after unexpected errors, was committed from the reviewer-verified tree 7511b1c), and
  `r0c/acceptance`. No textual conflicts.
- **Integration fixes** (cross-slice):
  - The tooling slice's FND-10 dev-path lint rejected the acceptance slice's corpus test, which fell back to
    `E:/FrostBuilds/corpora`. `tools/corpora.py root` now prints the corpora root (`--root`, then
    `$FROST_CORPORA_ROOT`, then the default), the corpus tier of `verify.ps1 -Corpus` and `verify.sh --corpus`
    exports it as `FROST_CORPORA_ROOT`, and the corpus test fails with that instruction when it is unset. Tests:
    `test_corpora` `test_root_prints_the_root_the_corpus_tests_read` and the two `VerifyCorpusTierTest` checks.
  - Follow-up 16 (unowned): the five file-local wait helpers (`managed_debug_preparation_test.cpp`,
    `lua_e2e_test.cpp`, `editor_rhi_parity_test.cpp`, `editor_rhi_test.cpp`, `change_markers_test.cpp`) return the
    evaluation that ended the wait, as the workbench, shell, LSP-fake and sched helpers already do.
  - The first combined verify failed two WSL tests that the slices had only run on Windows:
    - `WorkbenchAttach.WithoutAProjectAttachesOnceAndSavesNoTrust` (language slice) could never pass on Linux.
      Ubuntu/WSL's Yama policy (`kernel.yama.ptrace_scope = 1`, checked with a direct `PTRACE_ATTACH`: EPERM)
      lets a process attach only to its descendants, and lldb-dap and the `/bin/sleep` target were siblings, so
      lldb-dap's attach was refused ("Trying to resume but the async thread is dead"). The test also expected
      `/bin` while the kernel reports the image as `/usr/bin/sleep`. The Linux target is now the system
      `python3`, which allows any tracer (`prctl(PR_SET_PTRACER, PR_SET_PTRACER_ANY)`) and then signals ready, and
      the expected trust folder is the realpath's folder. Same assertions; passes on both legs.
    - `tools.corpora` (acceptance slice): `verify.sh` mirrored a worktree's `.git` file (its rsync excluded only
      a `.git/` directory), whose Windows gitdir made every git run in the mirror fail, here `git ls-remote` in
      `corpora.py pin`. The mirror now excludes `/.git` and removes a stale copy;
      `test_mirror_replaces_older_and_same_time_changes_without_touching_identical_files` covers it.
  - The second combined verify failed `tools.hooks` once (`test_commit_all_checks_the_index_git_commits`; 10 of
    10 alone). Root cause, reproduced 3 of 3 with a probe: `verify_stamp.py tree` hashed the working tree through
    a copy of the index under `core.checkStat=minimal`. The copy's newer file time switched off git's racy-entry
    recheck, so a same-size edit made in the second of the last index write counted as clean and **the stamp
    named the old tree** (a verify could stamp a tree it did not build). The scratch index now takes the real
    index's entries (paths, modes, staged blobs) without stat data (`ls-files --stage` into
    `update-index --index-info`), so every file is compared by content; WSL computes the same hash (about 20 s on
    drvfs in a standalone `verify.sh`). Test: `StampTest.test_tree_compares_contents_not_the_stat_data_of_the_index`
    (fails on the old code; also checks the index's executable bit is kept).
  - Follow-up 14 needed no integration change: the acceptance branch still saw
    `WorkbenchStructure.ClangdRestartChangesEncodingAndRefreshes` fail, but it lacked the language slice's fix (the
    structure fixture aborted on a delete-pending hold file under load); the merged tree has it.
- **Cross review of the combined tree** (not approved: three blockers and a truth-rule violation, all fixed in
  `r0/close`, each with a test that fails on the old code):
  - **The 250 ms open stall** (the R0 exit criterion). `CMakeService::openFolder` and `setActiveProfile` read the
    existing File API reply on the caller's (GUI) thread; they now queue the read on the service's thread
    (`State::loadReply`), which publishes the model in queue order, before any job the call starts, and publishes
    nothing when the folder or profile changed meanwhile. Contract change in `cmake_service.hpp`: `model()` is
    nullptr until `onModelChanged` publishes the reply (`waitForIdle` waits for it); a profile switch's admission
    lease covers its read. With that fixed, the corpus test found a second stall of 352 ms: `CMakeController`
    built the CMake tree (`CMakeViewModel::build`) on the GUI thread. The tree is now built in the controller's
    `onModelChanged` on the service's thread. Tests: `CMakeServiceTest.OpenAndProfileSwitchReadTheReplyOnTheServiceThread`
    (holds every reply read; both calls return while it is held, nothing is read on the calling thread) and the
    corpus test below.
  - **The clone stall** had no test. `CorpusFrostEngine.CloningARealRepositoryRecordsNoStallOver250msAndOpensTheClone`
    clones the pinned FrostEngine clone (its whole history, about 70 MB packed, 6000 files) over git's `file://`
    transport (the pack protocol, not hard links) through `Workbench::cloneRepository` with the git the product
    resolves, under the product's StallWatchdog, until the clone has opened as a project.
  - **Cancel Build on Linux leaked the build's commands.** The POSIX launcher SIGKILLed only the child's process
    group, but Ninja starts every command in a group of its own and a SIGKILLed Ninja cannot pass the signal on,
    so compilers and custom commands kept running, reparented to init (the cross review found
    `WorkbenchClangdSpawn.RevokingTrustDuringALongBuildRestrictsClangdAtOnce`'s `cmake -E sleep 120` left behind
    after every WSL run). `terminate()`, the destructor and the async release now end the child's whole session
    (`killSessionTree`: the group, then every live process of the session from `/proc`, repeated while new ones
    appear); only a descendant that calls `setsid` escapes, as `process.hpp` now says. Tests:
    `RealProcessLauncher.TerminateEndsADescendantInAProcessGroupOfItsOwn`,
    `RealProcessLauncher.DestroyingTheProcessEndsADescendantInAProcessGroupOfItsOwn`,
    `AsyncProcess.TerminateAndReleaseEndADescendantInAProcessGroupOfItsOwn` (an `io_test_child` grandchild in its
    own group) and `CMakeRealBuild.CancellingABuildEndsTheCommandsNinjaStarted` (the real cmake and Ninja; the
    cancelled command line must never reach its last step, and the same build uncancelled does). All four fail on
    the old code in WSL and pass on both legs.
  - **Truth rule: readiness and a `.clangd` CompilationDatabase directive.** A trusted clangd runs with its config
    enabled, and a `CompileFlags: CompilationDatabase:` directive moves its database search where the readiness
    model does not look, so "no compile command" could be claimed for a file clangd has a command for. Readiness
    now claims nothing for a trusted clangd when a `.clangd` in the file's folders, or the user's clangd
    `config.yaml`, names `CompilationDatabase` (or cannot be read). Test:
    `WorkbenchClangd.ACompilationDatabaseDirectiveInATrustedDotClangdIsNotClaimedAsFallback` (oracle: `clangd
    --check` with config enabled; without config the same file falls back, so the directive decides).
  - Nits: the readiness prefetch reads the database under the spelling `clangdUsesFallbackFlags` looks it up by;
    `updatePathInVcxproj`'s folder match reads the separator from the key, not from the unnormalised path.
- **Second cross review** (not approved: one blocker, fixed in `r0/close` with tests that fail on the old code):
  - **Follow-up 10 regressed** (clangd started three times per profile switch). Moving the reply read to the
    service thread also moved the switch's configure-on-switch into that read, so between `setActiveProfile`
    returning and the read running the service was Idle on the new, database-less build directory. The 1 s trust
    watch restarted clangd without a database in that window and the configure's publication restarted it again;
    the window is as long as whatever holds the service thread (a large reply read, or the CMake tree built for a
    model published just before, about 350 ms on FrostEngine). Fix: `setActiveProfile` decides with one status
    call whether the new profile has a reply directory and, when it has none, starts the configure before it
    returns (state() is Configuring at once, and a Build asked for then is refused as before). A reply that exists
    but does not parse is still configured by the read. The new `CMakeService::modelLoading()` reports a queued
    reply read; the trust watch and `restartClangdIfCMakeStateChanged` treat it like a running job. Tests:
    `WorkbenchClangdSpawn.AProfileSwitchWithABusyServiceThreadRestartsClangdOnce` (real cmake, Ninja and clangd;
    holds the switch's reply read for more than two watch ticks, asserts exactly 2 clangd starts and no reply read
    on the GUI thread) and `CMakeServiceTest.AProfileSwitchDecidesItsConfigureBeforeTheReplyIsRead`.
  - Nits: `loadReply` documents why a configure it cannot start (a user job started since the switch) is dropped
    (that job configures itself: `build()` adds a Configure step while `model()` is nullptr) and that a trusted
    open's read may overlap the configure-on-open's rewrite of the reply on purpose. The clone corpus test now
    compares the clone's `git rev-parse HEAD` with the source repository's, instead of only the shape of
    `.git/HEAD`. Not done: caching `clangdConfigMayMoveTheDatabase`'s `.clangd` reads per folder (it stats each
    ancestor's `.clangd` on every readiness call on the GUI thread; cheap today; owner CPP-1).
- **The 16 R0 follow-ups** (numbered as in the R0 integration entry below): 1 attach trust wording (done); 2
  Debugging page read-only (done, RUN-1); 3 `EngineIntegration::luaReservationPending` removed and one
  FrostEngine detection rule for the tool window and the Lua defaults (done; the open-broker, `main.cpp` and
  `--project` routing stays open, FEC-3); 4 metadata cache, readiness and read-only metadata locations wired (done;
  current view only, LTR-6); 5 `updatePathInVcxproj` writes nothing and `.fmeta` sidecars move (done; gaps open,
  SLN-6, FEC-9a); 6 refused explorer actions disabled up front (done); 7 `stage.ps1` preflight and `stage.sh` with
  LuaLS (done); 8 lint joins literals, per-entry counts, footer test-count check and the spawn log (done; gaps
  open, FND-7a, FND-5, FND-2); 9 no `E:\sdk` defaults (done, FND-10); 10 one clangd restart per profile switch
  (done, and its regression above fixed); 11 autosave spares every caret, the `main` marker runs the owning project
  (done); 12 Linux process list skips kernel threads, prefers the executable's name over `comm`, strips
  " (deleted)" and recognises dotted .NET apphosts (done; test
  `Workbench.ProcParsingNamesProcessesFromTheExecutableAndSkipsKernelThreads`); 13 engine helpers beside a running
  LuaLS (done, `R0Engine.*`); 14 no change needed (the merged tree has the language slice's fix); 15 Settings
  grants and revocations (done); 16 the wait helpers return the evaluation that ended the wait (done).
- **What changed for the user.**
  - Project files are no longer rewritten by regexes on rename, move or delete: the file operation proceeds and a
    warning names the `.vcxproj`/`.csproj` files that still list the path (SLN-6). CMakeLists.txt source edits on
    add, rename and remove show a preview (the - and + lines) and are written only after Apply; Cancel leaves the
    file untouched and says so.
  - Project Properties' Debugging page is read-only (RUN-1), showing the `.vcxproj.user` values.
  - Solution Explorer edits that are not supported (solution folders, filters, existing projects, multi-file
    remove, moves) are disabled up front with the SLN-6 reason as tooltip, instead of failing after a dialog.
  - Renaming or moving an asset moves its `.fmeta` sidecar too, or neither (a taken sidecar name refuses).
  - Save actions spare the line of every caret in every view. The `main` gutter marker runs the C++ project that
    builds the file ("Run 'App'"), or says why it cannot (no owner, several, or a CMake project with more than
    one executable target, RUN-1).
  - FrostEngine projects are recognised by one rule (`.frostproj` or `.feproject`, any ASCII case) for the tool
    window and the Lua defaults.
  - Debug attach has its own trust wording and never cancels a build waiting for trust; with no project open,
    "Attach Once" trusts the program's folder for that attach only (never saved).
  - Language readiness: "Indexing" follows clangd's own progress; "no compile command" is claimed only when
    clangd itself would use its fallback command (its own compile_commands.json / compile_flags.txt search;
    nothing is claimed when a trusted `.clangd` or the user's clangd config names a `CompilationDatabase`);
    language-server metadata sources open read-only from `<profile>/caches/metadata`; a C# metadata result with
    no cache names LTR-6.
  - A CMake profile switch restarts clangd once, after the configure. Trust granted or revoked in Settings follows
    the store without writing to it (a parent grant stays on the parent; a revocation is never undone), runs the
    configure a never-configured folder was waiting for, and restricts clangd at once during a long build.
  - A missing clangd shows "C++ language server unavailable" (once per project) instead of only logging.
  - Opening a configured CMake folder or switching its profile no longer freezes the window while the File API
    reply is read and the CMake tree is built (about half a second for FrostEngine); the tree appears when both
    are done.
  - Cancel Build (and every other cancel or close of a contained process) on Linux ends the commands Ninja
    started, not only Ninja. That covers every process of the child's session: closing an integrated terminal
    (its shell leads a session of its own) also ends the background jobs started in it, `nohup` ones included;
    only a process that calls `setsid` itself survives.
  - A profile switch to a never-configured CMake profile starts its configure at once (Build is refused until it
    ends, as before the reply read moved off the GUI thread), and clangd restarts once, on its new database.
  - Staging: `tools/stage.sh` stages Linux with the bundled LuaLS; `stage.ps1` checks every input before touching
    the destination and removes (or empties) a partial stage after any error. Debug test builds can record every
    child process in a spawn log (`FROST_SPAWN_LOG_DIR`), which the staged-LuaLS exit test uses.
  - Tools: no `E:\sdk` defaults remain in the clangd, lldb-dap and LuaLS searches (FND-10, FROST_SDK only;
    lldb-dap never searches PATH, a security decision documented in `lldb_dap.hpp`). The truth-rule lint joins
    adjacent literals and counts occurrences per entry; the commit-msg hook requires the test-count items.
  - New corpus tier: `tools/corpora.py` (list, fetch, verify, path, root, pin) and `tests/corpus/corpora.lock.json`
    pin FrostEngine-AI-Claude `main` at 8237e1ec; `verify.ps1 -Corpus` / `verify.sh --corpus` run the `corpus`
    label, where a missing corpus or a skip fails.
- **R0 exit acceptance** (PLAN.md section 7, R0): tool ablation (`R0ToolAblation.*`), Go to Definition into a
  library leaving the workspace unchanged (`R0Navigation.*`), untrusted CMake and `.frostproj` folders starting no
  process before the trust grant (`R0Trust.*`), engine helpers beside a running pinned LuaLS (`R0Engine.*`,
  follow-up 13), the staged LuaLS test on both legs (`tools.staged_luals`) and the stage failure tests.
  - **Stall criterion: met on the Windows leg (Debug).** The corpus tier on Windows (`ctest -L corpus`, Debug, the
    slower build): opening the FrostEngine clone recorded one stall over 50 ms (destroying the previous CMake tree
    on the GUI thread): 59 ms on the first fixed tree and 50 ms on the committed tree a73427a, against 552 ms and
    529 ms before; on the final tree (after the second cross review) none over 50 ms. It still starts exactly one
    clangd and negotiates `positionEncoding` utf-8. Cloning it recorded no stall over 50 ms on a73427a and two on
    the final tree, the longest 91 ms (under the 250 ms limit; the number varies from run to run with the
    machine's load). Not measured: the WSL leg
    (no WSL corpus clone yet, owner FND-6b) and a Release build (Debug is the slower configuration; owner CMK-15).
  - **Deviation: the trust criterion's automation endpoint.** The criterion says "through the automation
    endpoint", which does not exist yet (FND-7a, R1). `R0Trust.*` drive `Workbench::openPath`, the call the
    endpoint will make; what the criterion protects (nothing runs before trust, no silent grant) is tested, the
    endpoint route is deferred to FND-7a.
- **Tests replaced or removed (D32).**
  - `Workbench.RenameAndDeleteItemUpdatesCMakeListsVcxprojCsprojAndDirtyTabs` became
    `RenameMoveAndDeleteEditCMakeListsOnlyAfterAPreviewAndNeverMsBuildProjects`. Its part 2 asserted the harmful
    regex rewrite of `Include="app.cpp"` in `.vcxproj` and `.filters`; it now asserts byte-identical project files
    and the SLN-6 warning on rename, move and delete.
  - `WorkbenchClangd.ReadinessFollowsCompileCommandsAndIndexing` asserted a fabricated "no compile command" for a
    file real clangd parses with an inferred command. It was added and replaced inside `r0c/language`, so no test
    on `main` changed; its oracle is now `clangd --check` per file and clangd's own `$/progress`.
  - Changed without weakening: the CMake add test checks the declined preview first and that the written file
    equals the preview; the explorer refusal and NuGet/run-marker tests gained checks; two `stage.ps1` late-failure
    tests use a failing windeployqt as trigger (their old triggers are preflight checks now) and add bracketed
    destinations; `test_verify_scripts` expects `-LE '^(stress|corpus)$'`.
- **Harm register changes.**

  | Harm | Status |
  |---|---|
  | `updatePathInVcxproj` regex rewrite on rename, move and delete (SLN-1) | removed (writes nothing; SLN-6 warning) |
  | CMakeLists.txt source edits on create, rename and delete | guarded (preview, written only on Apply) |
  | Property pages `applyVcxprojPropertiesForConfig` / `applyCsprojProperties` (SLN-8) | open (unchanged) |
  | LocalDebugger* written into the shared .vcxproj by the Debugging page | removed (page read-only, RUN-1) |
  | Refused Solution Explorer edits offered a picker or dialog first | removed (disabled up front, SLN-6) |
  | Missing clangd only logged while C++ features stay silent | removed (notice) |
  | Readiness claimed "no compile command" for files clangd parses (branch-internal) | removed before merge |

- **Open follow-ups** (from the slice reports and the reviews, each with its owning epic; none blocks the merge):
  1. The corpus tier has not run in WSL: there is no WSL corpus clone yet (`python3 tools/corpora.py fetch` in
     WSL), and `verify.ps1 -Corpus` / `verify.sh --corpus` have not run end to end (the Windows corpus tests ran
     through `ctest -L corpus`). `corpora.py fetch` prunes older pins unless `--keep-old`. Owner: FND-6b.
  2. Project (owners in brackets): FileSystemView "Add Existing Folder/Files to Project" still opens a picker and
     then refuses (SLN-6); `writeCMakeListsWithPreview` writes the previewed text without re-reading the file
     after the modal preview, so an external change made meanwhile is overwritten (CMK-10); the
     `updatePathInVcxproj` C# folder notice misses `Include="Sub/x.cs"` when the folder has no separator and has
     no separator-boundary check (SLN-6); run-marker tooltips are not refreshed when the solution or CMake model
     loads (RUN-1); a misplaced test comment above `RenamingOrMovingAnAssetMovesItsFmetaSidecar`, no test of the
     `moveWithSidecar` rollback, deleting an asset leaves its `.fmeta`, folder `.fmeta` files do not move
     (FEC-9a); FrostEngine detection still differs in `project_open_broker.cpp`, `main.cpp` and the `--project`
     routing, which accept only `.frostproj`, not `.feproject` (FEC-3); the other property pages still write
     project files by regex (SLN-8, harm register).
  3. Attach to Process on Linux: under the default Yama policy (`ptrace_scope = 1`) attaching to a process that
     did not opt in fails with lldb-dap's "Trying to resume but the async thread is dead", in the product, not
     only in the test. It should read `/proc/sys/kernel/yama/ptrace_scope` and say why and how
     (`PR_SET_PTRACER`, the sysctl, CAP_SYS_PTRACE). Owner: DBG-1.
  4. Language: `openReadOnlyLocation` makes only the current view read-only (LTR-6).
  5. Absence checks with fixed settle windows (they synchronise nothing, but under load they can miss a late
     event): `fallbackAgreesWithClangd` 3 s, `R0Trust` 3 s, `R0ToolAblation` 1.5-2 s, the spawn tests' 2 s "no
     late restart", the new cancel test's 10 s. Owner: FND-6 (event-based probes in the real-tool harness).
  6. Tooling: spawn-log session names can collide within one millisecond, its start time is taken after launch and
     the image is hashed before it, non-UTF-8 path bytes make the JSONL invalid (FND-7a, evidence format);
     `stage.ps1` copies the managed folders through wildcard paths (FND-17); the commit-msg hook does not require
     both legs' records (FND-2); the fabricated-result lint misses `return {...}` (FND-5). Recorded deviations:
     lldb-dap never searches PATH; the Linux stage loads Qt through the SDK RUNPATH (TODO(M5)); the spawn log
     hashes the whole image in memory; `FROST_ENABLE_SPAWN_LOG` is on in every Debug build with tests.
  7. Acceptance: the "C++ language server unavailable" notice also fires for Lua-only and `.frostproj` folders and
     its per-root guard is never cleared (CPP-1); `R0Trust` CMake asserts at least one cmake launch after the
     grant, not exactly one (FND-8).
- **Verification.** The combined tree is verified with `tools\verify.ps1 -Quick` on both legs (Windows and WSL);
  the real summary line is the `Verified:` footer of the `r0/close` head commit, which records this tree. The
  corpus tier ran separately on Windows on the final tree (`ctest -C Debug -L corpus`, `FROST_CORPORA_ROOT` from
  `tools/corpora.py root`): both `CorpusFrostEngine` tests passed, with the stall numbers above. Not merged to
  `main` and not pushed yet.

## 2026-11-07: R0 integration (FND-1, FND-3 harm wave, FND-9a/13 + LUA-1, FND-5/2/4/15)

- **Merged into `r0/integration`** (each slice was implemented in its own worktree, then re-tested and approved
  by an independent reviewer with no blockers): `r0/fnd-1-green-head`, `r0/fnd-3a-project-dialogs`,
  `r0/fnd-3b-workbench`, `r0/fnd-3c-language`, `r0/fnd-9a-13-lua-1`, `r0/fnd-5-4-15-2`. Two trivial conflicts
  (an include list, a CMake comment). The temporary "FND-3 harm, removed at integration" lint allowances
  were deleted; frost-lint is clean without them.
- **Integration fixes** (`r0/integration-fixes`, from the independent review of the combined tree):
  - The keymaps still bound the removed `window.services`, which failed the new keymap coverage test on
    both legs; the three entries are deleted (Alt+8 stays Unit Tests through the module default).
  - FND-3 started clangd restricted in untrusted folders and FND-9a stopped restarting it on an unchanged
    CMake model, so trusting a configured CMake folder left clangd restricted for the session. The running
    clangd's trust is now part of the restart check, and the trust grant restarts it once
    (`WorkbenchClangdSpawn.TrustingAConfiguredFolderRestartsTheRestrictedClangdOnceInFullModeAndRevokingRestrictsIt`, real cmake
    and clangd).
  - The compound run group in Run/Debug Configurations is disabled with a RUN-5 tooltip instead of
    offering a launch that only reports it is unavailable; "NuGet Package Manager" is now "NuGet
    Packages" and the IL/assembly window title says it is unavailable.
  - A CMake or plain-folder clangd also follows trust granted or revoked by other routes (Settings, the
    Attach prompt, revocation) through the 1 s trust watch. Neither the watch nor the trust dialog restarts
    clangd while a CMake configure runs (the grant itself resumes one), so a trust grant that configures a
    never-configured folder restarts clangd once
    (`WorkbenchClangdSpawn.TrustingAnUnconfiguredFolderRestartsClangdOnceOnTheNewDatabase`).
  - The LuaLS and managed-server lifecycle callbacks refresh the Structure only when the current file is
    theirs; before, a LuaLS state change cancelled a Structure request clangd was answering for a C++ file.
  - Attach to Process listed no processes on Linux (the function had no Linux path, also on `main`); it
    now walks `/proc`. The WSL leg had failed two Workbench tests on it.
  - The pinned LuaLS is now found by default, so every trusted open in the workbench test rig started a
    real LuaLS beside the processes the test scripted or counted (three launch-count failures). Rigs now
    search for no LuaLS unless the test asks;
    `WorkbenchLua.DefaultSearchStartsThePinnedLuaLs` covers the product's default search.
  - The keymap goldens were regenerated without `window.services` (216 -> 215 actions).
  - The workbench rigs' `waitFor` evaluated its condition once more after the loop ended, so a state that
    another thread changed in between (here a CMake configure starting again) turned a reached condition
    into a failure in well under the timeout (`WorkbenchCMake.TargetSurvivesRefreshAndReopenAndFallsBackWhenRemoved`
    on WSL, 1.2 s of a 60 s wait). It now returns the evaluation that ended the wait.
- **What changed for the user.**
  - Unit Tests lists tests found in source as "Discovered, not run"; every run button is disabled (RUN-7).
  - NuGet is a read-only list of the project's PackageReferences (LTR-7); ASM/IL views are disabled with reasons.
  - Configuration Manager, Run/Debug Configurations and project references are read-only; solution and
    project membership edits other than single-file add/remove (through ProjectHost) are refused (SLN-6).
  - Attach to Process asks for trust; compound launch is disabled (RUN-5); git clone runs off the GUI thread.
  - Save actions now run on autosave too (caret lines spared). With this repository's `.editorconfig`
    (`trim_trailing_whitespace = true`) every other line is trimmed on autosave.
  - "Debug Lua (experimental)" is gone until FER-8; the FrostEngine tool window appears only for
    `.frostproj`/`.feproject` projects; engine errors show the engine's code and a redacted message.
  - Decompiled/hover-synthesized sources, text-hack refactorings and text-counted Code Vision are gone;
    clangd tweaks and the include cleaner are used instead, the rest are disabled naming REF-6..REF-9.
  - One clangd per project open, LSP 3.17 positionEncodings; clangd in untrusted projects runs restricted.
  - LuaLS 3.19.1 is pinned, bootstrapped (Windows and WSL) and staged on Windows; its tests fail instead of
    skipping when it is missing. The stage fails without its bundled tools and writes a symbol archive.
  - New gates: truth-rule lint (fabricated results, synthesized tool output, parity claims), a test ratchet,
    and the verify-stamp commit-msg hook (`git config core.hooksPath tools/hooks`).
- **Harm register (FND-3; D32), current.**

  | Harm | Status |
  |---|---|
  | Unit Tests window invents pass/fail, durations, output; a test asserts them | removed (test replaced) |
  | NuGet constant catalogue; regex NuGet writers | removed (read-only Installed list) |
  | IL viewer placeholder; ASM via QProcess with a hard-coded `-std` | removed (both disabled: CPP-3, LTR-3) |
  | Decompiler writes synthetic source into the workspace; hover-text C++ projection | removed |
  | Text-hack refactorings, line-sorting Optimize Includes, codegen text fallbacks | removed (clangd or disabled, REF-6..9) |
  | Code Vision text-counted usages, fixed "implementations" | removed (git author lens kept) |
  | Silent trust grants on Attach to Process and compound launch | removed |
  | Services window alias | removed (the stale `window.services` keymap entries were deleted at integration) |
  | Settings toggles shown but not applied (trim, final newline, confirm exit, reopen last, detect indentation) | removed (applied or hidden) |
  | Engine helper 15 s blanket deadline; hidden engine errors | removed (per-method deadlines, real codes) |
  | Regex solution/project edits (SLN-1) | partly guarded: membership edits refused. Still text/regex writers: `updatePathInVcxproj` on rename, move and delete; the property pages `applyVcxprojPropertiesForConfig` and `applyCsprojProperties` (SLN-8); and the CMakeLists.txt source edits on create/rename/delete (`add`/`rename`/`removeSourceInCMakeLists`) |
  | LocalDebugger* written into the shared .vcxproj | partly removed: Run/Debug Configurations is read-only, the Project Properties Debugging page still writes them |
  | 3-way merge Apply writing marker text and git-adding it | guarded |
  | clangd honouring `.clangd`/`--query-driver` in untrusted projects | guarded (restricted mode; trust granted or revoked by any route restarts clangd with the matching flags) |
  | Updater overwrites the live install without rollback | guarded by policy (auto-updates frozen, D38) |

  Tests removed or inverted with their feature (D32 or spec change): the fake Passed/Failed counts; the regex
  NuGet and solution-edit round trips (replaced by parse and refusal tests); 21 WorkbenchEngine Lua-debug tests
  and 2 EngineAutomation `script.debug.*` tests (feature removed until FER-8); the decompiler test (replaced by
  two metadata-cache tests); the Code Vision count expectations; the run-marker count 3 -> 1; the LSP
  `offsetEncoding` offer (spec change, FND-9a). Every missing-LuaLS skip became a failure. One skip became a pass
  on a synthetic fixture: without `FROST_TEST_LUA_API`, `LuaLsE2E.CompletesGeneratedFrostEngineApi` and
  `WorkbenchLua.TrustGateAndGeneratedApiReachEditor` use a hand-written stand-in API, so the engine-generated
  API is only exercised when that variable is set (FEC-10a covers it with the pinned corpus).
- **Verification.** Merged to `main` as 03c3733 (pushed) after four combined runs; the last one:
  `Verified: win debug 3167/3195 (28 skipped, 1 disabled), wsl debug 2981/3038 (57 skipped), format ok,
  frost_lint ok, licensecheck ok, featurecheck ok, ratchet ok`. Skips are environment-gated: the real
  FrostEngine/Unity/managed end-to-end tests, symlink tests, the RHI device, MSBuild and the Windows-only
  clangd/vcxproj tests on Linux, watcher performance and the update-process probes; RealPty's Claude probe
  is disabled. The verify-stamp hook is installed in this clone (`core.hooksPath tools/hooks`).
- **Open R0 follow-ups** (from the reviews; next slice wave):
  1. TrustPurpose for debug attach: cancelling the attach prompt can cancel a build waiting for trust.
  2. Project Properties Debugging page: stop writing LocalDebugger* into the shared project (read-only, RUN-1).
  3. Dead code: `EngineIntegration::luaReservationPending()` is constant false but still checked in
     `workbench.cpp` and `workbench_project_edit.cpp`. FrostEngine detection differs: the tool window
     accepts `.frostproj`/`.feproject`, LuaLS defaults only `.frostproj` (`lua_config.cpp`).
  4. Wire `LanguageServices::metadataCacheDir`, `readiness` and a read-only `openReadOnlyLocation` in src/app;
     name LTR-6 when a C# metadata result has no cache.
  5. Refuse or route `updatePathInVcxproj` (regex writer on rename, move and delete); move `.fmeta` siblings on
     rename/move.
  6. Disable refused explorer actions up front instead of after their dialogs.
  7. stage.ps1: check symbols before populating the destination; Linux staging of LuaLS.
  8. Lint: join adjacent literals for the tool-output rule; per-entry occurrence counts; footer check must
     require the test-count items. Spawn log (IProcessLauncher decorator) is not implemented.
  9. E:\sdk defaults in `lldb_dap.cpp`, `clangd_locator.cpp`, `lua_config.cpp` (FND-10).
  10. Profile switch still starts clangd about 3 times.
  11. Autosave trimming spares only the primary caret's line; the `main` gutter marker runs the startup
      project, not necessarily the one that owns that `main`.
  12. Linux process list: skip kernel threads (no `exe`, empty `cmdline`), prefer the `exe` basename over
      the 15-byte `comm`, strip " (deleted)", and match dotted .NET apphost names.
  13. No test runs FrostEngine engine helpers beside a running LuaLS.
  14. Intermittent, cause open: `WorkbenchStructure.ClangdRestartChangesEncodingAndRefreshes` failed twice
      under load, both times at its last 20 s wait for the "new" Structure after the fake server's restart,
      after the server had received the request. The first failure had a real LuaLS running in the rig;
      the second came after the rig stopped starting LuaLS, so LuaLS is not required for it. The managed
      server also starts for any trusted folder when dotnet and the server are found, and its lifecycle
      events took the same path. The suspected mechanism, another server's lifecycle event cancelling the
      clangd Structure request, is fixed above for both; unproven. It
      passed in about 60 later runs, including two full Windows suites and parallel stress, also with
      diagnostics on the Structure reply check. The test is not changed or weakened.
  15. clangd trust, last review nits: a revocation during a long build leaves clangd in full mode until the
      build ends (the watch waits for an idle CMake service); a grant through Settings goes straight to the
      trust store, so a never-configured folder gets no configure-on-open (consider calling
      `CMakeService::trust` from the watch on a grant).
  16. The other `waitFor` helpers (`tests/lang/fake_server.hpp`, `tests/sched`, `tests/diag`) may share the
      old trailing evaluation fixed in the workbench rig.

## 2026-11-07: Audit, Roadmap v2 (R-ladder) and definition of done v2

- **Audit of ec3d580.** Eleven area analysts each had their claims re-checked in code by a skeptic, and an
  empirical leg built the tree and ran the tests. Findings:
  - The foundation is solid.
  - The 2026-11-04..06 parity layer is thin and partly fabricated: the Unit Tests window invents results, NuGet is
    a constant list, the IL viewer is a placeholder, the decompiler writes into the workspace, refactorings are
    text hacks, and Code Vision counts usages by text.
  - HEAD has 5 deterministic failures: `ctest` gives 3111/3152 passed, 5 failed, 35 skipped and 1 disabled.
  - The user's logs show 145 UI stalls over 50 ms in 5 days, and LuaLS is not bundled.
  - Estimated readiness: about 22% of CLion and 13% of Rider.
- **Roadmap v2.** The user decided the order C++ > Lua > FrostEngine > later tiers and accepted every
  recommendation (PLAN.md section 9, D30-D41).
  - ADR 0077: the R-ladder, R0..R19 (PLAN.md section 7, "Roadmap v2"), with 226 epics in PLAN.md Appendix C. About
    402u reach the C++/Lua/FrostEngine 1.0 and about 508u cover everything.
  - ADR 0078: definition of done v2 (truth rule, real-tool acceptance, independent review that re-runs the tests,
    mandatory footer). CLAUDE.md is updated to match.
  - The feature-first phase (ADR 0031) has ended.
- **Working files** (outside the repository): `E:\FrostBuilds\orchestration\roadmap-2026-11-07\` holds ROADMAP.md
  plus the raw audit and roadmap JSON.
- **Harm register (FND-3; D32).** Each harm is removed or guarded by its owning slice. (Superseded by the
  register in the R0 integration entry above.)

  | Harm | Where | Owner | Status |
  |---|---|---|---|
  | Unit Tests window invents pass/fail, durations and console output; a test asserts them | `src/app/src/project_properties_dialog.cpp` (executeTestIndices), `tests/app/workbench_test.cpp` | FND-3 | open |
  | NuGet "manager" is a constant list of 8 packages | `project_properties_dialog.cpp` (kCatalog) | FND-3 | open |
  | IL viewer placeholder | `project_properties_dialog.cpp` | FND-3 | open |
  | Decompiler writes synthetic source into the workspace | `src/ui/lang/src/language_controller.cpp` | FND-3 | open |
  | Text-hack refactorings (Inline, Move, Change Signature, Extract, Optimize Includes/Usings) | `language_controller_refactor.cpp` | FND-3 | open |
  | Code Vision usages counted by text; fixed "implementations" label | `src/ui/lang/src/editor_insight_binding.cpp` | FND-3 | open |
  | Silent trust grants on Attach to Process and compound launch | `src/app/src/workbench.cpp` | FND-3 | open |
  | Services window duplicates the Unit Tests toggle | `workbench.cpp` | FND-3 | open |
  | Settings toggles shown but never applied | settings pages | FND-3 | open |
  | FrostEngine request helper kills calls at 15 s; engine errors hidden | `engine_request_helper.cpp`, `engine_automation.cpp` | FND-3 | open |
  | Updater overwrites the live install without rollback | updater | FND-11 (auto-updates frozen, D38) | guarded by policy |

- **Next.** R0:
  1. FND-1 (green HEAD) is in progress on `r0/fnd-1-green-head`.
  2. Then three tracks in parallel: the FND-3 harm wave; FND-5, FND-15 and FND-4; FND-9a, FND-10, FND-13 and LUA-1.
  3. UX-1 after FND-3, and FND-2 at any time.
- **Blockers / questions.** None open; all D30-D41 decisions were answered on 2026-11-07.

## 2026-11-04: Rider 1:1 parity vertical slice (Editor selection/occurrences/column mode/zoom/guides, Explorer Rename & Delete, and Navigation/Search Everywhere/Bookmarks/TODO)

- Completed a three-track Rider 1:1 parity vertical slice across Editor (`EDIT-01`, `EDIT-02`, rows 38, 39,
  251, 253), Project/File Explorer (`continue.txt` #5, `CPP-03`, rows 6, 31), and Navigation/Tool Windows
  (`NAV-01`, `NAV-02`, `SHELL-02`, rows 76, 77, 82, 92, 93, 115):
  - **Track A — 1:1 Rider Editor Features**:
    - Implemented `Extend Selection` (`editor.extendSelection`, `Ctrl+W`) and `Shrink Selection`
      (`editor.shrinkSelection`, `Ctrl+Shift+W`) with syntactic/lexical expansion (`SyntaxTree::enclosingRanges`,
      word, quote/bracket interior & exterior, line, and full document) and per-editor shrink history stack.
    - Implemented multi-caret occurrence selection: `Select Next Occurrence` (`editor.selectNextOccurrence`,
      `Alt+J`), `Unselect Occurrence` (`editor.unselectOccurrence`, `Alt+Shift+J`), and `Select All Occurrences`
      (`editor.selectAllOccurrences`, `Ctrl+Alt+Shift+J`).
    - Implemented `Toggle Case` (`editor.toggleCase`, `Ctrl+Shift+U`) using `utf8proc` Unicode case mapping.
    - Implemented `Column Selection Mode` (`editor.toggleColumnMode`, `Alt+Shift+Insert`) and `Alt+Drag`
      rectangular box selection, plus `COL` indicator in the status bar.
    - Added `Ctrl+Wheel` editor font zoom (`resetFontZoom`), vertical indent guides
      (`editor.showIndentGuides`), visible whitespace markers (`editor.showWhitespace`), and
      `MarkerSeverity::Bookmark` gutter markers.
  - **Track B — Explorer File/Folder Rename, Delete & Context Menu Parity**:
    - Added `Rename...` (`file.rename`, `F2` / `Shift+F6` / context menu) and `Delete...` (`file.delete`,
      `Delete` / context menu) across `FileSystemView`, `SolutionExplorer`, `ui::Workbench`, and
      `app::Workbench`, plus `Open Containing Folder` and `Open in Terminal` in `FileSystemView`.
    - Added `SaveManager::renameDocument` and `IFileSystem::rename` / `remove` / `removeAll` so renaming a
      file or folder rebinds open editor tabs, `DocumentRegistry`, `SaveManager` (preserving unsaved dirty
      buffer state), `SessionStore`, `RecentFiles`, `RecentLocations`, `NavigationHistory`, `Bookmarks`,
      `lastEditLocation` (including closed files inside a renamed directory), and LSP (`didClose` old URI /
      `didOpen` new URI), while deleting an open dirty file or folder closes affected tabs cleanly without a
      save prompt.
    - Automatically updates `CMakeLists.txt` target source lists, `.vcxproj` / `.vcxproj.filters`, and
      `.csproj` / `SolutionModel` on file or folder rename and delete.
  - **Track C — 1:1 Rider Navigation, Search Everywhere Tabs, Go to Class, Switch Header/Source, Last Edit Location, Bookmarks & TODO Tool Window**:
    - Added category tabs (`All`, `Classes`, `Files`, `Symbols`, `Actions` cycled via `Tab` / `Shift+Tab`)
      and workspace symbol integration to `Search Everywhere` (`search.everywhere`, `Double Shift` / `Ctrl+T`).
    - Added `Go to Class...` (`navigate.gotoClass`, `Ctrl+N`) in `LanguageController` filtering workspace
      symbols to class-like types (`Class`, `Struct`, `Interface`, `Enum`, `Namespace`).
    - Added `Switch Header/Source` (`navigate.relatedFiles`, `Alt+O` / `Ctrl+Alt+Home` / `Ctrl+K, Ctrl+O`) to
      the `Navigate` menu and `kVisualStudioKeymap`, with a UTF-8 project-files and sibling-file fallback when
      LSP is unavailable or returns empty.
    - Implemented `Last Edit Location` (`navigate.lastEditLocation`, `Ctrl+Shift+Backspace`), `Bookmarks`
      (`bookmarks.toggle` `F11`, `bookmarks.show` `Shift+F11`, `bookmarks.next`, `bookmarks.previous` with
      gutter markers), and the `TODO` Tool Window (`window.todo`, scanning project files for `TODO` and
      `FIXME` comments and navigating on activation).
- Independent review by subagent `488bfa07-6049-4ba7-a9b1-28522f938263` inspected the full diff against `main`;
  all four findings (pure UTF-8 `splitPathParts` in `findRelatedProjectFile`, `pos = tagStart` and `.csproj`
  support in `updatePathInVcxproj`, directory-child path remapping in `notifyPathRenamed`, and header cleanup)
  were resolved and covered by tests.
- Combined verification (`tools/verify.ps1`) passed on both platforms:
  `Verified: win debug 3098/3133 (35 skipped, 1 disabled), wsl debug 2914/2976 (62 skipped), wsl tsan-quick not-run (off by default), wsl tidy not-run (off by default), wsl licensecheck ok, format ok, frost_lint ok, licensecheck ok, featurecheck ok, tidy not-run (off by default)`

## 2026-11-04: Beta 4 C# `.slnx`/`.sln` solution hierarchy, bundled LSPs & debuggers, and 1:1 Rider Find/Replace bar keyboard behavior

- Resolved three user-reported Beta 4 issues across C# solution hierarchy, bundled language
  servers/debuggers on standalone PCs, and Rider-faithful editor Find/Replace keyboard routing:
  - **C# `.csproj` Solution Hierarchy in `.slnx` and `.sln` (`SolutionModel` & `SolutionExplorer`)**:
    - Added `readCsproj` and `addCsprojTree` in `src/project/src/solution_model.cpp` so C# `.csproj`
      projects in `.slnx` and `.sln` solutions load as full `NodeKind::Project` trees instead of
      `NodeKind::UnsupportedProject` (`"not supported yet"`).
    - Parses SDK-style and MSBuild `.csproj` XML (`<ProjectGuid>`, `<EnableDefaultItems>`,
      `<EnableDefaultCompileItems>`, `<ProjectReference>`, `<Folder>`, `Include`/`Remove`/`Link`
      items), recursively populates `NodeKind::Filter` folder nodes (with `.path` set to the
      on-disk folder path) and `NodeKind::File` nodes while excluding `bin`, `obj`, `node_modules`,
      `TestResults`, `packages`, `artifacts`, `.`-prefixed folders, nested project directories, and
      project/solution metadata files, and resolves `<ProjectReference>` dependencies in
      `resolveDependencies`.
    - Updated `SolutionTreeModel` to recognize `.cs`, `.csx`, and `.lua` code file icons, and
      updated `SolutionExplorer::currentDirectory` / `createContextMenu` to resolve `NodeKind::Filter`
      nodes with non-empty `.path` so `New > File...` and `New > Folder...` target the selected C#
      subfolder and reload the C# solution model immediately.
    - Updated `DotNetConsole` and `DotNetClassLibrary` project templates in
      `src/app/src/workbench_project.cpp` to also generate `<name>.slnx` and open the solution via
      `openSolution`.
  - **Bundled LSPs & Debuggers and Auto-Discovery on Standalone PCs**:
    - Updated `src/lang/src/clangd_locator.cpp`, `src/debug/src/lldb_dap.cpp`, and
      `src/lang/src/lua_config.cpp` to search relative to the running `frost` executable directory
      (`<exeDir>/llvm-23.1.4/bin`, `<exeDir>/lldb-23.1.4/bin`, `<exeDir>/lua-language-server/bin`,
      `<exeDir>/bin`, `<exeDir>`) in addition to environment variables, SDK roots, and `PATH`.
    - Updated `src/app/src/workbench_managed.cpp` and `src/app/src/workbench_managed_debug.cpp` so
      `dotnet` is discovered via `tools.managed.dotnet.path`, `DOTNET_ROOT`, `<appDir>/dotnet`,
      `<FROST_SDK>/dotnet`, `%ProgramFiles%/dotnet/dotnet.exe` (Windows) / `/usr/share/dotnet/dotnet`
      (Linux), and `PATH` (`QStandardPaths::findExecutable("dotnet")`), `CSharpLanguageServer.dll`
      falls back to `<appDir>/managed/CSharpLanguageServer.dll` when `<FROST_SDK>/managed` is absent,
      and `DOTNET_ROLL_FORWARD=LatestMajor` is passed to the managed language server.
    - Updated `tools/stage.ps1` to bundle `llvm-23.1.4` (`bin/clangd.exe` + `lib/clang` resource
      headers), `lldb-23.1.4` (`bin/lldb-dap.exe`, `bin/liblldb.dll`, `bin/lldb-argdumper.exe`),
      `managed/` (`CSharpLanguageServer.dll` + dependencies), and `FrostManagedDebug/`
      (`adapter/netcoredbg.exe`, `adapter/ManagedPart.dll`, `PdbGuard/PdbGuard.dll`) into Release
      staged builds.
  - **1:1 Rider Editor Find/Replace Bar & Go to Line Keyboard Routing**:
    - Updated `ShellWindow::actionContext()` (`src/ui/shell/src/shell_window.cpp`) so child
      `QLineEdit` controls hosted inside an `EditorView` (`EditorFindBar` and `GoToLinePopup`) report
      `ContextKey::TextFieldFocus` instead of `ContextKey::EditorFocus`, preventing
      `ShortcutDispatcher` from routing `Enter`, `Up`, `Down`, `Backspace`, `Delete`, `Ctrl+V`, or
      `Ctrl+A` to `editor.*` actions that mutate the underlying document selection.
    - Updated `EditorFindBar` (`src/ui/editor/src/find_bar.cpp`) and `GoToLinePopup`
      (`src/ui/editor/src/go_to_line.cpp`) event filters to handle both `QEvent::ShortcutOverride`
      and `QEvent::KeyPress` for `Enter`/`Shift+Enter`, `F3`/`Shift+F3`, `Down`/`Up` match stepping,
      `Escape`, `Ctrl+F`, `Ctrl+R`/`Ctrl+H`, and Rider toggle/replace mnemonics (`Alt+C`, `Alt+W`,
      `Alt+X`, `Alt+P`, `Alt+A`), and guarded `EditorView` `Tab`/`Backtab` handling so `Tab` cycles
      between Find and Replace inputs.
- Independent review by subagent `d6f4122d-70c4-4bae-99c4-29102f0ea9da` inspected all 22 modified
  files and verified all new and updated unit tests with zero blocking issues.
- Combined verification passed on both platforms:
  - Windows: `3097/3122` passed (`25` skipped, `1` disabled), `0` failed; `format ok`,
    `frost_lint ok`, `licensecheck ok`, `featurecheck ok`.
  - WSL Ubuntu 24.04: `2914/2965` passed (`51` skipped), `0` failed; `licensecheck ok`.
- Portable beta restaged at `E:/FrostBuilds/beta/FrostIDE-2026.11.04-beta.4/frost.exe` and
  `E:/FrostBuilds/beta/FrostIDE-2026.11.04-beta.4.zip` with bundled `clangd`, `lldb-dap`,
  `CSharpLanguageServer`, and `FrostManagedDebug`.

## 2026-11-04: Beta 4 project/file creation, Visual Studio & .NET templates, RHI fix, and Visual Studio keymap mode

- Implemented the project and file creation workflows prioritized in `continue.txt`, expanded
  project templates across CMake, Visual Studio (`.sln`/`.slnx`), and `.NET/C#`, fixed the
  Direct3D 11 RHI window reload when opening the first file, and added a Rider-style Visual
  Studio keymap mode:
  - **Direct3D 11 RHI Window-Reload Fix (`ShellWindow` & `EditorView`)**:
    - Hosted a persistent 1x1 Direct3D 11 `QRhiWidget` backing anchor (`rhiBackingAnchor`) in
      `ShellWindow::buildCentral` on Windows desktop sessions so Qt creates the top-level
      `HWND` with a `Direct3DSurface` up front at startup instead of destroying and recreating
      the top-level window when the first `RhiEditorViewport` editor tab is opened.
    - Updated `EditorView::selectRenderer` to attach `RhiEditorViewport` immediately when
      `chooseEditorBackend` selects `EditorBackend::Rhi` instead of painting Frame 1 on a
      raster `QWidget` viewport and swapping viewports via a queued post-paint callback.
  - **New File (`file.new` / `Alt+Insert`) & New Folder (`file.newFolder`)**: wired through
    `File` menu, `FileSystemView` context menu, `SolutionExplorer` context menu, and
    `ui::Workbench` / `app::Workbench`. Validates single-segment relative names (`..`,
    separators, Windows device names and invalid characters rejected), creates files/folders
    via `io::LocalFileSystem`, opens created files in the editor, and selects created items
    in `FileSystemView` via `selectWhenAvailable` once the background scan completes.
  - **Save As (`file.saveAs`)**: wired through `File` menu and action system into
    `SaveManager::saveAs`, updating `DocumentRegistry::renamePath`,
    `DocumentEditorFactory::renamePath`, `EditorTabGroup::renamePath` (including tab tooltip),
    `DocumentEditorView::setPath`, `EditorView::setPath`, `EditorSettingsBinding::setPath`,
    `EditorChangeMarkers`, git status, and LSP (`didClose` old URI / `didOpen` new URI for
    clangd, managed, and Lua) without creating duplicate tabs. Provides the UI escape hatch
    when saving an EFS-encrypted or NTFS object-ID file is refused under ADR 0076.
  - **New Project (`file.newProject`)**: accessible from the Welcome screen (`New Project...`),
    `File > New Project...`, toolbar project switcher menu, and command palette. Supports 10
    templates with live path preview, atomic rollback on failure, and immediate opening:
    - `CMakeExecutable`: C++ Console App (CMake `CMakeLists.txt` + `main.cpp`)
    - `CMakeStaticLibrary`: C++ Static Library (CMake `CMakeLists.txt` + header + source)
    - `CMakeSharedLibrary`: C++ Shared Library (CMake `CMakeLists.txt` + export header + source)
    - `VsCppConsole`: C++ Console App (Visual Studio `.sln` + `.vcxproj` + `.vcxproj.filters` + `main.cpp`)
    - `SlnxCppConsole`: C++ Console App (Visual Studio `.slnx` + `.vcxproj` + `.vcxproj.filters` + `main.cpp`)
    - `VsCppStaticLibrary`: C++ Static Library (Visual Studio `.sln` + `.vcxproj` + `.vcxproj.filters` + header + source)
    - `VsCppDynamicLibrary`: C++ Dynamic Library (Visual Studio `.sln` + `.vcxproj` + `.vcxproj.filters` + DLL export header + source)
    - `DotNetConsole`: .NET Console App (C# SDK-style `.csproj` targeting `net10.0` + `Program.cs`)
    - `DotNetClassLibrary`: .NET Class Library (C# SDK-style `.csproj` targeting `net10.0` + `Class1.cs`)
    - `EmptyFolder`: Empty Folder workspace
  - **Build Target Membership**: reuses `SolutionExplorer`'s `.vcxproj` `Add New File...`
    (`createNewProjectSource`) flow for MSBuild solutions, and posts an actionable
    notification (`Add to CMakeLists.txt`) for CMake projects that inserts the relative path
    into the first `add_executable` / `add_library` target via `project::scanCMakeSyntax`.
  - **Visual Studio Keymap Mode (`visual-studio`)**: added built-in `visual-studio` keymap
    alongside `intellij` in `frost::input` (`F5` debug, `Ctrl+F5` run, `F9` toggle breakpoint,
    `F10`/`F11`/`Shift+F11` step, `Ctrl+Shift+B` build solution, `F7` build project, `F12`
    go to declaration, `Shift+F12` find usages, `Ctrl+,` search everywhere, `Ctrl+K, Ctrl+C` /
    `Ctrl+K, Ctrl+U` comment, `Ctrl+K, Ctrl+D` format), registered in `keymap.id` enum schema
    and exposed the Keymap scheme selector (`setting.keymap.id`) in `Settings > Keymap`.
- Independent review by subagent `d6f4122d-70c4-4bae-99c4-29102f0ea9da` inspected all modified
  files and tests across both passes; all findings (including `QEvent::Resize` before
  `QEvent::Show` for offscreen RHI fault hooks in `EditorView::viewportEvent` and
  `rhiBackingAnchor` placement under `m_tabs` in `ShellWindow::buildCentral`) were resolved
  and verified.
- Combined verification passed on both platforms:
  - Windows: `3093/3118` passed (`25` skipped, `1` disabled), `0` failed; `format ok`,
    `frost_lint ok`, `licensecheck ok`, `featurecheck ok`.
  - WSL Ubuntu 24.04: `2910/2961` passed (`51` skipped), `0` failed; `licensecheck ok`.
- Portable beta staged at `E:/FrostBuilds/beta/FrostIDE-2026.11.04-beta.4/frost.exe`.
  Private-desktop `--selftest` passed (`exit code 0`). Application DLL SHA-256:
  `FB98B0D6EBBF0A700326242417A706EF19E93A29E44FE46DBD957E9BE99DFA50`.
- Next: user testing of beta 4. Unfinished worktrees (`Rename`, rich CMake target management,
  Unity launch ownership) remain untouched for future slices.

## 2026-11-04: Handoff for another AI

- User requested continuation notes focused on a good working beta, including project
  and file creation. Wrote local `continue.txt`, backed up to
  `E:/FrostBuilds/orchestration/frostide-handoff-20261104.txt`, with beta 3 provenance,
  shipped/missing functionality, recommended creation workflow priorities, source
  entry points, unfinished worktree caveats, verification commands and save limitations.
- Captured current worktree heads/status counts in
  `E:/FrostBuilds/orchestration/frostide-worktrees-20261104.json`. Dirty drafts remain
  untouched. Old orchestration handoffs contain obsolete live-job/preview status.
- Implementation remains at main/origin/main `5fea365`; no product changes, builds or
  new feature work were performed for this handoff. Notes are local documentation
  changes. Next: implement and verify a narrow New File/Save As/New Project workflow;
  these features are still missing from beta 3, and the priority order is a proposal.

## 2026-11-04: Beta 3 File System tree refresh fix

- User reported beta 2 repeatedly undoing scroll/collapse in the File System pane
  after opening D:/dev/FrostEngine-AI-Claude as a CMake project. Reproduced equivalent
  watcher-driven resets in a synthetic project: ignored log writes reset the model,
  re-expanded a collapsed selected-file ancestor and moved scroll position 30 to 2.
  A second regression reproduced queued restoration undoing a fresh collapse.
- Compare completed file-tree snapshots on the background scan worker and retain
  snapshot identity when visible nodes/search candidates are unchanged. Real updates
  preserve selection without revealing collapsed ancestors and preserve scroll through
  batched expansion. User collapse, scrolling and explicit navigation override pending
  restoration. Snapshot ownership remains immutable and retires on the worker.
- Astra reviewed the five-file source change, including coroutine lifetime and root
  switching. All 33 focused WorkbenchTest cases passed, including new asynchronous
  unchanged/changed scan and navigation-during-restoration regressions. The four new
  cases also passed on a private native Windows desktop. Original project files were
  not modified.
- Watcher traffic still triggers background scans; this fix prevents needless model
  resets and navigation rollback. Scan scheduling optimization is outside this change.
- Verification exposed stale queued configuration notifications: a full-run diagnostic
  recorded six evaluations where four were expected. A deterministic BuildController
  regression proved that an old callback replayed a superseded selection. Reject callbacks
  that disagree with the backend's current selection; keep valid service-side changes.
  Astra approved this three-line guard and regression. All 22 related focused cases passed.
  Preserve both earlier full Windows failures and the separate transient Structure restart
  timeout; no shared root cause is claimed for that timeout. Both cases passed in the
  final combined Windows gate.
- Two new test counters now use local QObject contexts to disconnect before teardown.
  The configuration test retains its original condition/timeout and adds failure details.
- Final combined verification of tree `7b0d72086296c44e594329a8950cad7de27e3203`
  passed: Windows 3083/3109 (26 skipped, one disabled), Linux 2901/2952 (51 skipped),
  zero failures. Windows format/lint/licence/feature checks and Linux licence check passed.
  Astra approved the tree fix, test lifetime/diagnostic follow-up, and configuration guard.
- Portable beta: `E:/FrostBuilds/beta/FrostIDE-2026.11.03-beta.3/frost.exe`.
  Restaged after the configuration guard; private-desktop packaged startup passed.
  Application DLL SHA-256: `FCC02DD0E8DCF9933F08748AC6E0A2CD609BF188A62CB643A87EEBCABF9CB31E`.
  Source archive, final full logs and earlier failure evidence are retained under
  `E:/FrostBuilds/orchestration/beta3-*`; package `build-info.json` records provenance.
- Next: user testing of beta 3. Beta 1 save limitations remain; New Project and New File
  remain unimplemented. No SDK changes or original-project edits. Feature-first deferrals
  (sanitizers, fuzz/stress, performance gates and goldens) remain unchanged.

## 2026-11-03: Disk cleanup and File/Edit click fix

- User requested removal of obsolete FrostIDE files. Inventoried the repository,
  linked worktrees and E:/FrostBuilds; removed 54 clean worktrees whose HEADs are
  ancestors of main, plus 59 superseded preview folders. Rechecked clean status and
  ancestry before each worktree removal. No branch history or unmerged source was
  deleted. Root build, SDK, current beta and independent evidence remain available.
- Removed paths occupied 98.31 GiB; E: free space increased from about 38.2 GiB to
  136.4 GiB. Ignored nonbinary files, logs, scripts, notes and old preview metadata
  were archived and ZIP-verified before removal. Inventory, per-path deletion log
  and archive hashes: `E:/FrostBuilds/cleanup-20261103/`. Earlier progress links to
  removed preview binaries/worktrees are historical; their source remains in Git,
  and retained notes are indexed by `removed.json`. Unmerged worktrees are retained.
- User reported File/Edit accepting clicks only after opening another menu. A new
  regression reproduced both menu centers being covered by the unnamed, unopened
  FrostEngine panel. Hide that child until ToolWindowManager adopts it, matching
  the existing Unity panel pattern. The regression now verifies hit targets and
  independent menu clicks before and after showing/hiding the engine panel.
  It failed before the fix and passed afterward, including on a private native Windows
  desktop. Astra independently approved the source change and regression.
- Combined verification of `cbc96bec` passed: Windows 3079/3104 (25 skipped, one disabled),
  Linux 2896/2947 (51 skipped); no failures. Windows format/lint/licence/feature checks
  and native licence check passed. Logs/source archive: `E:/FrostBuilds/orchestration/beta2-*`.
- Updated portable package: `E:/FrostBuilds/beta/FrostIDE-2026.11.03-beta.2/frost.exe`.
  Staging and private-desktop startup selftest passed. DLL SHA-256:
  `9D33AB980A59C00D857AF88740ADB8359CEF41BEE49EFAB4467E79EBF171949E`.
  README/build-info record scope and provenance. The user's running beta 1 was not
  stopped or overwritten; close it before launching beta 2. Next: user feedback;
  unfinished feature branches remain held.
- Clarified beta scope: project/folder opening is implemented; New Project and
  New File are not. No project-creation feature work is included in this fix.

## 2026-11-03: Limited beta with the new GUI

- The user explicitly requested the minimum work to deliver a usable beta with the
  new GUI after discussing the interrupted-save risk and unsupported-file refusal.
  ADR 0076 records the limited save profile. Hybrid metadata research and unfinished
  Rename/CMake/Unity integrations remain excluded; no additional feature work is required
  for this beta. Earlier isolated prototypes and failed evidence remain preserved.
- Verified candidate `c263164b` joins the reviewed `97fda560` GUI/workflow source with
  the tested copy-and-alias recovery implementation and actionable local NTFS object-ID/EFS
  refusals. The original file and edited buffer remain available; users can copy edits
  into a new unencrypted file. Save As is not exposed in this beta UI. Network/non-NTFS saves,
  in-place hardlink interruption and the timestamped atomic-write API retain their stated
  legacy limitations; this is not an expanded filesystem or power-loss guarantee.
- Combined Windows and Linux verification passed in
  `build/verify-beta-c263-windows-r1.log` and `build/verify-beta-c263-native-r1.log`.
  Windows: 3078/3103 (25 skipped, one disabled); Linux: 2895/2946 (51 skipped), no failures.
  Windows format/lint/licence/feature checks and native licence check passed. The original
  interrupted-save regression passed. Full CTest evidence is archived under
  `E:/FrostBuilds/orchestration/beta-c263-{windows,native}-ctest.log`.
- Final compiled candidate `472b24f1` changes only unsupported-save error wording,
  its two exact-string assertions and documentation from the fully verified candidate;
  it removes an unavailable Save As UI promise. The final Windows rebuild passed;
  focused SafeWrite coverage passed 21 tests with one symlink-privilege skip.
- Portable Windows beta: `E:/FrostBuilds/beta/FrostIDE-2026.11.03-beta.1/frost.exe`.
  Staging passed (141 files, 323.5 MB before README/build-info); the packaged private-desktop
  startup selftest passed and closed normally in 1.44 seconds. The package includes Qt
  source and dependency notices. README.txt records the limited save profile and excluded
  prototypes; build-info.json records exact source, binary hashes and verification scope.
  DLL SHA-256: `42D430460FCE5DE16DC10C1FD0BD2EBF99CE2805324E3A9BF08F4E58F3D5F57A`.
  Final build/save/stage/startup logs and the source archive are preserved under
  `E:/FrostBuilds/orchestration/beta-472b-*`. The earlier actual GUI/engine acceptance
  remains applicable to the unchanged GUI/workflow code; final packaged startup is fresh.
- Astra approved the final limited-beta source/runtime/package review for D23 promotion:
  all 2529 archived source blobs match `472b24f1`; executable/DLL hashes match both the
  package metadata and root build outputs. No blocking findings. Approval is bounded to
  the documented beta profile, not broader filesystem, power-loss or parity acceptance.
- Feature expansion remains held. No installer, full parity or expanded crash/power-loss
  guarantee is claimed. Next: user beta feedback, then prioritize only reported blockers.

## 2026-11-03: Native workflow candidate and Windows save-safety blocker

- Usage-limit triage: the user reports nearing the weekly allowance without resets
  and asks for beta status. A daily-use beta is not ready: the staged preview retains
  the known Windows interrupted-save implementation. New feature, provider, Rename,
  CMake and debugger expansion is held; save research is being consolidated rather
  than continuing open-ended experiments. No new main commit, promotion or release.
  The already-running isolated managed `9b12010` build may finish and writes
  `E:/FrostBuilds/unity-mono-spike/root-aggregate-9b120-build-r1-result.json` automatically;
  no Unity launch or follow-on fixture is authorized by this triage.
- Reviewed project/Mono checkpoint `14f5367` was merged to main and pushed under D23.
  Its accepted development preview is `E:/FrostBuilds/preview/codex-20261103-f639-candidate`;
  it remains a preview, not daily-work beta or full parity.
- Combined source `132dd7d1` joins manual LLDB source mapping, per-target Run/Debug
  arguments, explicit personal CMake build wrappers, disconnect outcome handling and
  queued build-event identity checks. Astra reviewed the source and final formatting.
  The earlier production-equivalent `886f1e0f` passed 91 focused workflow tests and six
  BuildController tests on both platforms. The final source adds a private-completion
  assertion and formatting; its full Linux gate passed 2884/2935 with 51 skips and
  licence check 102 packages/zero violations. Log: `build/verify-workflow-full-native-r1.log`;
  exact CTest archive: `E:/FrostBuilds/orchestration/workflow-132-native-full-ctest.log`.
- Windows full CTest on `132dd7d1` has one failure: `RealDiskTest.KillDuringSavesLeavesAWholeFile`
  could not find the target after terminating the saving child. A direct 30-run replay
  reproduced the missing target once; this is not dismissed as flaky. SaveManager's
  existing Windows `safeWrite` replacement path is under investigation. No file-system
  production code changed in this candidate. Preserve `build/verify-workflow-full-windows-r1.log`,
  `build/verify-save-kill-132-replay-r1.log` and
  `E:/FrostBuilds/orchestration/workflow-132-windows-full-ctest.log`. The candidate is not
  approved for promotion. Final Windows result is 3049/3076, 26 skips, one failure
  and one additional disabled test; format, frost-lint, licence and feature checks pass.
  The earlier preview shares this unchanged save implementation and is also affected
  by the interrupted-save defect. An isolated repair and explicit committed-save warning
  propagation are being implemented and reviewed; no replacement algorithm is accepted yet.
- Candidate `E:/FrostBuilds/preview/codex-20261103-132-workflow` staged 141 files and
  passed its private-desktop self-test. DLL SHA256 is
  `D4D2E721460253B7E8B2ADD809EC4DBDFF6C54889FFAD4BE68834D18FB1FE463`.
  Source archive `E:/FrostBuilds/orchestration/root-132-workflow-source.tar` records
  exact compiled inputs. Astra verified 14/14 wrapper-setup evidence hashes: project/profile
  binding, whole-argument target template, bounded HMAC arguments and source-map persistence.
  Earlier gutter evidence established only an unbound breakpoint. The later actual
  mapped debugger acceptance below supersedes that limited preparation result.
- The first GUI wrapper Build launched the intended Python/Build.py argument vector,
  but inherited a different cache environment from the prior authoritative build and
  began a cold rebuild. IDE Cancel stopped it at about 106/3654 after 102.8 seconds,
  with no final link and no owned processes remaining. Source and prior executable/PDB
  hashes remained unchanged. The corrected GUI retry inherited the three supported cache
  variables from the earlier successful Build.py invocation and succeeded in 20m38.7s,
  with zero errors/warnings: 3354 cache hits, two misses and 220 uncacheable operations.
  Its final FrostTests link took 2m49.3s, with a fresh 14.53 GiB pre-link free-memory
  observation and other heavy builds held. The new executable/PDB pair is recorded below.
- Independent Astra review accepted actual GUI Build plus two mapped Debug scenarios
  against `FrostTests`: breakpoint at owned TestMain.cpp:19, Locals and watch `argc = 3`,
  Step Over to line 22, then Stop and clean debugger/debuggee exit. The second run resumed
  and showed process exit code zero. Process snapshots prove bounded runtime arguments
  `-ts=Core` and `-tc=HMAC-SHA256*`. The new executable SHA256 is
  `65144C2CFA6948AB66DCFE69AC238EA5304ED88D22592FBDBC3312C590578B8F`;
  paired PDB SHA256 is `F63BB11F2AD0638EBA93C01746CD3F7B45DB6734FFB26924EC0E8FFCBA251142`.
  PDB TestMain source checksum matches the owned file through the configured map.
  All 57 hashes in `E:/FrostBuilds/cpp-preview-acceptance-20261103/beta-engine-mapped-debug-132-r1/acceptance-manifest.json`
  were independently verified. Both IDE runs exited zero, owned process pairs are gone,
  probe-created metadata was reversibly archived and fixture Git status is clean.
  This is bounded actual engine acceptance: no physical keyboard input, debug-console
  case count, full engine suite or beta promotion is claimed. Debug-run build-wrapper
  output was not captured; the separate GUI Build establishes the materialized wrapper command.
- Isolated CMake Linux host/recovery checkpoint `ea764c50` (tree `fb33f645`) has independent
  bounded approval and 37 focused passes, including guarded roll-forward after a killed
  writer. Workbench lifecycle integration and unresolved preparation cases remain open.
  Rename now leads a shared application lifecycle interface for CMake, Rename and managed
  owners; reviewed unwired components are not a completed application flow. Lua captured-source
  breakpoint and Unity owned-launch work remain isolated prototypes. No Unity Editor has
  launched. The old blanket preference-restoration prerequisite was an internal experiment
  restriction, not a user requirement; it was retired without running old restore code.
- Save warning plumbing and normal-close visibility are joined in frozen tree `8160c0ef`.
  Astra verified the GUI files match approved `0f1851` exactly and the Windows native
  save implementation is unchanged. Single-save, Save All, autosave and rewrite retain
  committed success while carrying warnings; normal Close stays open once for review.
  Disabled frame-autosave policy has separate app/UI regressions. Focused Windows
  Windows built 218 steps and Linux 212 steps, then both passed all nine focused tests.
  Logs: `build/verify-save-warnings-8160-build-r1.log`,
  `build/verify-save-warnings-8160-tests-r1.log`,
  `build/verify-save-warnings-8160-native-r1.log` and
  `build/verify-save-warnings-8160-native-tests-r2.log`. The first native invocation
  omitted Debug configuration and found zero tests; that failed runner result is retained.
  Astra verified all 11 evidence artifact hashes and all 13 changed source hashes against
  both workspace and native mirror in `E:/FrostBuilds/orchestration/save-warnings-8160-evidence.json`.
  Bounded warning plumbing and normal-close functional acceptance is approved.
  Exact tree archive `E:/FrostBuilds/orchestration/root-8160-save-warning-source.tar`
  has SHA256 `F2A8475FF5054466713E6B0DC553F05A0E94BA7EF3D1D676AFCC3C6D39B27D95`.
  Forced termination and direct-exit warning visibility are not claimed.
- The isolated shadow-replacement save prototype passed its original whole-file kill
  replay but failed the stronger crash/reopen/edit/save regression at iteration 4/10
  (`E:/FrostBuilds/windows-save-next-session-49ac-r1.log`). Recovery can encounter a
  distinct payload holding metadata displaced from the original file during preparation.
  These artifacts and the failing regression are preserved; the full transaction remains
  unapproved. A copy-then-rename alternative is under investigation, without silently
  dropping metadata guarantees or weakening tests. Independent review verified the
  alternative's r4 scratch evidence: 40 kill/reopen/next-save cases and selected NTFS
  metadata fixtures, with explicit pre-mutation refusal for object IDs/custom short names.
  That same revision lost compression on a successful save; later scratch revisions
  address compression and checked cleanup but have not established a production fix.
  Actual isolated copy implementation `ea7fa` then built all 135 steps, passed 11
  SafeWrite cases with one symlink-privilege skip, and retained two failing successful-save
  contract tests for object IDs and short names. The original kill test and stronger
  next-session test passed; ten replay runs covered 100 killed-save/reopen/save sessions
  without failure. Astra verified this bounded evidence. Short-name journal recovery is
  under review, including refusal before creating a file through a missing short alias;
  object-ID/EFS compatibility, non-NTFS paths and writeFileAtomicWithMtime remain unresolved.
  Alias successor `fef891` subsequently passed 19 product cases with one privilege skip
  and the retained object-ID contract failure. Forty controlled alias helper crash cases
  passed with independently checked compiler/header provenance; synthetic missing-alias
  cases are distinguished from natural retained-alias behavior. Object-ID hybrid r7 is
  still scratch research, with interrupted transfer, artifact cleanup, multi-editor
  stale-base fencing and complete production recovery unresolved. It is not beta-ready.
- Lua engine source `71e57` built through all 260 steps with an admitted final link;
  its focused runtime run failed. Review found non-monotonic request IDs in the new
  tests, including the apparently passing isolation case, whose disconnect could mask
  the intended assertion. Neither original case establishes acceptance. Corrected successor
  `7037` passed three focused cases/28 assertions, including live-connection isolation and
  separate invalid-wire disconnect behavior. Astra verified 35 joint ancestry hashes and
  both 6,085-file source archives. Formatted successor `a23d` built and passed all 63
  FrostLuaDebugTests cases/4,805 assertions; Astra verified 18 evidence hashes and exact
  source provenance. Windows privilege prevented the symlink test body from running.
  The matching FrostEditor then built in seven steps. Actual private-desktop IDE/engine
  test `75ec` passed captured revision/line 5 hit, clear acknowledgement, owned Stop/Edit
  and graceful engine close. Astra verified 29 evidence hashes plus source/build ancestry
  in `E:/FrostBuilds/lua-debug/real-captured-breakpoint-r1-evidence-20261103` and its
  command/integrity supplements. The owned copied fixture was used; original project files
  match the archived engine inputs. This does not establish post-clear execution, physical
  input or workspace-file breakpoint binding; a stronger marker test is running separately.
  That stronger test exposed a real Running Stop defect. Production `15fd` fixes idle
  owner-thread and running Lua-hook stop handling; test-only `83e6` corrects the request
  timing of an existing module-order assertion. Matching full suite passed 65/65 and
  4,907 assertions, and the unchanged failed `6d3` real-host scenario now passes marker
  progress, Running Stop to Edit and graceful close. Astra verified 43 evidence hashes
  in `E:/FrostBuilds/lua-debug/accepted-engine-83e6-running-stop-20261103` and
  `E:/FrostBuilds/lua-debug/accepted-real-captured-clear-running-stop-20261103`.
  Blocked native calls, coroutine-created sessions and workspace binding remain outside
  this acceptance; these isolated changes have not been joined into the root preview.
  The independent IDE component has 39 debugger and 28 UI passes, but no live engine/UI
  vertical acceptance is claimed. CMake owner/trust component `86a0b560` passed 18 owner,
  12 service and 31 host cases. Selected-source guard `989d50` then built in 12 steps
  and passed 30 focused cases; Astra verified its evidence and 2,495-file source comparison.
  The isolated retirement successor `619bfc` additionally built and passed 9 focused plus
  43 broader journal/owner cases, including actual repeated Add/Remove and guarded writer
  crash recovery. Astra accepted this bounded evidence; it is not a whole-app restart test,
  and the broader filter did not include DocumentFenceTest. Actual UI/startup wiring remains open.
- The next root source `97fda560` adds reviewed Build output guidance/Clear-button state
  and Problems empty states distinguishing absent diagnostics from filtered-out diagnostics.
  All five changed paths match their approved component sources; warning plumbing is unchanged.
  Windows built 38 steps and both platforms passed all 11 focused toolwindow tests. Astra
  verified ten artifact and five source hashes in `E:/FrostBuilds/orchestration/gui-empty-97fd-evidence.json`.
  Stage `E:/FrostBuilds/preview/codex-20261103-97fd-gui` contains 141 files and passed its
  private-desktop self-test; app DLL SHA256 is
  `77B0270DD573124378022E3A2B07022A5D6F9A509869BC66DE7D305BF62240DF`.
  Actual owned Tiny-project GUI probe r2 displayed Build guidance/disabled Clear, initial
  no-problems message, a real compiler diagnostic at main.c:2, the filtered-out message,
  and the restored diagnostic after clearing the filter. IDE exited zero; fixture inputs
  are unchanged. Astra verified all 19 artifacts and three fixture hashes in
  `E:/FrostBuilds/gui-build-empty-acceptance/tiny-97fda-r2/manifest.json`.
  Failed r1 pane-toggle and terminated optional r3 probes are retained and unclaimed;
  actual diagnostic navigation or physical keyboard input is not claimed.
- Managed aggregate-owner component `286f835` compiled and passed 12 coordinator,
  53 managed/owned-child and 14 Unity-control tests, with one reparse-privilege skip.
  Astra verified 2,551 source files and 13 artifact hashes. Main application/real Editor
  integration remains unfinished; no Unity Editor has launched. Rename root semantic join
  `3adefe5e` is now compiling in isolation, with positive mutation still disabled.
  Its reviewed mutex-initialization correction `99d1d47b` built and passed storage 50,
  document 39, text 2, build admission 3 and app 37 cases, with three fixture-only skips.
  Real-helper `d11c` failed before Ready because scratch and production commit flags were
  both sent; source-reviewed `f0534845` fixes that request but remains unbuilt/unrun.
  Windows CMake `3fb35` passed project 14 and build-service 12 cases, but app results are
  47 passes/four skips/two failures. Diagnostic `b861` identifies a still-present job
  process after CMake root exit; no process-drain fix is accepted. All of this remains isolated.
- Next: fix and independently verify Windows save safety, rerun required combined gates, and integrate
  the project-edit/debugger verticals. No new commit, merge, beta promotion or release is
  claimed for this candidate. No user decision is currently required.

## 2026-11-03: Project, target persistence and Mono integration verification

- Corrected combined tree `f6391d0a` passed both full quick gates: Windows 3034/3059
  with 25 skips and one additional disabled test; native Linux 2867/2918 with 51 skips.
  Format, frost-lint, featurecheck and platform licence checks pass (Windows 107 and
  Linux 102 packages, zero violations). The five admission fixtures now disable only
  unrelated background project evaluation, preserving strict launch counts and admission
  assertions; 17 Mono files received purpose comments. Both changes were independently
  reviewed. Logs are `build/verify-resume-combined-windows-r5.log` and
  `build/verify-resume-combined-native-r6.log`; exact CTest archives are
  `E:/FrostBuilds/orchestration/resume-windows-f639-r5-ctest.log` and
  `E:/FrostBuilds/orchestration/resume-native-f639-r6-ctest.log`. Earlier failed evidence
  remains preserved below. Final checkpoint review and commit follow these gates.
- Reviewed checkpoint `18ee1aa` was committed, merged to main and pushed under D23 after
  the c499 Windows gate, e3 native gate and changed Windows shutdown test passed. It
  includes signed update discovery, Keymap/Updates settings and CMake profile fixes;
  it does not provide an installer or a production signing key.
- The next combined candidate joins reviewed evaluated-project parsing/search/precedence,
  per-project/profile CMake target persistence, staged dependency notices and pinned Qtbase
  source delivery, and the Mono adapter preparation/transport foundation. Formatted source
  tree `b708e249` built on Windows. Linux exposed a socket-length conversion in a new Mono
  test; reviewed test-only successor `2c55dcb6` preserves POSIX size_t and clamps Winsock
  lengths before int conversion. Its full native gate passed 2867/2918 with 51 skips and
  licence check 102 packages/zero violations. Evidence: `build/verify-resume-combined-native-r5.log`
  and `E:/FrostBuilds/orchestration/resume-native-2c55-r5-ctest.log`.
- Windows b708 full gate failed: 3029/3059 passed, 25 skipped, one additional disabled
  test and five failures. All five reported process-launch count mismatches after project
  evaluation began running independently of clangd; the fixtures and actual admission
  behavior are being checked. Format passed; frost-lint found 17 Mono files without purpose
  comments; licence check passed 107 packages/zero violations and featurecheck passed.
  Preserve `build/verify-resume-combined-windows-r4.log` and
  `E:/FrostBuilds/orchestration/resume-windows-b708-r4-ctest.log` as failed evidence.
  That failed candidate was not approved for merge or promotion; f639 above is its
  reviewed correction, with matching successful gates.
- Candidate `E:/FrostBuilds/preview/codex-20261103-b708-candidate` contains app DLL
  SHA256 `B4752B4E3B8D6E0531EC0C753ABCB6F085F5C672CF17BFCD7613685382A918A0`.
  Independently reviewed private-desktop acceptance covers actual FrostEngine target
  selection, clean exit and persistence after reopen (22 evidence hashes), plus joint
  Keymap/Updates Apply, restart persistence and F12 Go to Line dispatch (21 hashes).
  These are bounded menu/message/UIA checks, not physical keyboard acceptance or the
  full engine build/debug workflow. The rebuilt/staged `codex-20261103-f639-candidate`
  has DLL SHA256 `34E70BF1D1FA8DBB5C7AB248EB7CEDA14312DA4F785F0AB1A5211909072EFC3B`
  and passed its private-desktop startup self-test. Astra verified package/build provenance
  and that the production delta from b708 is purpose comments only. The earlier b708
  captures remain behavioral evidence; they are not new f639 workflow runs. The expanded
  Settings manifest includes all 27 original/helper hashes, independently checked.
- The owned `E:/FrostBuilds/beta-engine-8237` fixture built FrostTests successfully through
  authoritative Build.py, serially, with canonical engine source untouched. The first run
  was intentionally stopped before final linking to reserve memory; resumed r2 exited zero.
  Its final link took 8m14.8s across two internal linker passes; sampled peak working set was
  about 24.03 GiB, with peak pagefile usage about 12.27 GiB. Future admission must account
  for this observed full-target load rather than extrapolate from smaller focused links.
  `E:/FrostBuilds/orchestration/beta-engine-build-tests-resume-r2.log` and archived
  `beta-engine-8237-frosttests-build-r2` preserve the build/binary/PDB evidence.
  A private-desktop HMAC subset passed one case/eight assertions, with 8490 cases skipped;
  this is not the full engine suite. PDB TestMain.cpp points to an older cached worktree,
  but its embedded SHA256 matches the owned source. Manual source mapping and authoritative
  toolbar build-wrapper support are being implemented; actual IDE error/rebuild and live
  debugger binding remain open.
- Isolated work continues on CMake transaction coordination, Rename leases/recovery,
  MSBuild target extraction, Lua source binding and managed owned-process attachment.
  The Lua engine provenance slice passed 57 cases/4699 assertions with independently
  verified source/binary evidence; that is not complete breakpoint support. Registry
  restoration experiments use owned scratch keys only and do not authorize Editor launch
  or production preference restoration. No installer, release or parity completion is claimed.
- Next: final independent checkpoint audit and commit, then integrate/review the manual
  debugger source-map and explicit build-wrapper slices and exercise the actual engine
  workflow. Continue isolated project-edit and debugger paths without weakening admission,
  recovery or source-identity requirements. Full daily-work beta/parity remains incomplete.

## 2026-11-03: Restart resumed; combined gates and real engine configure fixes

- Later integration checkpoint: reviewed Keymap/Updates join and upstream sodium notice
  form `c499bea1`. Full Windows quick gate passed: 2963/2988 active tests, 25 skips,
  one additional disabled test; format, frost-lint, licence and feature checks pass.
  Log `build/verify-resume-combined-windows-r3.log`; exact CTest archive
  `E:/FrostBuilds/orchestration/resume-windows-c499-ctest.log`. No merge or release yet.
  Reviewed test-only shutdown diagnostic forms `e3e6680c`; matching Linux gate passed
  2810/2849 with 39 skips and licence check passing. Its Windows target rebuilt and
  passed 1/1. Logs `build/verify-resume-combined-native-r3.log` and
  `build/shutdown-diagnostic-windows-r1.log`; full native CTest archive is
  `E:/FrostBuilds/orchestration/resume-native-e3e668-r3-ctest.log`.
- Earlier `09733bff` Windows tests passed 2961/2986 with 25 skips, but its format gate
  failed on the profile test; formatting was corrected before the c499 gate. Linux had
  2806/2847, 39 skips and two failures. Replays exposed future-dated CMake inputs and
  Ninja's 100-regeneration refusal. Observer evidence is retained in
  `build/cmake-regen-diagnostics-r3/run-32.json`; native timesync logs show clock steps
  of roughly 8-11 seconds. The ambiguous shutdown marker also matched "not started";
  the reviewed unique child marker retains live-process assertions and adds diagnostics.
  Matching native focused replay passed ten times. Initial synchronization alone does
  not prevent later host/guest conflicts. After the gate, disabled guest
  `systemd-timesyncd` to use Hyper-V host time, following Ubuntu's documented 24.04 WSL
  guidance. Before/after logs are `build/native-timesync-*`; no WSL restart or Windows
  time-service change was made. The local native wrapper checks host-clock mode.
  Subsequent samples still show guest/host drift; the environment issue is not claimed
  fully resolved, and no timing/performance acceptance is inferred from functional gates.
- Real private-desktop engine checks on candidate `09733bff` now cover trust/configure,
  target presentation, menu-driven header navigation and engine completion suggestions.
  Source restoration and evidence hashes were reviewed. Actual target selection was
  lost on reopen; a reviewed isolated persistence successor is building, not integrated.
  These observations do not establish physical typing, completion insertion or full beta workflow.
- Lua engine correction `356df01` passed 55/55 focused cases and 4648 assertions;
  its source/binary/evidence archive is `E:/FrostBuilds/lua-debug/accepted-356df-focused-20261103`.
  Reviewed provenance successor `7e2be3f` is building serially. Full Lua debugging remains open.
  Project evaluation parser/search/precedence `21f735b` passed independent source/runtime
  review and is preparing a semantic join; CMake, Rename and Mono production integration
  remain in their isolated worktrees with explicitly bounded acceptance.
- Isolated local packaging command `75df2f9` passed five tests and independent artifact
  review: 65 hashes, 21 installed dependency notices/metadata, matching pinned Qtbase
  source archive, original Qt/font/icon licence texts and the 104-package SPDX inventory.
  Candidate `E:/FrostBuilds/preview/codex-20261103-c499-packaging-candidate` is not an
  accepted release. Automatic stage wiring, complete correspondence/notice coverage,
  installer delivery and signing remain unfinished. Stage-wiring successor `c0162ca`
  now requires the source archive for Release/RelWithDebInfo; 12 staging tests pass,
  one skips. Actual script-produced `codex-20261103-c499-source-package` has 141 files
  and passes its private-desktop self-test. Main accepted preview is still e703.
- Read and deleted the user's `continue.txt`, followed the restart guide and all twelve
  handoffs, and restored eight Terra implementers and four Astra reviewers. Root and updater
  snapshots matched all 91 recorded file hashes; worker trees and alternate-index snapshots
  were checked before resuming. Preserved recovery patches were not reapplied over worktrees.
- Integrated the reviewed updater parent/payload, build-helper licence and Schannel deployment
  successor with the diagnostic keyboard slice. Combined tree `91c819c4` built on both platforms.
  Windows verification had 2958 passes, 25 skips, one disabled test and two failures out of
  2985 active tests. Linux had 2805 passes, 39 skips and two failures out of 2846. Neither gate
  passed. Original logs and CTest evidence are retained under `build/verify-resume-combined-*`
  and `E:/FrostBuilds/orchestration/resume-*-91c819-ctest.log`.
- Reviewed successor `09733bff` corrects the Windows import expectation for the already-authorized
  Qt Network dependency, changes the optional long-path DLL fixture to Qt Xml, and restores
  the FIFO scanner fixture's matching Network input/expectations. All 41 licence tests now pass
  on Linux. The real nested-CMake build failure lacked compiler output; bounded failure logging
  was added without changing its assertions, and a matching replay remains required.
- Actual packaged engine observation found that inherited `toolset.strategy=external` was
  incorrectly emitted as `-T host=x64` for Ninja. The reviewed profile correction preserves
  external strategy and omits that generator argument; five focused tests pass on each platform.
  Actual configure retry through the fresh-profile trust prompt is pending the integrated build.
  This does not establish arbitrary external toolset environment selection or engine beta acceptance.
- Staged HTTPS used only staged Qt/Schannel modules and validated transport/certificates, returning
  HTTP 404 from the selected GitHub repository. This proves transport, not release discovery.
  The actual payload scan exposed optional Qt plugins and Svg outside the runtime allowlist.
  Explicit platform/Schannel deployment with `--no-plugins --no-svg` passes the package scan
  (104 packages, zero violations), startup self-test and staging tests (10 passes, one skip).
  Runtime notices, the distributed SBOM and Qt source-delivery materials remain packaging work;
  no installer, signing key, public release or replacement accepted preview was produced.
- Worker successors remain isolated: evaluated-project validation, Keymap, CMake coordinator and
  platform join, Rename journal ownership/migration, Lua ancestry/breakpoint provenance and Mono
  lifecycle/attach integration. Source reviews and component tests are not full feature acceptance.
  Compiles were temporarily held to reserve at least 13 GiB for the owned Lua engine final link.
- Next: finish the frozen engine provenance build, integrate the reviewed project evaluation and
  target-persistence slices plus packaging, and run their combined gates. Continue actual engine
  workflow and CMake/Rename/Mono production integration. Accepted runnable preview remains
  `e703fa6` / `codex-20261103-lua-stop`; full scope is unchanged.

## 2026-11-03: Paused for the user's PC restart

- Durable resume guide: `E:/FrostBuilds/restart-checkpoint-20261103/RESUME.txt`.
  Read `root.txt` and all twelve named agent handoffs there before continuing.
  Worktrees are preserved, with binary patches, source archives, index backups,
  Git snapshot refs, evidence and exact restart commands. Do not apply recovery
  patches over existing changes without comparing their recorded status first.
- All twelve subagents saved their state and became idle. Root's updater Windows
  verifier was stopped during tests at the user's request; its dependency install
  and debug build had completed, but no full gate pass is claimed. Interrupted
  worker builds and partial logs are documented in their respective checkpoints.
- The accepted main commit and preview remain `e703fa6` / `codex-20261103-lua-stop`.
  Pending updater, CMake, evaluated project, Rename, GUI, Lua and Mono changes are
  not promoted by this backup. Resume the complete goal after the user returns.

## 2026-11-03: Workers resumed; daily-work beta acceptance prioritized

- Retried all eight existing Terra workers after the user resolved the usage limit;
  live agent state confirms they resumed. Four Astra reviewers remain assigned to
  review their changes. The earlier quota error is historical, not a current blocker.
- Accepted product remains `e703fa6` and preview `codex-20261103-lua-stop`.
  A Windows C/C++ daily-work beta is the next delivery target while the complete
  Rider, Lua, Unity and FrostEngine scope remains unchanged. No beta acceptance is
  claimed. The rough 1–2 week planning estimate is low-confidence, not a deadline.
- Astra's beta audit requires an owned FrostEngine copy with the documented MSVC
  environment and build-script behavior: open/trust/configure, keyboard editing and
  language assistance, save/build/error navigation/rebuild, breakpoint/step/values/
  Stop, dirty-file and external-change handling, project switching and close/reopen.
  Small fixtures and test totals do not establish this daily engine workflow.
  Canonical engine files and the user's live GUI must remain untouched.
- Root updater join `b37ffa5b` completed native build/testing with 2801 passes,
  38 skips and one licence-gate failure out of 2840 tests. The failed package is
  the local build helper `vcpkg-make`, whose metadata declares a null licence.
  Windows dependency installation succeeded; the combined Windows gate remains
  running. Neither gate is reported as passed.
- Isolated updater payload/parent checks passed 10 tests with one helper skip
  (`updater-core/build/updater-payload-ctest-r1.log`). These establish component
  behavior only. Astra requires an occupied-ancestor reparse test and corrected
  invalidation documentation before payload-guard approval. Installer handoff,
  actual MSI compatibility, installation and production signing remain unfinished.
- Isolated updater deployment now includes the Schannel plugin and a narrowly
  versioned build-helper metadata exception under existing build-tool policy.
  Licence tests pass 39 with two platform skips after preserving negative runtime
  tests using Sql and repairing an existing corrupted copyright pattern. Original
  failures remain recorded. Exact review, real HTTPS smoke and combined gates remain.
- Next: integrate reviewed project-model, file-operation and GUI slices; execute
  the daily-work acceptance sequence; complete updater packaging and installation.
  No new user decision is required for the current work.

## 2026-11-03: Experimental Lua ownership and paused-main Stop verified

- Behavioral source tree `61929ebf` integrates authenticated Lua discovery/session startup,
  captured stack/source navigation, pause/continue and owned play Stop with the Settings/split-editor
  checkpoint. Launch reservations cover discovery and are rechecked after reentrant callbacks;
  build, CMake configuration, project editing and managed preparation share admission guards.
  Astra reviewed the join and its lifetime/admission corrections. The final documentation changes
  describe this bounded behavior; breakpoints, variable inspection, evaluation and stepping remain open.
- Windows quick verification exited zero: 2918/2941 active tests, 23 skipped and one additional
  disabled; formatting, lint, licences and feature checks passed. Linux incremental full build/test
  and licence verification exited zero: 2771/2808, 37 skipped, 99 packages without violations.
  Logs: `build/verify-managed-main-20261103-145554.log` and
  `build/verify-lua-gui-r4-native-retry.log`; exact CTest logs are
  `build/lua-gui-r4-windows-ctest.log` and `build/lua-gui-r4-native-ctest.log`.
- Initial native builds exposed socket-length signedness errors, corrected with platform-specific
  length types. The first complete Windows and Linux runs then failed the launch-refusal fixture.
  A diagnostic replay recorded an ambient LuaLS launch attempt before the button and the same record
  after it (`launched=false`). Private missing C#/Lua server paths isolate the fixture while retaining
  both refusal assertions; failure-only executable diagnostics were added. Original failures and
  diagnostic logs remain preserved. The initial R4 native wrapper used a nonexistent preset and
  failed before building; the corrected wrapper and terminal results are recorded separately.
- Real FrostEngine acceptance uses archived engine tree `b3476171` and an archived `61929ebf` test
  binary/runtime in `E:\FrostBuilds\lua-debug\accepted-61929-test-bin`. A fresh Unicode scratch project,
  private desktop/config/discovery and the actual workbench verify paused-main Stop, Ended, cleanup,
  host Edit state and owned FrostEditor window-close exit zero. Astra independently matched all 12
  hashes and the invocation in `real-lua-stop-combined-61929-1-manifest.json`; the test passed 1/1.
  The app library and staged product bytes are unchanged from the earlier `64bd31e7` host run;
  the only later behavioral-tree delta isolated the unrelated fixture. Canonical engine sources
  were not changed. Running/coroutine Stop and full Lua debugging remain unfinished.
- Preview `E:\FrostBuilds\preview\codex-20261103-lua-stop` retains startup, D3D11 and ConPTY smoke
  evidence and app DLL SHA-256 `f35261d8a46369164a4883e98344b768430a579d9d635eb7d6f06347e9181d9c`.
  It includes the verified Settings and split editors. This checkpoint does not establish U1 or
  complete C++, Lua, Unity or FrostEngine acceptance.
- Separate updater work targets the selected GitHub Releases repository. Bounded authenticated
  release selection, final-buffer download verification, durable release floors and cancellable
  progress UI have Astra source review. Native standalone components pass 24 tests with one child
  skip, core tests pass 5/5, and Windows standalone components pass 28 with one child skip; actual
  independent-process state checks pass on both platforms. Windows commit-sharing failure preserves
  the previous floor. These use existing engine libsodium archives and are not full updater gates.
  Its pinned Windows dependency build is still being corrected; original failures are retained.
  Installer handoff, real package acceptance, production signing and full product verification remain.
- Next: finish updater packaging/handoff, then continue the isolated CMake writer, Rename, evaluated
  project trees and Unity Mono work. Terra remains quota-limited; root continues implementation with
  Astra verification. Missing features remain implementation work, not deferred hardening.

## 2026-11-03: Settings and split editors verified

- Combined source tree `d77c8452` adds a searchable application Settings dialog with Apply,
  Cancel and Reset, independent editor groups, shared document/undo state and persisted group
  layouts. Language synchronization is deduplicated across views of the same document. Generated
  compilation-command ownership now performs guarded cleanup on Windows; unsupported native
  cleanup retains files. Astra reviewed the source joins and follow-up corrections.
- Full Windows quick verification passed: 2869/2890 active tests, 21 skipped and one additional
  disabled; formatting, lint, licences and feature checks passed. Equipped native Linux quick
  verification passed 2722/2757, 35 skipped, and licence checks. Both processes exited zero.
  Logs: `build/verify-managed-main-20261103-135719.log` and
  `build/verify-settings-splits-r2-native.log`. Exact CTest logs are preserved as
  `build/settings-splits-r2-windows-ctest.log` and `build/settings-splits-r2-native-ctest.log`.
- The initial combined Windows gate failed an IPC fixture's directory cleanup and a C# diagnostics
  wait, plus eight formatting checks. Both tests passed unchanged-binary reruns; their original
  causes remain unproven. The IPC fixture now explicitly waits for its contained process tree and
  releases the process handle before recovery/cleanup. The C# fixture retains its 30-second wait
  and adds failure-only diagnostics. Both corrected cases passed three repetitions and the full gate.
  Initial failures and the original unaccepted `codex-20261103-settings-splits` stage are retained.
- New stage `E:\FrostBuilds\preview\codex-20261103-settings-splits-r2` passed startup, D3D11
  and ConPTY checks. App DLL SHA-256 is
  `08013716b0c1f06708228667fbff93d2c99132b4dc3ab590c89917002dea7ace`.
  A private-desktop run verifies Settings tab size Apply/save, normal and narrow splits, reopen,
  different documents in separate groups, shared edits/undo, group close and restored single-group
  layout. Source bytes remained unchanged before cleanup. Astra matched all 60 entries in
  `E:\FrostBuilds\settings-splits-acceptance\manifest-after-d77-r2-01.json` and reviewed captures.
  The fixture has an unavailable library/include diagnostics: this establishes Settings, splits
  and session behavior, not C++ build/intelligence or U1 acceptance.
- Separate Lua work now has reviewed real FrostEngine paused-main Stop evidence and a reviewed
  combined GUI/Lua source candidate. Three admission/reentrancy regressions pass; a broader isolated
  selection has 26 passed and eight skipped. These changes are not included in this stage. CMake
  in-place writer, project Rename, evaluated project trees and Unity Mono remain isolated unfinished
  work. No complete Rider parity or language/engine acceptance is claimed.
- The user selected GitHub Releases for `Frowsty/FrostIDE` as the updater host. Separate updater work
  includes signed manifest/download verification and nine passing offline request-lifetime tests;
  accepted-release persistence, full platform builds and installer handoff remain unfinished.
  Installer format remains an open optional question. All eight Terra implementation agents hit
  their usage limit; root continues implementation and Astra review remains available.
- Next: integrate and fully verify Lua Stop/admission, complete the updater and continue CMake,
  Rename, project evaluation and Unity integration. Existing hardening deferrals remain; missing
  product behavior is not reclassified as hardening.

## 2026-11-03: Fresh C++ context and recent-project switcher verified

- Frozen combined tree `cf5ef892` refreshes MSBuild compilation context instead of reusing an
  unproven evaluation cache, isolates each provider chain's generated output, and cancels held
  evaluation processes when closing or switching projects. Retiring clangd services finish cleanup
  outside the project-close path; stale callbacks remain generation-guarded. Real-child tests verify
  prompt close and process termination. This does not complete B23 streaming, the persistent project
  model cache, design-time target fidelity or generated-output cleanup; those remain separate work.
- The project identity is now an actual recent-project menu with Open and Open Folder actions.
  It uses existing project-opening, dirty-close and busy-build guards; selecting a CMakeLists file
  through this menu opens its project. Astra reviewed the implementation, four app and four shell
  cases, and 34 staged evidence artifacts. Private-desktop posted Space/UIA checks show recent-folder
  switching at normal and 899-pixel widths with unchanged source bytes and clean exits. An untrusted
  CMake capture shows trust guidance, not an audit of process-launch counts. Dirty cancellation and
  busy-build refusal have component evidence. The initial stale-window-handle harness failure remains
  preserved in `E:\FrostBuilds\gui-switcher-acceptance\evidence`.
- The pure CMake membership planner retains configured input and ownership checks. Windows validation
  exposed missing support for the versioned generated RC compiler file and exact MSVC C/CXX
  architecture metadata. The reviewed correction accepts only those known metadata forms; external
  inputs, generated hooks and target mutations remain refused. Eleven focused Windows cases passed,
  including actual nested configure/plan/edit/reconfigure/build. No application CMake writer is enabled.
- Full combined Windows quick verification passed: 2839/2860 active tests, 21 skipped and one additional
  disabled; format, lint, licences and feature checks passed. Native Linux passed 2698/2728, 30 skipped,
  and licence checks. Logs: `build/verify-managed-main-20261103-111503.log` and
  `build/verify-context-switcher-full-native.log`; both gate processes exited zero.
- The prior tree `293cfea3` failed two Windows cases: generated CMake metadata, corrected above, and
  the scripted held-MSBuild fixture's exact-launch/termination assertion. The real held-child case
  passed. The scripted failure was not reproduced in its focused diagnostic runs; its original cause
  remains unproven. Private missing Lua/C# server settings now isolate that fixture, with the exact
  one-MSBuild termination, no-fallback and two-second close assertions preserved and stronger launch
  diagnostics. Both held-child cases passed five focused repetitions and the combined gate.
  Original failures are retained in `build/project-context-full-windows-failed-ctest.log`; no timeout
  or assertion was weakened. The old `codex-20261103-project-context` stage remains unaccepted.
- New combined stage `E:\FrostBuilds\preview\codex-20261103-context-switcher` passed startup, D3D11
  and ConPTY checks. App DLL SHA-256 is
  `5a6e0fd358ec14f2e08b66e8436acb8dbb39c6a0d49c5f99efadbcdf1095c1b7`.
  Its build record distinguishes combined gates/smokes from the separate exact switcher GUI evidence.
- Additional acceptance on the earlier navigation stage demonstrates a fresh Tiny.slnx GUI build,
  breakpoint at main.cpp:17, step to line 18, stack/locals and watch `argc=6`, Stop and clean IDE exit.
  Astra verified the stage/fixture hashes and captures. The watch run reused a persisted breakpoint;
  this does not establish natural debuggee completion, all solution combinations or U1.
- Next work remains editor groups, Settings, project Rename, guarded CMake writes, full Lua Stop and
  production Unity debugging. Their isolated components/tests are not included in this checkpoint.
  Full Rider parity and the expanded acceptance tracks remain open.

## 2026-11-03: Navigation and toolbar keyboard checkpoint verified

- Frozen tree `14534d18` adds current-directory breadcrumbs with nested file menus, a Focus Navigation
  Bar action, scroll-to-focused breadcrumb behavior and explicit toolbar keyboard focus order.
  It preserves the preceding Structure and Add Existing checkpoint. Astra reviewed the implementation
  and the native scroll/focus correction; tests exercise hidden controls, focus boundaries, deferred
  file opening and navigation reset on project changes.
- Full Windows quick verification passed: 2811/2832 active tests, 21 skipped and one additional
  disabled; formatting, lint, licences and feature checks passed. The focused Windows run passed
  86/86. Full native Linux quick verification passed: 2678/2704, 26 skipped, and licence checks.
  Logs: `build/verify-managed-main-20261103-101742.log`,
  `build/gui-navigation-windows-tests.log` and `build/verify-navigation-full-native.log`.
  Both full gate processes exited zero. Sanitizers, stress and performance acceptance remain deferred
  under the existing feature-first policy; skipped host/GPU fixtures are not platform acceptance.
- New stage `E:\FrostBuilds\preview\codex-20261103-navigation` passed startup, D3D11 and ConPTY
  checks. Its GUI DLL was rebuilt at 09:58 local on Nov 3 and has SHA-256
  `67dab313e21aaa42f94f660b1fbbaad9a6465e74a2d4e0582cfcb9e6b680cbc6`.
  The unchanged launcher retains its Nov 2 timestamp. `build-info.json` distinguishes them.
- Astra independently matched that DLL and all 81 artifacts in
  `E:\FrostBuilds\navigation-acceptance-20261103\evidence\manifest.txt`. Actual private-desktop
  captures demonstrate nested menus, sibling-file opening, editor input, narrow-window breadcrumb
  scrolling and project-switch reset. A separate toolbar-click capture shows posted Tab moving focus
  from the solution configuration combo to the run target combo. It proves that transition, not
  complete toolbar traversal. Physical Alt+Home and Shift+Tab remain inconclusive in the harness;
  End-key movement is also unproven. The menu action focuses navigation. An intentional typing probe
  changed only an owned scratch file, which was restored before subsequent hash-preserving checks.
- Next GUI work is a real recent-project switcher and broader symbol/target navigation, Structure and
  docking workflows. This checkpoint does not establish full keyboard acceptance, U1 or Rider parity.
  Parallel C++ cancellation passed separate Windows provider and real-child tests, but its cleanup
  join needs a deletion-identity correction before integration. CMake membership writing and Rename
  remain unfinished. Lua paused-main Stop has separate engine and IDE tests but still needs matching
  real-host acceptance and coroutine support. The standalone Mono C++ diagnostic reaches verified
  debug operations and detach acknowledgement but fails natural process exit; Unity debugging is
  not accepted. These isolated candidates are not included in this navigation stage.

## 2026-11-03: GUI and Add Existing checkpoint verified

- Fresh preview `E:\FrostBuilds\preview\codex-20261103-gui-preview` contains persistent Structure,
  upright tool-window icons, regrouped toolbar controls and the native-dialog Add Existing path fix.
  GUI DLL rebuilt today at 08:38 local; the unchanged launcher retains its Nov 2 timestamp.
  `build-info.json` records source trees, binary hashes and acceptance limits.
- Astra approved integrated product tree `c59233c1` and fixture-only correction `722f4dca`.
  Native full verification passed 2674/2700 with 26 skipped. Windows build passed; the first focused
  run failed because the controlled LSP fixture held its name file open during a delayed response.
  Closing that stream retains the captured old response and permits Windows atomic replacement.
  Resulting tree `42d73a73` passed all 49 focused shell, language, Structure and project-edit cases.
  Logs: `build/verify-gui-c592-native.log`, `build/gui-c592-windows-tests.log` and
  `build/gui-fixture-fixed-windows-{build,tests}.log`. The corrected common fixture also rebuilt and
  passed 12/12 focused native cases in `build/gui-fixture-fixed-native.log`.
- Frozen tree `edbc895f` passed the full serial Windows quick gate: 2807/2828 tests, 21 skipped,
  one additional disabled, formatting, lint (2445 files), licences (103 packages) and feature checks.
  Logs: `build/verify-gui-serial-windows.log` and `build/verify-managed-main-20261103-092152.log`.
  The earlier two-job gate failed the managed C# debugger's third launch after source-edit
  invalidation, waiting for a paused frame. That unchanged test passed its isolated rerun in 16.46 s
  and the serial full run. Its cause remains unproven; no timeout or assertion was relaxed.
  The failure is retained in `build/verify-gui-combined-windows.log`; the focused passing rerun is
  `build/gui-managed-recheck-tests.log`. The separately copied file named
  `build/gui-combined-windows-failed-ctest.log` actually contains that passing isolated rerun,
  not the original failure; its filename must not be used as evidence of its contents.
- Staged startup, D3D11 and ConPTY checks passed. Actual private-desktop native-dialog Add selected
  nested Unicode/spaced source and header paths for both `.sln` and `.slnx`. Both projects built the
  added source and reopened with both nodes. Astra independently reconstructed the expected XML
  insertions and rehashed the original files: only the intended project/filter definitions changed.
  Normal and minimum-width (899 x 700) screenshots show unobstructed toolbar controls and upright
  rails. Real staged clangd populated Structure with `main` and its signature; activation navigated
  to `main.cpp:16:5`, and hide/show restored the symbols. Source bytes were unchanged and the owned
  processes exited cleanly. Astra audited these workflows and exact binary/tool hashes in
  `E:\FrostBuilds\cpp-preview-acceptance-20261103`. The staged app DLL still matches the verified build:
  `366fc3a0ef5f04cbbdfff5eacc07af101be7aa962b1594de44f42381418c8918`.
- The prior `codex-20261103-cpp-add` stage failed real native-dialog Add despite automated checks;
  it is not an accepted Add preview. The reviewed separator-only correction preserves strict path
  containment and alias refusal. Rename, CMake membership editing, full Lua Stop and production Unity
  debugging remain unfinished parallel work. This preview does not establish Rider parity or U1.
- Next GUI work adds real toolbar keyboard traversal and model-backed navigation breadcrumbs;
  its separate candidate is building and is not included in this preview. The separate CMake planner
  passes native repository tests (17 unit cases and one actual configure/edit-plan/reconfigure/build
  fixture), but no application writer is shipped. A separate fresh MSBuild evaluation correction has
  11 Windows cases and a reproduced stale-cache failure; B23 streaming/performance acceptance and
  generated-output lifetime remain open. Standalone Mono verifies loaded assembly/PDB bytes and
  debugger operations; its C++ protocol components pass 66 native tests, with the actual C++ transport
  and Unity Editor path still unfinished. Lua pending-launch integration and full Stop remain open.

## 2026-11-03: Add Existing integrated for combined verification

- The verified Windows removal checkpoint is committed and pushed as `1ad75f8`; its staged preview
  remains `E:\FrostBuilds\preview\codex-20261103-cpp-edit`.
- Root imported the independently reviewed Add Existing join without changing its product delta.
  Tree `cdcb52fe` built successfully and passed all eight focused Windows cases in the full environment:
  the label-registry test and seven Workbench project-edit cases, including Add with a real MSBuild
  build, removal, recovery and both managed-admission guards. Logs are
  `build/cpp-add-integrated-{build,tests}.log`. Full combined gates and staged Add acceptance are next;
  the delivered removal preview does not yet contain Add.
- Rename now has a reviewed recovery design and a bounded Windows no-replace primitive probe.
  Earlier wrong-name and sharing failures remain recorded; product transaction and dirty-buffer
  relocation are not implemented. A separate CMake membership-editing stream is beginning with
  configured backtrace ownership and a lossless syntax plan. These remain required product work.
- Structure is compiling on native Linux after review of actual Workbench lifecycle fixtures.
  Lua reservation handoff has focused IDE evidence while the matching engine build continues.
  Expanded standalone Mono debugging is diagnosing runtime protocol differences; failed breakpoint
  and frame assertions are preserved, and no Unity Editor debugging acceptance is claimed.

## 2026-11-03: C++ removal verified through the staged application

- Corrected tree `e414a17b` passed the full Windows quick gate: 2797/2819 tests, 22 skipped,
  one additional disabled; formatting, lint, licences and feature consistency passed, exit zero.
  Frozen integration tree `964fbcd6` passed the native Linux gate: 2666/2692 tests, 26 skipped,
  licence check 99 packages, exit zero. Product source is identical between those trees; later changes
  affect Windows-only test fixtures, the common test-label registry and documentation. The updated
  common verification tests also passed 50/50 on native Linux.
- The original Windows run failed three tests. The suite registry omitted the new MSBuild-tagged
  project-edit cases. Diagnostics identified ambient LuaLS discovery as an extra launch in the two
  scripted managed-admission fixtures. Explicit private missing C#/Lua server settings isolate those
  fixtures while retaining every admission, byte-preservation and exact process-count assertion.
  Astra reviewed the changes; all seven focused cases then passed in the full environment. The first
  C#-only correction and diagnostic failures are preserved, not reported as successful runs.
  Gate logs are `build/verify-cpp-integration-{windows,native}.log`,
  `build/verify-cpp-integration-corrected-windows.log` and their `-tests.log` companions; focused logs
  are `build/cpp-gate-fixes-final-tests.log` and `build/cpp-gate-fixes-native-tools.log`.
- Fresh stage `E:\FrostBuilds\preview\codex-20261103-cpp-edit` includes the reviewed ProjectHost
  and managed debugger payload. Startup, actual D3D11 rendering and ConPTY checks pass. Its app DLL
  SHA-256 is `d9d1594cc221d688fb3eb97e6c67ab44f6b6f53a5973eeb117bb8374f0bc22a9`.
  Actual private-desktop `.sln` and `.slnx` Remove actions deleted only the selected project/filter
  entries, preserved source bytes and dirty tabs, refreshed the tree and allowed successful builds.
  Build's Save All subsequently saved the dirty scratch text; this is distinct from the unchanged
  source immediately after Remove. Fresh reopen/build succeeded, and expanded-tree screenshots/UIA
  show the removed item absent while its source tab remains available. Astra audited the original
  evidence; final expanded-reopen captures close the earlier collapsed-tree evidence gap. Evidence is
  in `E:\FrostBuilds\cpp-preview-acceptance-20261103\remove-*`. App and ProjectHost binary hashes
  still match the final build. This is bounded Windows removal, not full CPP-03 or U1 acceptance.
- Separately, Astra approved Add Existing candidate `a2b504cc`: nested Unicode/spaced paths,
  source/header items and first-item insertion, with stale-filter, cross-configuration and imported
  dynamic-item refusal tests. Actual VS helper tests, Workbench Add 1/1 with a real MSBuild build, and
  prior removal/recovery regressions 3/3 pass. A Windows separator-boundary bug found by that test was
  fixed without admitting sibling-prefix paths. Prospective join `aa4b1687` preserves the final fixture
  corrections and was independently reviewed; integration and combined acceptance remain next.
  Rename is starting from a reviewed transaction/recovery design; dirty-document support remains
  required, alongside new-file creation, general solution changes and CMake structural edits.
- Lua wire-ID correlation and operation-lifecycle probes passed bounded tests; entry-pause ordering
  and owner-level Stop integration remain active work. The standalone Unity-bundled Mono probe
  verified Version and Dispose followed by fresh fixture execution. It did not attach Unity Editor or
  test breakpoints/values. A corrected guarded Version/Dispose probe also passes; the first expanded
  breakpoint experiment failed a location assertion and remains under diagnosis. A persistent
  Structure window has reviewed source and controlled lifecycle fixtures, with native build/testing
  next. These fixtures do not establish real language-server semantics. Full product scope is unchanged.

## 2026-11-03: C++ project-edit integration entering combined verification

- Managed/CMake GUI checkpoint `350cdd1` is committed and pushed. Its preserved stage-two binary also
  passed the final `.slnx` build/debug replay. The broader project goal remains active.
- Root integrated reviewed C++ candidate `0b36c5b6` onto that checkpoint as tree `1e26f155`, preserving
  the newer CMake opening and session-identity paths. Astra checked the four shared-file joins and
  verified that the new project-opening paths cannot bypass an active edit. All changed C++ files
  already pass formatting. Combined platform verification is next; no accepted edit checkpoint yet.
- The exact worker tree built successfully with the full pinned environment. Its managed admission
  test passed 1/1 and Workbench project-edit tests passed 6/6. These exercise real removal in `.sln`
  and `.slnx`, journal refusal/recovery, post-commit reload failure, and refusal while managed preparation
  or source capture is pending. The latter tests exercise actual Remove actions and verify that no
  helper or file mutation occurs; cancellation restores admission. Logs are
  `E:\FrostBuilds\cpp-integration-0b-{env-build,forward-test,removal-tests}.log`.
- An earlier worker invocation lacked the SDK environment, generated an invalid helper Python path
  and changed compiler commands by omitting sccache. That failed invocation is retained separately;
  regeneration with the complete `tools/env.ps1` environment corrected it. It was not a product failure.
- The edit feature remains narrow Windows removal of supported local items with explicit ownership
  checks and recovery. Add/rename, general solution changes, CMake structural edits and automatic
  recovery from arbitrary partial writes or power loss remain open. Linux shared-logic tests are not
  Linux project-editing support. No user answer is pending.

## 2026-11-03: Managed debugger and CMake GUI functional verification

- Combined tree `a640dbcb01030828b2bbc01f27e3779883e76665` passed all executed functional tests:
  Windows 2783/2805 with 22 skipped and one additional disabled; native Linux 2658/2684 with 26 skipped.
  Linux's full gate exited zero, including its 99-package licence check. Windows lint, 103-package licence
  check and feature consistency passed, but its original gate exited one for a single clang-format
  wrapping difference in `workbench.cpp`. The formatter correction `c08d6da` passes the formatting check;
  Astra verified that its tokens and whitespace-normalized source are unchanged. The original failed
  script is retained, not retrospectively reported as green. The extra Windows skip records the active
  Swedish keyboard layout rather than running the en-US-only equality test.
- Gate logs are `build/verify-managed-gui-windows.log`,
  `build/verify-managed-main-20261103-063725.log` and `build/verify-managed-gui-native.log`.
  Complete platform test logs are retained separately as `build/verify-managed-gui-*-tests.log`.
  Earlier stale-fixture runs and the model-publication failures remain recorded below.
- The final local Windows stage is `E:\FrostBuilds\preview\codex-20261103-cpp-gui-2`. Its app DLL SHA-256
  is `6522cd1b3e9d8a72605fa9915c46a701a8cd4e8e4e2d038dd072c0e24b9ba8a1`.
  Startup, actual D3D11 rendering and the ConPTY probe passed. Actual private-desktop checks on this
  exact binary verified positional CMakeLists opening and restart with a sibling solution, selected beta
  Run/Debug/Step and local value, Release-profile Run, `.sln` and `.slnx` Build/Debug/Step, and same-window CMake
  to MSBuild switching through the native file dialog. Screenshots show unobstructed menus and distinct
  Find Usages/Find labels. Astra checked the bounded evidence and hashes; these are not full U1 results.
- Managed support remains one trusted .NET 10 console module with verified portable PDB/source snapshots
  and the reviewed local source-built payload. C++ project editing and Lua debugging remain separate
  candidates. The C++ integration has reviewed cross-feature admission guards and tests being built.
  Lua detach cleanup passed real-host acceptance; a proposed general coroutine wrapper was rejected
  before product compilation because it changed normal error/close semantics. Cancellation-specific
  probes continue without counting Stop while paused as implemented. No user answer is pending.

## 2026-11-03: Work resumed; actual C++ GUI acceptance and reviewed GUI integration

- The user resumed the full goal after restarting with increased agent concurrency. The active runtime
  provides 12 worker slots plus root. The scope remains independent Rider feature/workflow parity,
  CMake, Lua, Unity and FrostEngine; the immediate delivery priority is a usable C/C++ preview and GUI.
- Managed integration tree `25d3086` passed the Windows functional gate: 2776/2797, 21 skipped and one
  additional disabled; format, lint (2429 files), licence (103 packages) and feature checks passed.
  Linux passed 2650/2676 with 26 skipped, but its licence scanner blocked opening a .NET runtime FIFO
  left in the test scratch directory. Root confirmed the blocked process and terminated only that
  scanner; this original Linux gate remains failed. The reviewed regular-file/nonblocking-open fix
  passes 40 Linux tests and 38 Windows tests with two Unix-only skips. The corrected scanner also
  passed against the original Linux build tree: 99 packages, no violations. Full combined gates for
  the subsequent GUI integration remain pending.
- Fresh stage `E:\FrostBuilds\preview\codex-20261103-managed-debug` installed the reviewed payload by
  its retained manifest digest. Startup, actual D3D11 rendering and the staged ConPTY probe passed.
  That stage precedes the new GUI changes. Managed support remains bounded to trusted .NET 10 console
  projects and one verified module; ADR 0073 and the build README now describe the implemented path
  and its source, toolchain and distribution limits accurately.
- Actual private-desktop tests of the earlier `codex-20261103-unity-controls` stage opened `.sln` and
  `.slnx`, restored a solution session, built and ran copied MSBuild projects, saved an editor change
  during Build, displayed compiler diagnostics and navigated a Problems entry to its source. Real
  breakpoints, stack/locals and Step Over passed for both MSBuild and CMake fixtures; CMake also
  configured, built and ran. Evidence is under `E:\FrostBuilds\cpp-preview-acceptance-20261103`.
  These are bounded Windows workflows, not full U1 or broad project-fidelity acceptance.
- Reviewed GUI integration `7f99bbf` built, but its initial 43-test run used stale CMake and Unity fixture
  executables because root omitted their separate build targets. That run does not validate the new
  regressions. The corrected matching run on `625866e` passed 41/46: five CMake Run/Debug tests failed
  after observing service completion before the queued displayed model was ready. The worker is
  checking synchronization without removing the displayed-model admission guard. A name-only wait
  subsequently passed 45/46, but reopening could still expose an older model with the same target name.
  The returned Busy error confirmed this. The reviewed exact displayed/service-model readiness query
  and test wait now pass all 46 matching focused tests on `352a94b`; both earlier failures are retained.
  The integration makes direct CMake
  project opening and the chosen Run/Debug target clearer, binds target admission to the displayed
  model, keeps the unopened Unity controls panel from drawing over the menu, and distinguishes Find
  Usages. The subsequent reviewed toolbar candidate `976b174` adds functional CMake profile and target
  selectors and restores solution selectors on teardown. Its combined product source is `5ca074e`;
  the matching build and corrected focused tests passed. Actual stage `codex-20261103-cpp-gui` also
  passed startup/render/terminal smoke checks and GUI selection/run of two distinct targets, debugging
  the second target and changing Debug to Release. It predates the read-only readiness query. A separate
  CLI check found positional CMakeLists opened only as a file; reviewed correction `d3248f7` is now
  integrated as `4da0cfd`, preserving explicit CMake identity through recent/session reopening even with
  a sibling solution. The combined full gates and matching staged CLI check remain pending.
- C++ project-edit corrections `c16d3062` received Astra approval and passed the retained Windows
  helper, staging, cancellation, build/run exclusion and Workbench tests. The separate post-commit
  reload-failure regression `704e8f49` passed 1/1 and received review. Native compilation is running
  in its isolated worktree; this feature is not yet integrated or accepted on main.
- Lua engine stack/source tests passed 27 cases with 2042 assertions. Real FrostEditor-to-Workbench
  evidence now includes an explicit ended debug session, but it exposed premature endpoint cleanup
  during Play. The worker is correcting that lifetime problem. Stop while paused also remains open:
  review identified a Lua coroutine hook-error cleanup hazard that must be resolved. No complete Lua
  debugger, graceful host shutdown or whole-project completion is claimed. No user answer is pending.

## 2026-11-03: Paused for the user's application restart

- The user requested all subagents stop so they can quit cleanly after setting agent concurrency to 12.
  The current session still advertised four total slots. The project goal is paused, not complete.
- Main HEAD remains `d22ba31`; the managed integration is staged but uncommitted. Combined source tree
  `3b0f08cd2dba355f0caa1d425dc675cc8abb6c8b` completed both full functional gates with one failure
  each: `managed_pdb_guard` lacked the required integration-test resource lock. Windows passed 2775/2797
  with 21 skipped and one additional disabled; Linux passed 2649/2676 with 26 skipped. Format, lint,
  licence and feature checks passed. `RESOURCE_LOCK frost_desktop` is now staged, but its matching
  reconfiguration and verification remain pending. Neither original gate is being called green.
- Astra's C++ review found two blockers in candidate `2ef3e91`: private recovery metadata must bind the
  exact journal contents, and edit admission must exclude RunService property resolution, including runs
  that skip building. The three Workbench removal/recovery tests pass, but the candidate is not accepted.
- GUI work started toward the user's usable C/C++ preview priority. Unbuilt tree `88f2e36` improves
  direct CMake project opening and shows the executable chosen for Run/Debug. Trust/configure guidance
  remains open. Root's provisional preview estimate was 1–2 days of uninterrupted work, subject to real
  staged-workflow acceptance; it is not a completion guarantee or a reduction of the whole-project scope.
- Lua engine tree `572d674` remains untested: its resumed build hit MSVC C1090 PDB RPC error 0x6BA,
  and the owned retry was stopped before linking. The worker verified its process tree had exited.
  The real-host IDE acceptance draft `057a3b16` is also unbuilt. Existing passing IDE focused tests remain
  separate evidence. Continue from `E:\FrostBuilds\orchestration\root-handoff-20261103-current.txt` and
  the Lua and GUI worker handoffs named there. Preserve all uncommitted work and frozen candidate trees.

## 2026-11-03: Managed integration preparation; C++ removal and Lua stack work continue

- C++ remains incomplete. The real Workbench removal attempt refused before modifying files with
  an XML source-span validation error. An adjacent-whitespace correction passes helper regressions but
  did not resolve the Workbench failure; project versus filters validation is being investigated. Build
  exclusion and recovery UI drafts remain unaccepted; add/rename, CMake editing and fidelity remain open.
- Managed component tree `9a15886f0cb6b16149f298a2192ba4ee99daee84` passed native ext4 Linux UI
  14/14, app 7/7, build 109/109 and debug 41/41. Its real Workbench fixture exercises Save All, breakpoint,
  local value, step, continue/session end, source-edit cancellation, Stop, trust revocation and a reused
  source window. Windows component tests passed previously. These fixtures do not assert debuggee exit
  code or stdout. Logs are `E:\FrostBuilds\managed-debug\ide-linux-*-v11.log`.
- Root imported the reviewed managed component onto `d22ba31`, excluding worker progress, as uncommitted
  tree `f4d5bb6bdce1a54555e711ffc00f0ac9793fa7f4`. Astra verified 46 identical worker files and five
  shared-file joins; both Unity and managed includes are preserved. The preliminary Windows app/debug
  build, changed-source formatting, frost-lint (2425 files) and feature consistency passed. Full combined
  gates remain pending; this is not a committed acceptance checkpoint.
- Astra approved packaging candidate `cedbd6946c731b3d1851d2b3f820ed5805941d0e` within its stated
  boundary. A fresh Windows source build, manifest-gated installation into private scratch and real
  Workbench test using the relocated adapter/verifier passed. The payload manifest SHA-256 is
  `e4352d7b28e328742db7c12e9485605983ddfcb132c77e7006086f3d4b2b3e18`. Installed default-path
  discovery needs a correction/test; native recipe and combined gates remain. Existing pinned tool roots
  and recorded executable hashes are not a full reproducible-release claim.
- Astra approved the Lua stack/source corrections: oversized encoded stack replies return a bounded
  error without resuming execution, and source-request epochs discard stale UI replies. Matching builds,
  real engine-to-Workbench acceptance and full engine/platform gates remain. Stack/source support does
  not close breakpoints, stepping, variables or complete Lua debugging. No user answer is pending.

## 2026-11-03: Explicit C++ completion inventory

- Unity controls checkpoint `cbab971` is committed and pushed. PLAN Appendix B.3 now records separate
  C++ acceptance scenarios for project reading/fidelity, MSVC builds, structural edits, native debugging,
  CMake and language intelligence. Existing passing workflows do not close those broader scenarios.
  The Unity controls status now reflects the committed bounded checkpoint and its remaining gaps.
- The dedicated C++ project-edit worktree has a VS-backed ownership/removal and Windows transaction
  prototype. Corrected tree `46626e1afc0981c41f64c9d3189e24b4f9bf38bb` passes scratch refusal/recovery
  tests and a copied real VS solution build; independent re-review is pending. Import/global-input
  enforcement, TrustStore admission, product recovery and UI are not integrated. Controlled process exit
  after one flushed write is not evidence of partial-write or power-loss recovery.
- Lua source capture and the managed application workflow continue in isolated worktrees. Their changing
  candidates are not merged or counted as accepted features. Main remains at the verified product source
  checkpoint while these candidates receive review and matching-build tests. This entry is documentation
  only; feature consistency and whitespace checks passed.

## 2026-11-03: Bounded Unity controls acceptance and continuing C++/debugger work

- The reviewed Unity controls integration passed the combined gates recorded below and two subsequent
  real-Editor Workbench runs: `run-1793671152178932200` and `run-1793675975482702300` under
  `E:\FrostBuilds\unity-controls-scratch-20261103`. Each passed all seven checkpoints. Stop was
  dispatched immediately and observed after 53 ms / 81 ms; test durations were 7.582 s / 9.502 s.
  Each owned job exited normally, source/meta remained unchanged, and nine preference changes were
  restored with zero full-key differences. This is production Workbench broker/panel acceptance in a test
  rig, not a staged application-window controls test or Linux Editor acceptance.
- The earlier Stop timeout remains unexplained. Diagnostic run `run-1793670919737541400` failed before
  Stop while publishing the observer request; its owned job also exited normally with exact preference
  restoration. Terra replaced the shared request file with immutable per-checkpoint markers, avoiding
  concurrent read/truncate access, and added status/timeout evidence without weakening any assertion.
  Astra approved that change and checked the first successful marker run. Do not infer either failed
  run's cause solely from subsequent passes. Explicit busy feedback and same-domain uncertainty recovery
  remain follow-up work; full Unity logs/tests/debugger workflows remain open.
- Final diagnostic test source was formatted and rebuilt on both platforms. Supplemental broker tests
  passed 5/12 on Windows (seven platform/opt-in skips) and 9/12 on native Linux (three opt-in skips), logs
  `build/unity-marker-final-windows.log` and `build/unity-marker-native-corrected.log`. An initial native
  invocation used the wrong executable path after a successful build; it ran no tests and was corrected.
  Product source is unchanged from the full-gate tree `796d6a8ab8b8fe342253f8754903a67e0fbdcfb4`.
- A model-capacity interruption paused root/Astra coordination while Terra workers continued. Work is
  preserved and coordination resumed. Lua tested host snapshots are engine
  `d1e6db3984d3241b883c80912e120ac61dfe988e` and IDE `7f8f44ef03b83b436e437c337488759289f234e4`:
  Windows transport 8/8, editor activation/teardown 3/3, IDE debugger 6/6 and automation 6/6 passed.
  Source-capture and frontend attachment drafts remain separate, under review/build, not accepted.
- Astra approved the managed source-built adapter and 21-file per-platform scratch stages, plus the
  one-module PDB/source-checking helper. No distribution or complete app workflow is approved. Windows
  build/debug component tests passed 112/112 and 41/41. App integration is being compiled and reviewed;
  build/query property agreement, pending-owner exclusion and source/trust lifecycle still need correction.
- C++ is not complete: real MSBuild `.sln`/`.slnx` builds and LLDB-backed MSBuild/CMake workflows are
  tested, but full solution/project fidelity, structured project edits, advanced debugging and CMake
  language/cache/script-debugging features remain outstanding. Editing source text does not establish
  correct project-definition updates. These remain part of the whole-project goal.

## 2026-11-03: Unity combined acceptance investigation; debugger work continues

- Project-index checkpoint `0e0a501` is committed and pushed. Reviewed Unity controls tree
  `910417e8805660db4e83e5d4940636b841412590` was imported onto it as staged tree
  `796d6a8ab8b8fe342253f8754903a67e0fbdcfb4`. Astra checked all 27 imported files against the
  approved worker snapshot. Combined Windows passed 2756/2777 (21 skipped, one additional disabled)
  and native Linux passed 2629/2655 (26 skipped); format, lint (2394 files), licences and feature
  consistency passed. Logs: `build/verify-main-integration-20261103-022723.log` and
  `build/verify-unity-controls-{windows,native}-20261103-tests.log`.
- Fresh stage `E:\FrostBuilds\preview\codex-20261103-unity-controls` passed startup, Direct3D 11
  rendering and ConPTY. Its DLL matches the main build SHA-256
  `eacaefd203c06ad78f8862625251f8c4283c78f47d2226e4e0d363e154fa3006`.
  All 19 package files match source/stage/deployment after backing up and synchronizing six scratch
  package files that differed only in line endings.
- Combined-main real-Editor run `E:\FrostBuilds\unity-controls-scratch-20261103\run-1793670152620894000`
  FAILED after 67 seconds waiting for the panel's stopped state. Initial, playing, paused, stepped and
  resumed observer checkpoints exist; stopped/revoked do not. The cause is unconfirmed. Owned Unity
  exited 0, its job was empty, and all nine changed preference values were restored to the exact current
  typed baseline with zero differences. This does not recover the earlier lost UnityConnect baseline
  documented below. The controls integration remains uncommitted pending investigation and acceptance.
  Terra is adding diagnostic-only panel status and independent observer evidence, preserving assertions.
- Lua's internal transport checkpoint received bounded Astra approval; it is not a usable complete Lua
  debugger. Corrected host-activation trees are IDE `52dc193faf136a3340691d5218f2c3ae647fb076` and
  engine `c0aca41b62351a9ffa7cf1706c21d105bb943f5b`, awaiting independent review/build. They address
  abandoned endpoint recovery, request/event correlation and revocation before script teardown.
- Managed debugger source builds and relocated scratch DAP/enum probes now pass on Windows/Linux.
  Pinned inputs and licences were audited, but final cumulative patch/stage review and actual IDE
  build/debug integration remain. The partial runtime archive is not an approved input; builds use the
  verified pinned Git checkout. No managed debugger distribution or complete user workflow is accepted.
- Next: resolve Unity's real-Editor failure, finish reviewed Lua/managed debugger slices and continue the
  full project inventory. The whole-project goal remains active; no user answer or approval is pending.

## 2026-11-03: Verified project-tree preparation and publication checkpoint

- Folding checkpoint `a968580` is committed and pushed. Project-index worker tree
  `742005482b029f537d5468bc5fb851e518d5c902`, relative to baseline
  `de5eccf27e4adad18b7933308f3c45cb38df7736`, received Astra approval and applied cleanly on top.
  Combined tested tree is `e79e7d50ce8541f8013cc20c4e84298d2249ee3f`; its 1167 changed source/ADR
  lines exactly match the approved delta, excluding patch context and progress. Astra also checked the
  join with existing folding/display-column changes. Subsequent changes are documentation only.
- Project files and initial solution candidates are prepared in worker jobs, then published through a lazy
  Qt model. Active search uses cancellable snapshot/query generations. Review corrections prevent Enter
  or forwarded navigation from activating a stale hidden selection, restore expansion in bounded batches,
  and retire replaced/unpublished snapshots off the GUI thread. Windows focused tests pass 26/26.
  ADR 0072 retains limits around individual sorts, very wide Qt expansion, initial solution enumeration
  and the explicitly synchronous count API; this is not completion of all navigation responsiveness.
- Combined Windows passed 2748/2767 (19 skipped, one additional disabled); native ext4 Linux passed
  2621/2645 (24 skipped). Format, frost-lint (2377 files), licence checks (103 Windows / 99 Linux packages)
  and feature consistency passed. Logs: `build/verify-main-integration-20261103-020714.log`,
  `build/verify-index-windows-20261103-tests.log`, `build/verify-index-native-20261103-tests.log`.
- Stage `E:\FrostBuilds\preview\codex-20261103-project-index` passed startup, actual Direct3D 11
  rendering and bundled ConPTY input. Built/staged DLL SHA-256 matches
  `6c9a035c8d984c936efcb1e1699cbbdf80f3447ea2e0faa74ad714dda37bb594`.
  The private-desktop staged-window probe opened the existing Unity scratch project/source, persisted one
  tab at line 3/display column 39 for requested UTF-16 column 40, preserved source/meta and exited 0.
  It launched no Unity Editor. All 75 WM_NULL samples responded during the 15-second observation after
  first frame, with no freeze reports; neither scan completion nor numerical B5 is inferred. Evidence:
  `E:\FrostBuilds\project-index-window-20261103\result.json`, `outer-output.log` and profile logs.
- Unity controls candidate `910417e8805660db4e83e5d4940636b841412590` is source/evidence approved
  by Astra, awaiting integration and combined gates. A real Windows Editor passed all seven production
  Workbench broker/panel test-rig checkpoints, including Play-entry domain reload, pause frame 107 to
  step frame 108, resume/stop and trust revocation. The exact typed preference baseline was restored
  (nine changed values, zero differences); source/meta remained unchanged. Actual evidence is under
  `E:\FrostBuilds\unity-controls-scratch-20261103\run-1793667916039553200`.
  The earlier checkpoint-read failure remains a failed run with unconfirmed cause; bounded complete-read
  retries preserve all original assertions. Astra independently checked both runs and the recovery.
  Native focused controls/broker/loopback tests pass 6/1/3, with two unavailable Unity fixtures skipped;
  portable C# probes pass separately. Logs: `astra-native-focused.log` and `astra-native-csharp.log` in
  the same scratch root. No Linux Editor, full staged-window controls or separate transient disconnect
  acceptance is claimed.
- Lua engine regression compilation continues in its isolated engine checkout; IDE source-reference
  navigation refusal is being built and tested. A managed-debugging Terra worker has verified direct
  .NET 10 adapter behavior on Windows/Linux, but dependency selection remains unaudited. It is researching
  pinned, licensed Roslyn/dbgshim replacements and a reproducible source build; no managed debugger is
  accepted. Next: commit/push this index checkpoint, integrate reviewed Unity controls, continue Lua and
  managed debugging and the remaining whole-project inventory. No user answer is needed.

## 2026-11-03: Verified folding, IME and Unicode restoration checkpoint

- Astra approved folding/Unicode navigation candidate `96fc0f4dbb02c98cbeccffe51ff32f046506d7b7`
  against inherited baseline `a671d05418f450da59cccb86830409d47db42c07`. Its source/ADR delta applied
  cleanly to main, preserving the accepted Git and Unity bridge. Product source snapshot before this log
  entry is `aa6df3e88e39b8a4c7d20189d01ca428a9fc8432`; the tested staged tree including that entry is
  `18c2fa2ea7e803eb57ce9a0d78909ac064332147`. Root compared the changed-line payload against the
  approved worker delta exactly, excluding progress and patch-location metadata. Combined gates passed;
  subsequent changes are documentation only.
- The reviewed implementation provides nested persistent folds, local projection updates, gutter/actions,
  previews, C++/Lua/C#/CMake syntax ranges, navigation reveal and session restoration. It fixes persisted
  grapheme/display columns being restored through the byte-column API while preserving external byte callers.
- Review found an IME folding blocker. Its correction also fixed synchronous syntax updates not scheduling
  fold queries and programmatic composition commits leaving keyboard routing in preedit mode. Both platforms
  pass six focused IME cases, including actual gutter input, direct folding, exact text/caret, keyboard Ctrl+Z,
  selection replacement and commit-plus-new-preedit. Each platform passes three app restoration/history cases.
  Earlier focused text/editor tests and Windows WARP folded-frame parity passed; Astra independently replayed
  10 Windows tests and checked the final native/app logs. Numerical B5 remains unmeasured under feature-first
  rules; defensive coordinate-limit recovery can still discard fold state near the representable limit.
- Combined Windows: 2738/2757 passed (19 skipped, one additional disabled); native ext4 Linux:
  2611/2635 passed (24 skipped). The extra Linux skip is the new Windows-only folded renderer parity
  case. Format, frost-lint (2375 files), licence checks (103 Windows / 99 Linux packages), and feature-matrix
  consistency passed. Logs: `build/verify-main-integration-20261103-013323.log`,
  `build/verify-folding-windows-20261103-tests.log`, `build/verify-folding-native-20261103-tests.log`.
- Fresh stage `E:\FrostBuilds\preview\codex-20261103-editor-folding` passed startup, actual Windows
  QRhi/Direct3D 11 rendering and bundled ConPTY input (1/1) on a private desktop; logs are in its sibling
  `-smoke` directory. Built/staged `frost_app.dll` SHA-256 matches:
  `c68adff8ef795c3f2e683c8ac89ddd0e19e74b8c38677b16ad42bbc649190fa3`.
  Launcher SHA-256: `cc83ccb69086032bddfc99a7d1d9ddd3164b836a76e584037b13f96795dbb885`.
  All 13 staged Unity package files match source. Language servers remain external developer tooling;
  this is a tested Debug preview, not a finished release package.
- The project-tree worker has begun the queued scan-publication fix in `codex-project-index`, baseline
  `de5eccf27e4adad18b7933308f3c45cb38df7736`. Its draft has 21 focused Windows passes and is adding
  asynchronous active-query and initial-solution preparation; latest changes still need rebuild/review.
  Lua's engine transport/hook tests now pass six cases/119 assertions including authenticated socket pause,
  continue/disconnect, reconnect generations and active-debug watchdog/coverage. A usable end-to-end Lua
  debugger is still incomplete. Astra found terminal adapter reads could leave a paused engine connected,
  and output saturation could lose state changes. Both have source fixes; IDE focused tests pass 5/5,
  while the engine's matching slotted build and regression tests remain pending. Scene-host propagation,
  source revisions and the usable end-to-end protocol adapter remain development work.
- Revised Unity controls passed portable replay/4100-connection tests and Windows reload/trust tests. Astra
  found a transient same-generation reconnection bug and two native-transport bounds/deadline issues;
  candidate `d5dc0dc1b24eaaf692eb19ef1927e23993eb0b1b` contains corrections and passed Astra source review.
  Unity Mono's unimplemented `WindowsIdentity.User.Value` path was replaced by native Win32 identity and
  pipe operations. A real Editor probe against prior candidate `5563a240` completed control assertions
  through a synthetic broker/client, including play/pause/step/resume/stop and reload identity. The harness
  exited 1 on preference cleanup and withheld its success JSON; per-step/frame values were not durably
  recorded. Subsequent guarded recovery restored five exact typed GameView geometry values, with no
  conflicts and full-key equality to this run's durable baseline. Evidence is under
  `E:\FrostBuilds\unity-controls-scratch-20261103\prefs-1793666567872552200-recovery-*`.
  This does not recover the earlier lost value below. Actual Workbench-to-Editor control acceptance,
  final acceptance-evidence review and native/combined gates remain outstanding.
- Next: commit/push this reviewed folding checkpoint, finish and review the active Unity, Lua debugger and
  project-index slices, then continue the remaining parity inventory. The entire project goal remains active;
  no user answer is currently needed.

## 2026-11-03: Unity-controls probe preference preservation issue

- The accepted staged-window bridge evidence below remains valid. A subsequent, separate Unity-controls
  worktree probe failed before announcing its session; it sent no control command and is not acceptance.
- That later probe detected one global EditorPrefs value outside its six-value restoration list:
  `UnityConnectUrlConfiguration_h3045770047`. Its exact typed prelaunch value was retained only in the
  exited Python process, so it cannot now be restored reliably. Older exports are not an exact baseline and
  were not applied. The current value is retained locally under current-user DPAPI encryption, without printing
  its contents. The user was informed. Do not claim all preferences from this controls probe were restored.
- Further live Unity probes are on hold pending review of the new harness's durable encrypted full-key
  snapshots and conservative restoration. It fsyncs the typed baseline before launch, preserves unrecognized
  or concurrently changed values, and checks the complete key afterward. A no-Unity DPAPI self-test passed.
  Harness: `E:\FrostBuilds\unity-controls-scratch-20261103\run-control-durable.py`.
  This does not recover the missing earlier value. Source work and builds continue; the full goal stays active.

## 2026-11-03: Staged Unity receiving-window acceptance and follow-up findings

- Verified Git/Unity checkpoint `c7231b7` was committed and pushed to `origin/main`. The whole project goal
  remains active; development continues in three isolated Terra worktrees with Astra review.
- A subsequent real Unity request reused the actual staged FrostIDE application and existing clean tab on a
  private Windows desktop. The app exited normally and persisted one tab at line 3, display column 39,
  matching Unity's UTF-16 column 40 after the fixture's astral character. Source/meta bytes stayed unchanged;
  six EditorPrefs values were restored with zero whole-key differences. The stage and source are unchanged.
  Evidence: `E:\FrostBuilds\unity-stage-window-20261103\final-output.log` and
  `trusted-final/result.json`, with application/Unity logs and isolated profile alongside them.
- Probe corrections are explicit: the initial fresh untrusted profile stopped at a trust dialog, before broker
  registration. The successful probe trusts only its owned scratch root and waits for the recorded first frame.
  A second oracle incorrectly expected a byte column in the session JSON, whose column is the display/grapheme
  count; the corrected fixture-specific oracle checks that coordinate. Python's private-desktop wrapper needed
  explicit UTF-8 mode to retain Unicode diagnostics. No product change or trust decision in the user's profile
  was made. Dirty-buffer handoff continues to have separate Workbench-rig evidence.
- Source inspection found a likely existing restoration/navigation mismatch: `DocumentEditorView::viewState`
  saves a display column, but `restoreViewState` calls the byte-column `goToLine` API. Navigation history has
  the same pattern. Terra's editor agent is testing and correcting this as functional session work.
- The actual GUI probe also retained a 2678 ms main-thread stall during project scanning on the loaded Debug
  host. Symbolized FrostIDE frames lead through `ui::Workbench::pollScan` and navigation-path indexing; this
  is a diagnostic observation, not a controlled B5 measurement. Retained trace:
  `build/unity-stage-ui-freeze-symbolized.log`, with the source freeze JSON under the probe's `trusted-run`
  profile. Incremental/background scan publication needs follow-up before full product completion.
- Astra corrected an earlier folding-review premise: new ADR 0069 introduced the eager O(log f + k) metadata
  formula; it was not a baseline B5 requirement. The baseline requires logarithmic coordinate mapping, local
  display patches, unchanged-line reuse and the unchanged numerical latency targets. The agent now addresses
  real local-update fallbacks and repeated endpoint-group reconstruction, documenting actual metadata cost.
  No user budget was weakened. Folding, Lua debugging and Unity controls remain unaccepted work in progress.

## 2026-11-03: Verified Git workbench and Unity bridge checkpoint

- Git worker tree `8d2097b8d6403e3ab3972e97914cbbdea9bc0c7a`, its exact test-label inventory
  correction `2996b4ca40e82b6202e7c80c6030e7165d1e3707`, and Unity worker tree
  `f9122c32ba44ea52f1c3d2318935fe69d81ddbbf` received Astra review. Astra approved the combined
  join at `50ee225d221b6eb6b654b22c99541d4977d89b98`. A final clang-format-only correction produced
  source tree `e295c5a0497a2a6e1db194bfe305749b812c83cb`; Astra independently verified this narrow
  delta and the evidence boundary. Subsequent changes are documentation only.
- Combined native ext4 Linux verification passed 2551/2574 (23 skipped), including real LuaLS and C#
  integration. The first combined Windows run passed functional tests but found one formatting violation.
  After correction and rebuild, the full Windows gate passed 2677/2696 (19 skipped, 1 disabled), format,
  frost-lint (2371 files), licence checks (103 Windows / 99 Linux packages) and feature-matrix consistency.
  The formatting correction is entirely in the Windows conditional branch; Linux behavior is unchanged.
  Logs: `build/verify-main-integration-20261103-003948.log`,
  `build/verify-git-unity-windows-20261103-final-tests.log` and
  `build/verify-git-unity-native-20261103-tests.log`. Skipped real-engine/debugger scenarios retain their
  earlier separate evidence; neither skips nor matrix consistency are counted as completed features.
- Development stage `E:\FrostBuilds\preview\codex-20261103-git-unity` passes waited startup,
  actual Windows QRhi/D3D11 rendering and the staged ConPTY Shift+Enter test. Its application DLL matches
  the tested build: SHA-256 `AE7FAD1148F7453AC521EBB65A802A59583C85528982AE7E752A96EC7269A824`.
  All 13 staged Unity package files match main source. Logs/profile are in the sibling `-smoke` directory.
- An actual Unity 6000.6.4f1 request through the unchanged main client and Workbench test rig passed 1/1:
  dirty-tab reuse, the exact UTF-16 location with astral and unsaved non-ASCII text, and source/meta preservation.
  Six EditorPrefs values changed and were restored, leaving zero whole-key differences. The built executable
  and DLL match the stage. This does not establish a staged receiving application window. Evidence lives in
  `E:\FrostBuilds\unity-stage-acceptance-20261103`. The first new harness profile hid Unity's existing
  entitlement (exit 198); inheriting the existing HOME/USERPROFILE while isolating application data resolved
  it without activation or sign-in. Existing package meta files were preserved; Unity's trailing YAML spaces
  are ignored only when checking their equivalence in the scratch harness.
- Git now connects discovery, trust, status/markers, dirty-buffer diff, selected commits and branch/push
  controls. Broader M5 operations remain. Unity now supplies an original external-editor package and exact
  generation-based managed context; full compiler options, project/package UI, Linux Unity Editor acceptance,
  controls, logs, tests, debugging and wider Unity workflows remain. Language tools remain external to the stage.
- Continue the entire agreed project. Folding's functional draft is under Astra architectural review because
  its strict incremental update bound is still unmet. Lua debugging remains under development in isolated IDE
  and engine worktrees; the first engine test build is not yet linked. Unity controls have started in
  `codex-unity-controls`, with inherited staged baseline `e295c5a0497a2a6e1db194bfe305749b812c83cb`.
  No budget was weakened and no milestone checkpoint is full-project completion. No user answer blocks work.

## 2026-11-03: Reviewed Git and Unity candidates integrated for final gates

- Last verified commit remains `3e5df23`. Git tree `8d2097b8d6403e3ab3972e97914cbbdea9bc0c7a` and
  Unity tree `f9122c32ba44ea52f1c3d2318935fe69d81ddbbf` have Astra approval for their respective slices.
  Both source deltas are now staged together. Three merge conflicts retained all existing Find/Git shutdown
  cleanup and advanced Lua tests while adding Unity tests and the context-revision check.
- The first Git-only combined run built successfully on both platforms and failed only the test-label inventory:
  Windows 2670/2689 (18 skipped, 1 disabled, 1 failed), native 2542/2565 (22 skipped, 1 failed).
  Product tests passed. Terra added the exact `WorkbenchGit.` prefix to the expected Git suites without weakening
  kind/tag/lock assertions; Astra approved the one-file correction in tree
  `2996b4ca40e82b6202e7c80c6030e7165d1e3707`. It is now included before final combined gates.
- Unity publisher reads use bounded verified regular-file handles; validation precedes the unchanged-content
  return. POSIX publication uses anchored directory descriptors. Windows pins ancestors with GENERIC_READ and
  read-only sharing: a real FSCTL test proved attribute-only handles insufficient, while the stronger pin rejected
  junction conversion. Actual Unity Mono synchronization, live-junction rejection, failed-generation preservation,
  fresh player/editor semantics and Windows dirty-generation replay pass. Linux portable publisher tests cover
  FIFOs, live links, aliases and ancestor swaps. EditorPrefs changes were restored and compared after each run.
- Apparent source-path and Unicode-definition failures were probe interpretation errors: real compiler execution
  preserves distinct percent/space source files, and decoded URI identity preserves the original Unicode path.
  MSBuild DLL-reference escaping does require the reviewed design-time reference handling. A final-file swap at
  File.Replace was not directly reproduced; Astra found no confirmed defect and recorded this validation limit.
  Actual Linux Unity Editor, unsupported compiler arguments/response files/analyzers and wider Unity tracks remain.
- Folding continues in its isolated worktree with Astra's indexed-projection/nested-range design. Functional
  milestones are passing, but the complete incremental contract and final application/platform acceptance remain.
- Lua debugging now has a Terra implementation agent and Astra design assistance. IDE worktree `codex-lua-debug`
  has staged baseline `bda856487baf348ebfbf3d6ef74400c7c092b67a`; isolated engine worktree
  `D:\dev\frostide-lua-debug-engine` branches from `8237e1ecfeb9456c231ea30e41c23c75cd426a2d`.
  Transport, cooperative hooks, watchdog preservation and source identity are under development; no Lua debugger
  is accepted yet. The canonical engine checkout remains untouched. The whole agreed project goal remains active.

## 2026-11-02: Reviewed Git candidate staged; Unity and folding continue

- Last verified commit is `3e5df23` (advanced Lua editing). Astra approved final Git worker tree
  `8d2097b8d6403e3ab3972e97914cbbdea9bc0c7a` against baseline
  `6e48fa0ea4f1cc18c75586327c654d87b2dd7af9`. Its source/ADR delta applied cleanly to main, without
  replacing the progress log. Combined-tree gates have not yet run; this is not an accepted new checkpoint.
- The integrated candidate connects repository discovery, trust, Commit/diff/branch controls, local status
  refresh, editor/tree colours and dirty-buffer workflows. Review corrections prevent pre-trust filter execution,
  stale queued operations and hunk rollback, lost recovery indexes and same-size edits hidden by changed index
  timestamps. Timestamped atomic writes preserve the conservative timestamp before publication.
- A failed/interrupted commit with changed HEAD leaves the real index untouched and retains private recovery
  files: an independent ref update means provenance cannot safely be inferred. Windows exceptional replacement
  failures retain original and replacement at explicit reported paths. Final linked Windows/Linux binaries each
  pass seven real-Git recovery/provenance cases and two filesystem cases; Astra independently reran the external
  ref regression and filesystem tests. Exceptional Windows OS errors were source-reviewed and their decisions
  simulated, not induced in the OS. Ambiguous recovery remains manual.
- Unity's real fresh generation and player language-server checks preserve distinct literal-percent and space
  DLLs. Actual compiler execution proved the apparent source-path problem was MSBuild display unescaping;
  original Compile item generation is retained. Fresh editor-profile and extended-path checks/re-review remain.
- Folding has a functional draft and native mapping/input evidence, but its vector-based per-edit rebuild
  violates the incremental complexity contract. Astra design assistance will precede replacement with indexed
  projection/anchor structures; latest Windows verification and complete workflow acceptance remain.
- Next: complete Unity review, combined Windows/Linux gates and staged smoke checks; continue the entire PLAN.
  Another engine checkout's CPU-heavy tests have slowed builds. No unrelated process was changed, and no user
  answer blocks progress.

## 2026-11-02: Verified advanced Lua editing checkpoint; Git, Unity and folding continue

- Advanced Lua editing is integrated and independently approved (Astra reviewed worker tree
  `0cadc6a33cc9d324a3de8437ec6f60fcbd47eac1`). The combined source snapshot
  `a671d05418f450da59cccb86830409d47db42c07` passed Windows 2636/2654 (18 skipped, 1 disabled) and
  native ext4 Linux 2508/2530 (22 skipped), with real LuaLS 3.19.1, generated FrostEngine API and the reviewed
  C# server enabled. Format, frost-lint (2345 files), licence checks (103 Windows / 99 Linux packages) and
  feature-matrix consistency pass. Only documentation was updated after these gates.
- Effective formatting distinguishes indentation width from tab width and rejects stale settings/document
  responses; real document/range formatting, undo/redo, snippets and keyboard parameter hints pass.
  Lua-specific UTF-16 negotiation addresses the independently reproduced LuaLS legacy UTF-8 failure.
  Non-BMP characters before actual edit/signature positions are tested; C++/C# encoding offers are unchanged.
- Development stage: `E:\FrostBuilds\preview\codex-20261102-lua-editing`. Its application DLL hash matches
  the tested build. Waited startup and real Windows QRhi/D3D11 render selftests report PASSED; the staged
  ConPTY Shift+Enter/input test passes 1/1. Logs/profile are in the sibling `-smoke` directory. Language
  tools remain external; this is not a bundled release or full-project completion.
- Git remains isolated. Astra approved the pending-index recovery and hunk-generation fixes, but a broader
  real-Git run then exposed a production racy-index defect: copying the index advances its timestamp and can
  hide same-size edits. Deterministic reproductions confirm it; conservative timestamp handling and atomic
  publication are being corrected and require fresh review/platform evidence before integration.
- Unity remains isolated. Actual Unity and managed-semantic evidence exists, but MSBuild reference resolution
  decodes literal percent escapes again after item evaluation. End-to-end metacharacter handling and the
  trust-gated, no-follow/nonblocking metadata reader are still being completed and reviewed.
- Interactive folding is assigned to Terra in `codex-editor-folding`, baseline
  `a671d05418f450da59cccb86830409d47db42c07`. The source audit clarified that the fold display layer was
  an identity placeholder and only Lua supplied syntax ranges. Initial C++ ranges and mapping tests are
  development evidence only; mapping, editor UI, persistence and review remain required.
- Continue the whole agreed product scope. Broader Lua semantics/debugging, remaining Git/Unity workflows,
  editor/navigation parity and the wider PLAN tracks are unfinished. No user answer blocks current work.

## 2026-11-02: Git, Unity and advanced Lua editing in progress

- Last verified commit is `12fb20f`; the approved advanced Lua delta is now staged on main for combined gates.
  The user reiterated that work continues until the whole agreed project is complete; checkpoints do not replace
  the full scope or completion audit.
  Three Terra agents implement isolated slices, followed by Astra review and combined Windows/Linux gates.
- Git (`codex-git-workbench`, baseline `6e48fa0ea4f1cc18c75586327c654d87b2dd7af9`): initial real application
  checks cover dirty-buffer/HEAD/index diff, selected commit, hook failure, project switching, explicit trust,
  branches and local bare-remote push. Further cancellation/concurrent-edit cases and native verification are
  passed on both platforms. Astra exposed clean-filter execution before trust, stale queued preflight, cancellation
  cleanup and request-metadata defects. Corrections use restricted no-filter plumbing and a private commit index;
  re-review found post-commit cancellation/publication recovery and displayed-hunk identity defects still requiring
  correction. No Git delta is accepted for integration yet.
- Unity (`codex-unity-bridge`, baseline `a54162283eab2111c4d94a46fba00f45b1b7e2a3`): the original editor package
  compiles in installed Unity 6000.6.4f1. Real scratch probes check asmdef/source/Unity reference generation,
  explicit resync after source/assembly additions, unchanged source metadata, exact Unicode/spaces file and
  caret arguments, and failed-publication preservation of the prior generated context. A fresh generation
  loads in the reviewed csharp-ls and supplies Unity Vector3 completion without manual restore. This is direct
  component evidence. Windows/Linux synthetic Workbench reload and late-response tests now pass, as does actual
  Windows Unity-to-FrostIDE reuse of a dirty tab with an astral/unsaved prefix. New explicit UTF-16 CLI/IPC locations
  convert against the live buffer and are rejected by legacy owners. Actual compiler comparisons verify full
  non-project reference paths (301 player / 307 editor); real editor-to-player navigation and invalid-API diagnostics
  pass. Generated context uses Unity's own API profiles, root workspace plus explicit solution and versioned
  publication. Astra requires MSBuild literal escaping and safe, trust-gated regular-file metadata reads before
  approval. Scratch runs restore each changed Unity registry preference and compare values.
  Managed debugging, Unity control/test integration and broader Unity semantics remain required later work.
- Lua (`codex-lua-editing`, baseline `6e48fa0ea4f1cc18c75586327c654d87b2dd7af9`): Astra approved corrected tree
  `0cadc6a33cc9d324a3de8437ec6f60fcbd47eac1`. Effective formatting retains independent indentation/tab widths
  and rejects stale responses after either changes. Completion handles only the local parameter-hint command.
  An independently replayed LuaLS 3.19.1 legacy UTF-8 negotiation failure required Lua-specific UTF-16 offers;
  C++/C# offers remain unchanged, conflicting/unoffered selections are rejected. Astra caught a width mismatch
  and accidental ASCII question marks in intended Unicode fixtures; final regressions use explicit non-BMP UTF-8
  before actual edit/signature positions. Windows focused checks plus shutdown and final native 29/29 pass,
  with no skipped native cases. Source applied cleanly to main; full combined verification remains.
- PLAN Appendix B.2 now records a source-grounded editor/navigation acceptance inventory against `12fb20f`,
  using public Rider behavior references. The original generated feature matrix is consistent but has incomplete
  acceptance fields; its green consistency check is not a full-project completion claim. Inventory review remains.
- Next: finish each slice's real application and platform evidence, Astra review/corrections, then integrate
  only baseline-relative deltas and rerun combined gates. Preserve inherited worktree indexes. No user answer
  blocks current work; the broad goal remains active.

## 2026-11-02: Verified debugger, engine controls, managed services and Find checkpoint

- Base: verified checkpoint `281a258`. Debugger, FrostEngine automation, managed-language and Find deltas are
  integrated on main and passed the final full functional gates below. GPT-6.1 Terra implemented the slices;
  GPT-6 Astra approved each correction and the combined lifecycle wiring. Merge conflicts in Workbench teardown
  retained every controller's cleanup. Canonical project/window identity fixes and original worktrees are preserved.
- Debugger: Terra connected DAP, breakpoints, editor markers, Debug UI, MSBuild and CMake build-before-debug,
  stepping, inspection and stopping. Shared JSON/framing now lives in `frost::rpc` with `frost::lang` aliases.
  Astra required fixes for queued launches after Stop, startup callback reentrancy, stale variable/frame replies,
  model reset during a context menu, Run/Debug console ownership, rejected step handling, pending rerun across
  project changes/modal save prompts, and editor teardown. All corrections passed focused platform tests and
  Astra approved the final source. A native backtrace identified the null editor access; no assertion was weakened.
- Actual pinned R2a Notepad++ debugger acceptance passed through the Workbench in private profile
  `E:\FrostBuilds\debugger-r2a-acceptance\run-20261102-210426`: verified `wWinMain` breakpoint, CRT stack,
  arguments in Locals, step into/out/over, watch, Evaluate, visible window, Pause and Stop. Both owned processes
  exited and temporary corpus settings were removed. This is the debugger acceptance step, not all of U1.
  An earlier Globals expansion took over 60 seconds; fast Locals inspection does not establish formatter parity.
- Engine automation: Astra approved the contained helper that performs discovery, authentication, live identity
  checks, commands and physical navigation-path validation. Retained task handles, reactor/pool shutdown order,
  permanent shutdown gating, alias record discovery, result clearing and bounded retention address review findings.
  The 4 MiB budget measures retained UTF-8 display text, not widget/metadata overhead. Cancellation does not undo
  an engine action; the engine's separate identity-check/action requests cannot atomically bind project identity.
- Actual packaged FrostEditor acceptance uses scratch projects/configuration and isolated IDE profiles: engine
  script opening reuses the staged IDE window at line 3/column 5; IDE controls exercise Edit/Play/Edit, validate
  unsaved invalid Lua without writing it, refuse mismatched projects, run a real failing Lua test and navigate
  real failure/log locations. Stalled-helper/socket shutdown and in-flight trust revocation also passed. Native
  focused tests include the two-record symlink alias case. No target engine checkout or normal preferences changed.
- Managed services passed Astra's final review and are integrated from `codex-managed-language`. Real csharp-ls/.NET service
  and editor tests pass on Windows/Linux, including two-project unsaved UTF-16 navigation/rename, diagnostics,
  completion, restart, trust and shutdown. Astra caught an installer path escape, omitted build-host dependencies,
  late startup after shutdown and environment-isolation assumptions. Archive/host provenance corrections were
  independently verified; preserving Unix NuGet configuration and guarding Windows test migration are the latest
  corrections. The development stage does not bundle the SDK/server. No Unity semantic/build/debug claim is made.
- Git components remain separate from the current Workbench. Its next integration must handle live trust,
  cancellation of reads, enclosing/linked worktrees and dirty-document safety across direct widget actions.
  Component test counts are not application acceptance.
- First combined gates: Windows **2604/2625 (18 skipped, one disabled)**; native WSL **2476/2501 (22 skipped)**.
  Each reported two engine application test failures and a managed application teardown assertion. The engine
  tests counted unrelated language-server process launches; the teardown failure was diagnosed as described below.
  Windows format, licence checks (103 packages) and featurecheck passed; frost-lint found ten engine-file
  purpose-header violations. Native licence checks passed (99 packages). These are failed gates, not acceptance.
  Terra corrected engine assertions to select helper requests by JSON method/path and added the missing purpose
  comments: formerly failing Windows tests pass 2/2; native engine suite passes six with five external-fixture
  skips; frost-lint reports zero violations across 2341 files. Astra approved those corrections and an additional
  trust-switch assertion fix that filters engine requests after trust while retaining the no-child-before-trust check.
  The teardown assertion reproduced when LuaLS was on PATH, as in the full gates: the trust timer restarted Lua
  after shutdown while C# already guarded against it. Terra stopped/gated the timer and guarded startLua, preserving
  the reactor assertion and removing temporary ownership probes. Windows focused checks pass for both real
  services, a deterministic queued-shutdown regression and the registered managed installer suite. Native checks
  also pass the same four tests, and Astra approved the correction. Earlier retries without LuaLS had not
  reproduced the actual environment. The reactor assertion and I/O/LSP implementation are unchanged.
- Combined main also passed the opt-in real Notepad++ R2a debugger acceptance, independently of the above
  suites, in `E:\FrostBuilds\debugger-r2a-acceptance\main-20261102-reviewed` (one test, 7.3 seconds).
  The test verified the actual debuggee and adapter exited. The earlier feature-worktree evidence remains above.
  The combined main application's actual FrostEditor acceptance also passes 3/3 using scratch configuration,
  profiles and projects: unsaved Lua validation/live state, mismatched-project refusal, and real failing test/log
  navigation. The harness checks the saved script remains unchanged and terminates its engine process.
- Find/Replace is integrated; its merge conflict was shutdown, resolved by retaining both the Lua timer stop and
  Find cleanup. Astra approved the mechanical join at source tree `58385999e6c3004b0a330674771177e239877de6`.
  Find focused checks pass on both Windows/native Linux: 11 workbench cases, 26 search cases, six Find UI cases
  and one real clangd diagnostic-clearance case. Astra approved staged tree
  `c585a574ab7c1606f9f0f450b36aa862ca66d38d` against baseline `6da69bb4bfb5b92a44d2b300c1b3a7c146bd03b5`.
  Review corrections destroy the Find feature on shutdown, use replacement text entered after results arrive,
  and immediately reject stale-result replacement during query/scope debounce.
- Final full gates on frozen tree `6e48fa0ea4f1cc18c75586327c654d87b2dd7af9`: Windows **2625/2643
  (18 skipped, one disabled)**; native WSL **2497/2519 (22 skipped)**. Windows format, frost-lint (2344 files),
  licence checks (103 packages) and featurecheck pass; native licence checks pass (99 packages). Both legs used
  actual LuaLS 3.19.1 with the target engine API and the reviewed csharp-ls/.NET runtime. Skips are not passes.
  Tidy, sanitizers and stress remain deferred; full U1 and complete product parity are not established.
- Debug preview `E:\FrostBuilds\preview\codex-20261102-debug-engine-managed-find` contains 62 files (258.9 MB).
  Its app DLL matches the tested build. Explicitly waited startup and actual Direct3D11 RTX 4070 SUPER render
  checks pass; the staged ConPTY DLL/host and Shift+Enter/surrogate input check passes. Initial PowerShell GUI
  invocation produced empty reports, so the recorded evidence comes from the subsequent waited Python subprocess
  checks (`startup-waited.log` and `render-waited.log` in the adjacent `-smoke` directory). LuaLS and the managed
  SDK/server are external tools in this development stage, not bundled delivery acceptance.
  With Find included, actual R2a debugger acceptance passes again (9.0 seconds) in
  `E:\FrostBuilds\debugger-r2a-acceptance\main-20261102-find-reviewed`; corpus settings are cleaned and both
  owned processes exit. Actual FrostEditor opens/reuses this new staged IDE at line 3/column 5, and all three
  engine-control/navigation tests pass again against the final main build with scratch projects/configuration.
- Next: Git, the original Unity bridge and advanced Lua editing are active in separate Terra worktrees.
  Git (`codex-git-workbench`) and Lua (`codex-lua-editing`) use staged baseline
  `6e48fa0ea4f1cc18c75586327c654d87b2dd7af9`. Unity (`codex-unity-bridge`) uses staged source
  baseline `a54162283eab2111c4d94a46fba00f45b1b7e2a3` (transfer only its later delta). Installed editor
  `C:\Program Files\Unity\Hub\Editor\6000.6.4f1` is available for scratch-project acceptance.
  The original editor package compiles and a real scratch-editor probe verifies generated asmdef/source/Unity
  reference context. Actual C# semantics and open-window reuse are not yet established; Unity preferences changed
  during scratch launches were individually restored from prelaunch values and compared. Public API references are Unity's
  [IExternalCodeEditor](https://docs.unity.com/en-us/engine/6000.6/script-reference/unity/codeeditor/iexternalcodeeditor)
  and [CompilationPipeline.GetAssemblies](https://docs.unity.com/en-us/engine/6000.6/script-reference/unityeditor/compilation/compilationpipeline/getassemblies).
  No Unity integration from that worktree is accepted or integrated yet.
  Debugger/automation worktree baseline is `c99d689f4413d29934f465bcf2bce1689dfc075b`; managed baseline is
  `59548a6120f8a0bf9663b40b05a4686f012233da`. Transfer only baseline-relative feature deltas. No user answer blocks work.

## 2026-11-02: Verified terminal, CMake, Lua syntax and engine-opening checkpoint

- Base: verified checkpoint `84ae6ba` below. Four individually Astra-reviewed slices are integrated on main.
  Astra also approved the final combined tree. Mechanical unions retain Lua project/session behavior, terminal and
  CMake lifecycle ownership, both native IPC and CMake application sources, and all dependency notices.
- Terminal (ADR 0051): current project/trust context, bounded output retention, complete UTF-16 input,
  queued-launch shutdown guards and pinned bundled ConPTY. Actual Windows console records verify
  Shift+Enter and surrogate input; native Linux verifies kitty Shift+Enter. Claude prompt compatibility,
  real IME input and the complete keyboard-layout matrix remain unverified.
- CMake (ADR 0057): configure/profile/target UI, build diagnostics, compilation database and Run in the
  current Workbench. Astra approved per-request completion callbacks, completion-time artifact/model
  snapshots, profile generations and shutdown gating. Focused Windows tests passed 13/13; combined native
  application tests also pass. One earlier interrupted wait remains unexplained; later passes are not a
  diagnosis. Separate deterministic coverage for every shutdown phase remains outstanding.
- Shared trust dialog: cancellation now respects its purpose, so Lua Cancel/close/Escape cannot cancel a
  pending Build trust decision. Six focused tests passed and Astra approved. The staged ConPTY DLL also
  required updating old loader-report expectations: both self-tests already passed, but lazy loading now
  reports ConPTY before QtNetwork. Corrected tests retain extended-path and successful-self-test checks.
- Lua syntax (ADR 0061): pinned MIT Lua grammar with original highlight/outline/fold queries and bounded
  indentation. Astra required fixes for nested closing blocks, inline closed blocks, string continuation
  and quadratic retained indentation storage. Corrected model/UI tests pass, including a 63 KiB adversarial
  prefix. These are fold ranges; an interactive folding UI is still absent.
- Engine opening (ADR 0060): project/location CLI and native per-user, per-project IPC with bounded frames,
  peer identity checks, reservation before the first frame and listening afterward. Existing real-process
  tests cover Unicode/spaces, dirty-tab reuse, wrong projects, owner death and symlink targets. Astra's
  final combined review found an additional ordinary-open symlink identity case; Terra corrected root
  ownership and existing dirty-editor lookup by physical identity. New Windows symlink regressions skip
  without privilege; all six native Linux process tests pass, including both new ordinary-open regressions.
  Astra approved the correction and the final integration.
- Combined gates before that correction: Windows **2517/2527 (nine skipped, one disabled)** and native WSL
  **2389/2407 (17 skipped)**, each with one failure: the vendor test expected nine packages after two separate
  additions produced ten. Actual licence gates passed (Windows 42 / Linux 38 packages, zero violations),
  as did Windows format, frost-lint (2257 files) and featurecheck. The merged expectation is now ten with
  explicit Lua/libvterm presence checks; licence unit tests pass 36/36 on both platforms and Astra approved.
- Final complete gates passed: Windows `verify.ps1 -Quick -WindowsOnly -Jobs 2 -TestJobs 4`, **2518/2529
  (11 skipped, one disabled probe)**; native WSL `verify.sh --quick --no-checks` with two jobs, **2392/2409
  (17 skipped)**. Windows format, frost-lint (2257 files), featurecheck and licence gates passed; Linux's
  licence gate passed too. Both environments used real LuaLS 3.19.1 and the target engine's generated API.
  Skips are reported, not counted as passed. Tidy, sanitizers and stress remain deferred.
- Debug preview `E:\FrostBuilds\preview\codex-20261102-workbench-debug` passed startup and actual Direct3D11
  rendering on RTX 4070 SUPER. A temporary probe verified that ConPTY DLL and OpenConsole loaded from this
  stage and carried Shift+Enter/surrogates; the probe was removed afterward. This preview includes the final
  symlink correction. LuaLS is not bundled; it remains a development preview, not a complete release.
- Next work is isolated: `codex-debugger-workbench` ports the inherited debugger into the current app and
  CMake lifecycle; `codex-engine-automation` is prepared for authenticated engine controls/logs/validation/tests
  after the opening fix. Both inherit staged baseline tree `c99d689f4413d29934f465bcf2bce1689dfc075b`; transfer
  only baseline-relative deltas. The original `m4-debugger` and other worktrees remain preserved.
- PLAN B.1 now records public-reference coverage families and visible gaps. `codex-managed-language` inherits
  staged baseline `59548a6120f8a0bf9663b40b05a4686f012233da`. The official Roslyn server's root MIT licence did
  not establish permission for all bundled components; its downloaded packages remain inspection-only.
  Terra is auditing an alternative open-source service before installation/integration. No C#, Unity,
  remote, web/database or complete Rider-parity claim is made. Next: implement, review and verify the
  debugger, authenticated FrostEngine automation and managed semantics. No user answer is blocking progress.

## 2026-11-02: Codex continuation, verified workbench/Lua checkpoint

### Scope and ownership
- The user requested continuation toward independently implemented Rider feature/workflow parity with original
  assets, plus CMake, first-class Lua, Unity and FrostEngine; GPT-6.1 Terra implements and GPT-6 Astra reviews.
  ADR 0054, PLAN.md's scope update and Appendix B supersede the old Unity exclusion and C# scope ceiling.
  The original milestone estimates and 191-row tracked matrix do not cover the expanded scope.
- The user selected `D:\Dev\FrostEngine-AI-Claude` (actual directory spelling) as the engine. Its
  `Docs/ScriptEditor.md` v1/v1.1 contract already provides `.frostproj`, `.luarc.json`, generated
  `.frost/lua-api/frost.lua`, custom-editor arguments and authenticated per-project loopback automation.
  The other local engine repositories are not integration targets. Unity 6000.6.4f1 is installed locally.
- This checkpoint completes the inherited merge of `w1/unify` into `main` from 9e6b86b, with reviewed
  renderer and Lua integration plus verification fixes. Existing worktrees are preserved. It is a development
  checkpoint, not a completed Rider-equivalent product or a new product release.

### Implemented and reviewed in this batch
- W1: resolved all nine unmerged index paths; fixed the conflicting editor/build `DiagnosticSource` types;
  attached editor insight and maintained semantic tokens/inactive regions through configuration restart;
  reject project switching while a build/program is active. Astra caught a worker/request lifetime race:
  the corrected StableLspRequester captures synchronized shared server ownership before lazy execution,
  detached bindings cancel their work, and workspace-edit encoding changes occur on the GUI thread.
  Astra approved the reviewed paths after deterministic delayed replacement/close/cancellation tests.
- QRhi parity: preserved Git gutter stripes; implemented diagnostic decorations, error stripe and chrome;
  bounded large shapes to viewport-clipped tiles; skip distant invisible stroke chunks without losing phase;
  verify translucent tile seams at fractional DPR. Qt's opaque raster glyph-run path retained ClearType
  despite the font flag, so raster text now uses bounded transparent scratch before composition. Astra's
  independent probe reproduced the issue and verified the correction. Actual unchanged GPU comparison
  passes on RTX 4070 SUPER with zero fallback; allocation churn remains a performance follow-up.
- Lua backend: trusted absolute-path LuaLS discovery and supervision, document sync, diagnostics and shared
  LSP requests; restart/replay and safe delayed-request ownership. Preserve the engine-owned configuration
  and definitions. Astra approved after adding bounded completion-test requests and a silent-server test.
  The application now routes Lua and C++ documents to their respective retained servers, cancels stale
  editor requests, presents Lua diagnostics, and exposes executable/runtime settings. Real API completion,
  hover, definition navigation and rename work through the editor. Astra caught lost `.frostproj` intent
  in session/recents: exact project identity now survives reconstruction and reordered recents despite a
  sibling solution, and the trust test operates the actual Lua-specific dialog. Astra approved the correction.
  Lua syntax, deployment and debugging remain separate unfinished features.
- SDK debugger tests: the first full Windows run exposed cached debuggee source paths from Claude's old
  worktree, so breakpoints in this checkout never bound. Direct PDB/LLDB inspection confirmed the cause.
  The tiny debuggee oracle now bypasses the compiler launcher and tests require `verified: true`.
  Both real LLDB tests pass after rebuild; Astra approved. Application objects showed the same cache
  source-identity problem. ADR 0056's approved launcher now separates canonical source/build roots while
  preserving runtime cache busters, argument boundaries, explicit launchers and same-tree hits.
- WSL verification: an older source timestamp could leave callers compiled against a prior class layout.
  A debugger watchpoint proved the resulting stack overwrite. ADR 0059 changes mirroring to content
  checksums and fresh timestamps for changed files, with an actual sync regression. Astra approved it;
  a one-time clean rebuilt all native targets. No renderer assertions or skip rules were weakened.

### Verification
- Final integrated tree: Windows `verify.ps1 -Quick -WindowsOnly -Jobs 2 -TestJobs 4` passed,
  **2428/2435 (seven skipped)**. WSL `verify.sh --quick --no-checks`, after the native clean, passed,
  **2304/2321 (17 skipped)**. Windows ran the shared format, frost-lint (2180 files), featurecheck and
  licence gates; Linux ran its licence gate too. All passed. Tidy, sanitizers and stress remain deferred.
- Both native platforms ran the real LuaLS backend tests (3/3) and Lua workbench tests (2/2), including
  FrostEngine-generated definitions, syntax diagnostics, editor completion/hover/navigation/rename, trust
  and project identity. LuaLS 3.19.1 matches the target engine's Windows bundle. The native Linux official
  release was hash-verified and isolated at `~/sdk/frost-luals-test-3.19.1`; its URL/hash are in `TEST-PIN.txt`.
  PATH/API fixture changes were process-local; engine sources and user projects were not modified.
- W1 Windows Debug build; initial focused 46/46, then final lifetime/binding/real-clangd/MSBuild cases 9/9.
- Renderer worktree: full offscreen editor suite 55 passed, one manual hardware skip; hardware case separately
  passed on the private desktop; WARP focused comparison 14 passed, one manual skip. No tolerances relaxed.
- Lua worktree: language units 103/103; Lua integration 3/3 with the engine-packaged Windows LuaLS, including
  real generated `AI.Wake` completion, invalid-member diagnostics, no false undefined `AI`, and a simulated
  unanswered-request deadline. Test projects are scratch copies; engine/project sources were not modified.
- SDK targeted hidden-desktop LLDB tests 2/2 after the cache bypass; source path confirmed in rebuilt object.
- First whole-tree gate was interrupted to fix Astra's lifetime finding. The restarted baseline ended with
  Windows 2405/2413 (six skipped, the two LLDB failures above) and one formatting failure;
  WSL 2291/2300 (nine skipped), all executed Linux tests passed. Both licence checks, frost-lint and
  featurecheck passed. The formatter and SDK fixes are applied. Renderer/Lua integration and the SDK fix
  occurred after that WSL snapshot; the final verification above supersedes it.
- The combined gate completed with Windows **2425/2432 (seven skipped, no failures)** and WSL
  **2295/2317 (19 skipped, three failures)**. The Linux failures are SIGSEGVs in
  `RhiGlyphPainter.FontSizeAndPixelRatioChangesRebuildTheAtlas`, `DrawsTheChangeStripesAsSolidQuads`
  and `TheRendererForwardsFontChangesToTheViewport`. These were the stale caller-layout failures
  explained and corrected by ADR 0059, not product renderer failures. The final clean verification passed.
- The latest staged Debug preview at `E:\FrostBuilds\preview\codex-20261102-lua-workbench-debug`
  passes startup and render self-tests. The integrated renderer's unchanged manual hardware parity test
  separately passes on the RTX 4070 SUPER with zero fallbacks. LuaLS is not bundled with this preview.
- `featurecheck` passes after the expanded-scope documentation; the old matrix is explicitly the original
  C/C++ baseline. All imported patches pass the staged whitespace check; three parity-test enum references
  were mechanically adapted to W1's `EditorDiagnosticSource` rename without changing assertions.

### Next, blockers and deferred work
- The general compiler-cache correction (ADR 0056) is implemented and Astra-approved: canonical source/build
  identity plus the runtime user cache buster, argument boundaries preserved by numeric CMAKE_ARGV references.
  Real two-tree `/Z7` paths, same-tree hits, changing user busters, explicit launchers and unusual argv are
  tested. The initial list-based wrapper corrupted arguments; review caught it and the replacement passes the
  unchanged probe and the final gates above. One CMake process per compile remains a B28 measurement item.
- Connect CMake's existing service/tree/tool window, compilation database and build/run behavior to the app.
  The existing BuildController and RunService are MSBuild-specific; do not fake CMake as a SolutionModel.
  Terra implemented the initial integration in `codex/cmake-integration`, based at main
  9e6b86b plus a staged snapshot of this batch. Its baseline index tree is
  `10fe563b397a2fcf01d6e0de39550c0ed1333595`; transfer only its delta against that tree, not its inherited
  staged work. That snapshot excludes ADR 0056 and its cache changes. Focused Windows tests pass, but
  Astra found stale build completion, profile/artifact identity and shutdown-launch races. Terra is fixing
  them with deterministic regressions. One earlier interrupted build-outcome wait remains unexplained.
- Implement Lua syntax in `codex/lua-syntax` and FrostEngine command-line opening/current-window reuse
  in `codex/engine-open`, both baseline tree `088c0b03a2cf4dfcda92475e3a8cfdd100cd91ed`; transfer only
  their deltas. Native pipe/AF_UNIX transport follows the existing IPC plan, without Qt Network. These
  source slices are unverified. Engine automation controls/logs/tests and managed/Unity work still follow.
- Astra found unbounded retained output and dropped UTF-16 units in the terminal; targeted fixes now pass.
  Its whole pending slice has been imported into separate `codex/terminal-workbench` on baseline tree
  `938b5b18a828aa7689d94c838a6c9a4945fc8660`, preserving the original worktree. Astra approved the
  final Workbench lifecycle/trust/actions and staged ConPTY deployment after Windows app, PTY and
  package tests, including actual loaded DLL and host paths. The latest app slice still needs integration
  and Linux verification. Patch: `E:\FrostBuilds\terminal-spike\terminal-workbench-final.patch`.
  The real Claude startup probe reached only its workspace trust screen; prompt compatibility is unproven.
- Debugger UI remains uncommitted in its inherited worktree; CMake/search/Git integration, W1/U1 end-to-end
  scenarios and packaging remain unfinished. Windows abort-stop behavior and Notepad++ acceptance remain gaps.
- No blocking question for the user. Extensive hardening remains deferred as before; missing product behavior
  and requested Astra reviews are not deferred. The goal is active well beyond this batch.

## 2026-11-02: Lua service backend (unmerged worktree)

- Done: LuaLS discovery and trust-gated supervised lifecycle, Lua document synchronization and
  diagnostics, `ILspRequester` adapter, configurable client defaults and FrostEngine API directory.
  Engine-owned `.luarc.json` and generated definitions are not modified. ADR 0055 records the boundary.
- Verification: targeted Windows `lang_unit_tests` 103/103 and LuaLS integration 3/3 with the
  FrostEngine packaged server, including completion from generated API definitions, an invalid field
  and no false undefined global, plus a simulated unanswered-request deadline; no WSL or full verification yet.
- Next: application routing and settings, navigation integration, independent review and full
  verification before merge.
- Blockers/questions: no LuaLS bundled with FrostIDE; installation and distribution policy remains open.

## 2026-11-02: M1 in progress

`main` has the thirteenth, the twelfth, the eleventh, the tenth, the ninth, the eighth, the seventh and the sixth
feature-first batches (ADR 0031), merged with `git merge --no-ff` in the main worktree under D23. The thirteenth:
`m5/git-core` at f98193c (merge d67f420), then one follow-up of the merged tree (25d83a8). The twelfth, in this order:
`m3/editor-insight` at eb033ab (merge a2626b4), one fix of the merged tree (63aefbc), `m2/cmake` at ce467e4 (merge
bcc3f32) and one fix of the merged tree (96adc58). The eleventh: `m2/find-in-files` at 2ce9819 (merge aca0ea8), then
two follow-ups of the merged tree (3b0025f, 4ecb9ab). The tenth: `m1/shell-nav` at 588ddfe (merge
9d00def), then one fix of the merged tree (cfbd46e). The ninth, in this order: `w1/run-service` at 82c6c56 (merge
fcc0a46), `m1/editor-rhi` at 9438b85 (merge 97e490e) and `w2/clangd-nav` at 660a1e9 (merge 29869f9, with the
regenerated keymap golden). The eighth, in this order: `m1/editor-view` at 3acd71c (merge bde77a5), the long-line
follow-up (4a9954b), `w1/tool-windows` at c81008c (merge e574965) and an ADR-reference fix (791fa63). The seventh, in
this order: `w1/build-service` at 8d77400 (merge eb82b95), `m1/shell-frame` at 9576c24 (merge b1d05bc),
`w2/clangd-diagnostics` at e7d9ccc (merge db9d24e) and `m1/save-manager` at e2b2362 (merge 5fbd262), then the label
follow-up (8ee7a1d). The sixth, in this order: `m1/verify-tooling` at 2e286e0 (merge 08b92fd), `m1/syntax` at 681c749
(merge b706290), `m1/editor-model` at 0b4aac1 (merge b2a6b49), `m1/diff-merge` at 7851f95 (merge 88d75ac), `m1/settings`
at 481fc26 (merge 8a5768e) and `plan/thin-path` at 6315d86 (merge 414155a), then one fix of the merged tree (358ffd3).
Each slice passed its own `-Quick`, and each batch's merged tree was verified once (the Verification sections below).
The earlier batches, their slice records and the open questions are in the entry "2026-11-01: M1 in progress". Its
"Deferred to the hardening phase (ADR 0031)" list is carried forward into this entry's, which is now the running one.
This entry's slice records follow its sections, newest first, written from the hand-off notes (none of the twenty
branches kept a record in this log).

### Done

#### Merge of `m5/git-core` (d67f420, thirteenth batch)
- **The merge** (d67f420) of `m5/git-core` (f98193c, on d34334c) into `main` at dc76d7e: the Qt-free frost::vcs
  (layer vcs: git found from the setting, Git for Windows' install paths or PATH; GitRunner with an English,
  prompt-free environment, time limits and cancellation of the process tree; repository discovery; the porcelain v2
  status parser and the VcsStatusMap snapshot behind IVcsStatusProvider; file versions from HEAD and the index;
  commit of selected files, rollback, branches, fetch, pull and push; restricted mode in untrusted folders; the
  line-change markers and the side-by-side diff model on frost::diff's histogram diff; GitService on two serial
  queues with the debounced refresh) and frost::ui_vcs (GitController, the VCS file colours, the Commit window, the
  side-by-side DiffViewer with F7/Shift+F7, EditorChangeMarkers with their popup and Rollback Lines, the branch
  widget and the Branches popup, the git console, and `registerGitActions` for the `vcs.*` actions with Show Diff's
  Ctrl+D). In the editor, DisplayChangeStripe in the display list and `EditorView::setLineChanges`; the colour seams
  `SolutionTreeModel::setFileColorProvider` and `EditorTabs::setTitleColorProvider`; ContextKeys `CommitViewFocus`
  and `DiffViewFocus` (appended); 14 `Vcs.*`, change-marker and `Diff.*` colour keys in the four Glacier themes.
  Nothing is wired into the workbench yet (Next). The slice record below says more.
- **ADR 0048** (`docs/adr/0048-git-core.md`): the number is free on `main` (0047 is `m3/editor-insight`'s). Its
  references are right: 0016 (input), 0019 (frost::diff, D6 and Q3), 0031 (feature-first), 0037 (editor view) and
  0038 (shell). Its Deferred item on QRhi stripes now records that they were done at the merge (the follow-up below).
- **The base** (the pre-state): d34334c, older than `main`, before the tenth to twelfth batches (`m1/shell-nav`,
  `m2/find-in-files`, `m3/editor-insight`, `m2/cmake`), so fourteen files conflicted, each resolved so that both
  sides' intent survives:
  - The four Glacier theme files: `main`'s `Semantic` group, then the slice's `Vcs` and `Diff` groups (each file
    still parses as JSON).
  - `theme_registry.hpp`: `main`'s 28 insight and `Semantic.*` keys, then the slice's 14 `Vcs.*`,
    `Editor.change*Color` and `Diff.*` keys, in the enum and in the table; both appended, so `main`'s order stands.
  - `tests/ui/model/registry_test.cpp` and `theme_blob_test.cpp` (the pre-state): both pins recomputed from the
    merged tree for the union of keys, as the tests' comments say. `kExpectedRegistryHash` is 0xe49cf7c3154b6a1e, the
    value `Registry.TablesConsistent` printed on the merged tree (`main` had 0x31cfb245a8dcffe0, the slice
    0x01f21b52f86152e7). The blob's body arrays are 772 bytes and the blob 844 (604 at the common base, plus 4 x 28
    and 4 x 14). The checks are unchanged, only their values; `ui_model_tests` 46/46 after the update.
  - `display_list.hpp`: `main`'s DisplayDecoration, DisplayStripeMark, DisplayShape, DisplayInspection and
    DisplayBalloon beside the slice's ChangeStripeKind and DisplayChangeStripe; `changeStripes` after `markers`. The
    paint-order note keeps `main`'s order and adds `changeStripes` to the gutter; the slice's "a future QRhi backend"
    sentence became one that says what the QRhi backend draws (updated by the follow-up below).
  - `editor_view.hpp`: both includes (`QPointer`; `QPoint`, `QRectF`), `main`'s insight API and the slice's
    `setLineChanges`, `lineChanges`, `lineChangeAt` and `changeStripeColumn`; the signals keep `main`'s
    `rendererChanged`, `insightChanged`, `documentEdited` and `problemsViewRequested` and add the slice's
    `textChanged` and `lineChangeClicked`.
  - `editor_view_input.cpp`: a press goes to `clickInsight` (the error stripe, the inspection widget) first, then to
    a change stripe (`lineChangeClicked`), then to the text; the areas do not overlap.
  - `src/CMakeLists.txt` and `src/ui/CMakeLists.txt`: `add_subdirectory(vcs)` after `main`'s `search` inside the
    fuzz guard, and `ui/vcs` after `main`'s nav, workbench, find and cmake (fuzz trees build no UI); the ui_vcs
    sentence joins `main`'s header note.
  - `tests/ui/CMakeLists.txt`: `main`'s `ui_run_tests` and `ui_lang_tests`, then the slice's `ui_vcs_tests` and
    `ui_vcs_git_tests`, with every header line (the slice's include one for `ui_toolwindows_tests`).
  - `tests/tools/test_verify_support.py` (the slice's git tag rules): `main`'s msbuild, clangd, cmake and msvc
    rules plus the slice's "git" rule (`GitE2E.`, `GitUiE2E.`, kind "integration" with the `frost_desktop` lock)
    and its `seen["git"]` check; the note names all of them. Only the list grows.
- **Auto-merged:** `action.hpp` (the two ContextKeys after `main`'s), `editor_colors`, `editor_view.cpp`,
  `editor_view_paint.cpp` (the stripe rows beside the insight's decorations), `raster_renderer.cpp`,
  `shell_window.cpp` (`CommitViewFocus` from the active tool window), `editor_tabs`, `solution_tree_model`,
  `tests/CMakeLists.txt` and the editor, tab and Solution Explorer tests.
- **The keymap goldens** (the pre-state): `input_tests` with `FROST_UPDATE_GOLDENS=1` on the hidden desktop rewrote
  its six goldens byte for byte as committed (`git status` clean afterwards), so there was nothing to add. The
  slice's Ctrl+D, F7 and Shift+F7 are ui_vcs module defaults, which `ui_vcs_tests` checks, and the IntelliJ keymap's
  `vcs.*` bindings (`vcs.commit = Ctrl+K`, ...) were in the goldens already.
- **The format check** (the pre-state): `clang-format --dry-run --Werror` (23.1.4) over the 64 C/C++ files the merge
  adds or changes, right after the merge: clean.
- **The fixture check** (the pre-state, after the twelfth batch lost an ignored fixture): `git status --ignored
  --short` in the slice's worktree (read only) lists only `build/` and `tools/__pycache__/`, so every fixture its
  tests read is committed (the six `tests/vcs/fixtures/diff` pairs; the git tests build their repositories in
  temporary folders through `tests/vcs/git_fixture.hpp`). REUSE.toml's `tests/**/fixtures/**` covers them.
- **The build of the merged tree:** `night.py build-gate` (33.9 GB commit free), `cmake --preset win-clangcl` and
  `cmake --build --preset win-clangcl-debug -j 8`: exit 0, 272 steps (29 after the pin update). Then ctest
  `-L "mod.(ui|vcs|input|tools|app|diff)"` on the hidden desktop: 837/837, with the slice's `GitE2E` and `GitUiE2E`
  cases (tag "git", 20 tests) and `tools.verify_support` with the git rule.

#### QRhi stripe follow-up (25d83a8, thirteenth batch)
- **Why** (the pre-state): the slice drew `changeStripes` in the raster backend only, because its tree had no QRhi
  backend (ADR 0048, Deferred); `main` has ADR 0043's, and the addition is small.
- **The change** (25d83a8): RhiGlyphPainter adds each stripe as a solid quad in the gutter range, after the gutter
  text and before the markers, where the raster backend fills it. The new
  `RhiGlyphPainter.DrawsTheChangeStripesAsSolidQuads` checks one solid quad per stripe at its device pixels and in
  its colour, at 100 % and 200 %. `display_list.hpp`'s note says what the QRhi backend draws (not yet the
  decorations, the error stripe or the chrome layer), and ADR 0048's Deferred item records the change. No assertion
  changes.
- **Checked:** the Debug build (exit 0, 59 steps), ctest `-L "mod.(ui|app|vcs)"` on the hidden desktop (478/478) and
  `RhiGlyphPainter.*` (4/4).

#### Verification (thirteenth batch, merged tree 25d83a8)
- Before the batch run: the format check right after the merge (clean), the Windows Debug build after the merge, the
  pin update and the follow-up, and the touched suites through ctest or the test executables on the hidden desktop
  (above).
- **The run that counts**, and the only one: `tools\verify.ps1 -Quick -Jobs 8` on 25d83a8 (clean tree; this record
  not yet written) through `run_hidden_nobox.py` (a hidden desktop; no window opened on it), after `night.py
  build-gate` (37.0 GB commit free): 668.3 s, exit code 0. Windows ran its Debug leg (ctest `-j 8`) and the checks;
  WSL ran `tools/verify.sh` in the ext4 mirror (`~/frost-src-e235f3842261`): `Verified: win debug 2376/2382 (6
  skipped), wsl debug 2261/2270 (9 skipped), wsl tsan-quick not-run (off by default), wsl tidy not-run (off by
  default), wsl licensecheck ok, format ok, frost_lint ok, licensecheck ok, featurecheck ok, tidy not-run (off by
  default)` (frost-lint 2130 files; licensecheck 39 packages on Windows, 35 on WSL; featurecheck 0 problems). The test
  steps took 277.9 s (Windows, parallel at `-j 8`) and 266.8 s (WSL). The `git` suites (`GitE2E`, `GitUiE2E`), which
  fail rather than skip without git, ran and passed on both OSes.
- **The skips:** the twelfth batch's, unchanged. Windows: the four `WatcherPerf` tests,
  `PollingWatcher.DirectorySymlinksAreNotFollowed` and `SafeWrite.SymlinksStayLinks`. WSL: the four `WatcherPerf`
  tests, `OsError.ErrnoTextStaysEnglishUnderATranslatedLocale`,
  `CrashpadReporter.PipeThatNeverAppearsTimesOutAndStopsTheHandler`,
  `MsBuildEvaluation.MapsEvaluatedMetadataToClangClFlags`,
  `MsBuildProvider.FailedEvaluationFallsBackToTheStaticModel` and
  `RhiGlyphPainter.RendersTheDisplayListWhereTheRasterBackendDoes`. The new
  `RhiGlyphPainter.DrawsTheChangeStripesAsSolidQuads` needs no device and ran on both.
- **No test was lost:** against the twelfth batch (win debug 2327, wsl debug 2215) the tree adds 55 tests on both
  OSes, the `TEST` cases of the batch: `m5/git-core` 54 (`tests/vcs` 31: `git_e2e_test.cpp` 14, `status_test.cpp`
  8, `line_changes_test.cpp` 5, `runner_test.cpp` 4; `tests/ui/vcs` 20: `vcs_ui_test.cpp` 9, `vcs_ui_git_test.cpp`
  6, `change_markers_test.cpp` 5; one each in the editor view, editor tabs and Solution Explorer tests) and the
  follow-up's one. No `TEST` line and no assertion line is removed; the two pins change value only, and the label
  check only gains a tag.
- **The pre-state's checks:** `main` was clean at dc76d7e and equal to `origin/main` at the start; no untracked
  `Testing/` folder appeared in the repository root (the integrator's ctest runs used `--test-dir` on the build
  tree), and the golden regeneration left the tree clean.
- **Processes:** the runner ended every process tree it started; no night.py lock was taken (build-gate takes none)
  and no background loop is left.
- `-Quick` builds no ASan, TSan or fuzz tree. The slice's sanitizer, fuzz, stress and `-Full` runs are in "Deferred
  to the hardening phase (ADR 0031)", with `-Full` of `main`.

#### Merge of `m3/editor-insight` (a2626b4, twelfth batch)
- **The merge** (a2626b4) of `m3/editor-insight` (eb033ab) into `main` at ebd4b0d: in frost::lang LSP semantic tokens
  (`semantic_tokens.hpp`: the legend read once at initialize, the relative stream decoded into byte ranges, full and
  delta requests with a full fallback) and clangd's `textDocument/inactiveRegions`, kept per open file by
  ClangdService with listeners; in frost::ui_editor an LSP-free insight vocabulary (`editor_insight.hpp`) and
  EditorView's seams `setDecorations(owner, ...)`, `setSemanticTokens`, `setInactiveRanges`, `setDiagnostics` (build
  and live), `setUsageHighlights` and `setAnalyzing`, with squiggles and tooltips, the error stripe, the inspection
  widget, InsightStatusIndicator for the status bar and F2/Shift+F2 (`navigate.nextError`/`previousError`) with the
  balloon, all in the display list; EditorInsightBinding in frost::ui_lang; and 28 `Semantic.*` and marker colour
  keys in the four Glacier themes. Feature rows 36 (semantic highlighting), 37 (inactive regions) and 58 (error
  stripe, inspection widget) are `in-progress` with acceptance tests, and row 94 adds the F2 test. Nothing is wired
  into `src/app` (the W1 unify slice does that; the pre-state, Next). The slice record below says more.
- **ADR 0047** (`docs/adr/0047-editor-insight.md`): the number is free on `main` (0046 is `m2/cmake`'s, merged after
  it in this batch). Its references are right: 0031 (feature-first), 0036 (ClangdService and the diagnostics store),
  0037 (EditorView and the display list) and 0041 (the language features); the code's 0027 (labels and locks) too.
- **The branch's own merges** (the pre-state): 7d2fab1 of `m1/editor-view` 3acd71c and d969d15 of `w2/clangd-nav`
  660a1e9 are on `main`, and a1fd262 is byte for byte the same diff as `main`'s label-check fix 76d5e7f, so it
  resolves to `main`'s. git found two merge bases (660a1e9 and 3acd71c) and conflicted against its virtual base, so
  the result was built as `main` plus the slice's own commit: the merge changes exactly the 43 files that eb033ab
  changes against a1fd262, and every one of them outside the three hand-resolved files below equals the three-way
  merge of `main`, a1fd262 and eb033ab.
- **The theme pins** (the pre-state): `kExpectedRegistryHash` 0x31cfb245a8dcffe0 and the theme blob's 716/788 stand
  as the slice set them. `main`'s `theme_registry.hpp`, the four theme files and the two `tests/ui/model` tests were
  unchanged from the slice's base (a1fd262), and `m2/cmake` adds no theme key, so nothing had to be recomputed; no
  check is loosened. `ui_model_tests` passed on the merged tree and in the batch run.
- **Seven conflicts**, each resolved so that both sides' intent survives:
  - `src/ui/editor/CMakeLists.txt`: both header notes (the slice's insight sentence, then `main`'s QRhi backend note,
    ADR 0043, and its pinned GuiPrivate package); the slice's `editor_insight.cpp`, `editor_view_insight.cpp` and
    `insight_status.cpp` beside `main`'s `editor_backend.cpp`, `editor_view_renderer.cpp`, `glyph_atlas.cpp` and the
    rhi sources; `insight_status.hpp` beside `main`'s `rhi_renderer.hpp` under AUTOMOC.
  - `src/ui/editor/include/frost/ui/editor/editor_view.hpp`: the class note keeps `main`'s Renderers paragraph
    (ADR 0043) and adds the slice's Insight paragraph (ADR 0047); the signals keep `main`'s `rendererChanged()` and
    add `insightChanged()`, `documentEdited(version)` and `problemsViewRequested()`.
  - `tests/ui/CMakeLists.txt`: `ui_editor_tests` builds `editor/editor_insight_test.cpp` beside `main`'s
    `editor/editor_rhi_test.cpp`; the header list keeps `main`'s QRhi, `ui_nav`, `ui_workbench`, `ui_find` and
    `ui_run` lines and adds the slice's insight and EditorInsightBinding text. `ui_lang_tests` took the slice's
    extra dependencies and `_frost_ui_test_wiring` without a conflict.
  - `src/CMakeLists.txt`, `src/ui/CMakeLists.txt`, `tests/features/matrix.json` and `tests/lang/CMakeLists.txt`
    conflicted only against the virtual base: the first two are `main`'s text (the slice does not change them), the
    other two `main`'s text plus the slice's rows 36, 37, 58 and 94 and its `semantic_tokens_test.cpp` and notes.
- **Auto-merged:** the slice's changes to `editor_view.cpp`, `editor_view_input.cpp` and `editor_view_paint.cpp`
  beside `m1/editor-rhi`'s renderer switch. `m1/editor-rhi`'s QRhi backend does not draw the new display-list parts
  (decorations, the stripe, chrome and chromeText) yet; the raster backend does (the slice's Next).
- **The format check** (the pre-state): `clang-format --dry-run --Werror` (23.1.4) over the 31 C/C++ files the merge
  adds or changes, right after the merge: clean.
- **The label check:** the slice adds no tagged suite (its real-clangd case is
  `ClangdE2E.SemanticTokensAndInactiveRegionsOnAFixture` in `lang_clangd_tests`, which the check already tags
  "clangd" by the `ClangdE2E.` prefix), so `tests/tools/test_verify_support.py` needed no change.
- **The build of the merged tree** (a2626b4): `night.py build-gate` (34.1 GB commit free), `cmake --preset
  win-clangcl` and `cmake --build --preset win-clangcl-debug -j 8`: exit 1, one compile error in
  `tests/ui/editor/editor_rhi_test.cpp` (the follow-up below).

#### QRhi test follow-up (63aefbc, twelfth batch)
- **The failure:** the slice adds two fields to DisplayText, `semantic` and `inactive`, and was based before
  `m1/editor-rhi` (ninth batch), so its own run never compiled `editor_rhi_test.cpp`. On the merged tree that test's
  sample-run lambda brace-initialised DisplayText without them, which `-Wmissing-field-initializers` under `/WX`
  rejects.
- **The fix** (63aefbc): the lambda passes `std::nullopt, false`, the values every DisplayText in the slice's own
  code gets for text without a semantic kind that is not inactive, so the sample display list (and what
  `RhiGlyphPainter.RendersTheDisplayListWhereTheRasterBackendDoes` compares) is unchanged; clang-format laid the
  initializer out over two lines. No assertion moves. A fix forward, not a revert: the cause was clear and the
  change one initializer.
- **Checked:** the Debug build (exit 0, 51 steps) and ctest `-L "mod.(ui|lang)"` on the hidden desktop: 428/428
  (the slice's `EditorInsight`, `EditorInsightBinding`, semantic-token and `ClangdE2E` cases, and `main`'s
  `RhiGlyphPainter` and `ui_model_tests` among them).

#### Merge of `m2/cmake` (bcc3f32, twelfth batch)
- **The merge** (bcc3f32) of `m2/cmake` (ce467e4, on 52eb3d6) into `main` at 63aefbc: Qt-free CMake support in
  frost::project (CMakePresets.json and CMakeUserPresets.json with includes, inherits, conditions and macros;
  profiles from the presets, the `cmake.profiles` setting or one Debug default; the File API reply model and the view
  model) and frost::build (cmake and ninja discovery, the vcvarsall.bat environment capture and its cache,
  CMakeService with the trust gate, background configure, reconfigure on change and `cmake --build`, the GNU/Clang
  and CMake output parsers, and `BuildSessionOptions::parser`, a parser factory that keeps MSBuild's parser as the
  default); the `cmake.profiles` (an `executes` record list) and `tools.ninja.path` settings;
  BuildDirectoryCompileCommandsProvider in frost::lang, which follows the active profile's build directory for
  clangd; and the new frost::ui_cmake (`src/ui/cmake`: CMakeTreeModel, CMakeController behind ICMakeBackend, and
  CMakeToolWindow), which the workbench does not host yet (Next). The slice record below says more.
- **ADR 0046** (`docs/adr/0046-cmake-projects.md`): the number is free on `main` (0047 is `m3/editor-insight`'s).
  Its references are right: 0011 (process launching, E2), 0020 (the watcher), 0021 (settings, yyjson), 0029 (M16),
  0031 (feature-first), 0033 (pugixml), 0035 (build service) and 0036 (compile commands).
- **Five conflicts**, each resolved so that both sides' intent survives:
  - `src/build/CMakeLists.txt`: `main`'s RunService note (ADR 0040) and the slice's CMake note; the TODO(M4) keeps
    `main`'s "full run configurations" and drops "the CMake driver", which this slice adds; `output_parsers.cpp`
    beside `main`'s `run_service.cpp`, `run_session.cpp` and `run_target.cpp`; the slice's DEPS (settings and
    sched added to project and io).
  - `src/lang/src/compile_commands.cpp`: `BuildDirectoryCompileCommandsProvider::locate()` after
    `ExistingCompileCommandsProvider::locate()` and before `w2/clangd-nav`'s `resolveConfigurationIndex`; neither
    side's code changes.
  - `src/ui/CMakeLists.txt`: `main`'s header note plus the ui_cmake sentence; `add_subdirectory(cmake)` after
    `main`'s editor, toolwindows, the guarded lang, nav, workbench and find (fuzz trees build no UI).
  - `tests/build/CMakeLists.txt`: `build_unit_tests` has the slice's `cmake_service_test.cpp`,
    `cmake_toolchain_test.cpp` and `output_parsers_test.cpp` beside `main`'s `run_service_test.cpp` and
    `run_target_test.cpp`; `build_cmake_tests` and the Windows-only `build_msvc_env_tests` merged after `main`'s
    suites.
  - `tests/ui/CMakeLists.txt`: `ui_cmake_tests` after `ui_shell_tests`, where the slice put it, with its header line,
    beside `main`'s suites.
- **Auto-merged:** `src/settings` `keys.hpp` and `builtin_registry.cpp` (the slice's two keys beside `main`'s
  `editor.renderer`), `tests/settings/registry_test.cpp` (both typed-key checks), `build_session.hpp`, `session.cpp`
  and `compile_commands.hpp`. The slice's extension of `StoreTest.ExecutesKeysOfUntrustedProjectsAreIgnored` (a
  planted `cmake.profiles` record with a toolchain file) is a strengthening (the orchestrator's note).
- **The label check** (orchestrator decision; the slice left it out to avoid a conflict with `main`'s 76d5e7f): in
  the merge, `tests/tools/test_verify_support.py`'s tagged-suite list gains "cmake" for `build_cmake_tests`
  (`CMakeRealBuild.`) and "msvc" for `build_msvc_env_tests` (`MsvcEnvironmentCapture.`, Windows only), both of kind
  "integration" with the `frost_desktop` lock, and its note names them. Only the list grows; the prefixes do not catch
  the unit suites `CMakeTools.`, `MsvcEnvironment.` or `CMakeServiceTest.`.
- **The format check** (the pre-state): `clang-format --dry-run --Werror` over the 43 C/C++ files the merge adds or
  changes (the tiny CMake project's three C fixtures excluded, as `verify.ps1` excludes fixtures): clean.
- **The build of the merged tree** (bcc3f32): `night.py build-gate` (34.5 GB commit free) and the Debug build: exit
  0, 214 steps. Then ctest `-L "mod.(build|project|settings|lang|ui|tools)"` on the hidden desktop: 648/650, the two
  failures of the follow-up below (`CMakeRealBuild` and `MsvcEnvironmentCapture` passed, and `tools.verify_support`
  with the new tag rules).

#### Presets fixture follow-up (96adc58, twelfth batch)
- **The failure:** `CMakePresets.ReadsTheFixtureFolder` (2 presets files instead of 3) and
  `CMakeProfiles.FromTheFixturePresets` (no "mine" profile). Both read `tests/project/fixtures/cmake/presets`, whose
  third file, `CMakeUserPresets.json`, the repository's `.gitignore` ignores everywhere; the slice's commit left it
  out, and it existed only untracked in the slice's worktree, where its own `-Quick` passed.
- **The fix** (96adc58): the fixture is added byte for byte as the slice wrote it (a "mine" configure preset that
  inherits "debug", with an environment macro and a cache variable), and `.gitignore` gains one exception for that
  path only; the rule for users' own `CMakeUserPresets.json` stays. No test changes. A fix forward, not a revert.
- **Checked:** `project_unit_tests` 53/53 and `build_unit_tests` 105/105 on the hidden desktop.

#### Verification (twelfth batch, merged tree 96adc58)
- Before the batch run: the format check right after each merge (both clean), the Windows Debug build after each
  merge and follow-up, and the touched suites through ctest or the test executables on the hidden desktop (above).
  The format check is a standing step of the integrator from this batch on (the pre-state, after the eleventh batch's
  slice had committed unformatted files): `clang-format --dry-run --Werror` over each slice's added or changed C/C++
  files right after its merge, fixed forward before the batch run, so the format check does not cost a second run.
- **The run that counts**, and the only one: `tools\verify.ps1 -Quick -Jobs 8` on 96adc58 (clean tree; this record
  not yet written) through `run_hidden_nobox.py` (a hidden desktop; no window opened on it), after `night.py
  build-gate` (38.7 GB commit free): 560.4 s, exit code 0. Windows ran its Debug leg (ctest `-j 8`) and the checks;
  WSL ran `tools/verify.sh` in the ext4 mirror (`~/frost-src-e235f3842261`): `Verified: win debug 2321/2327 (6
  skipped), wsl debug 2206/2215 (9 skipped), wsl tsan-quick not-run (off by default), wsl tidy not-run (off by
  default), wsl licensecheck ok, format ok, frost_lint ok, licensecheck ok, featurecheck ok, tidy not-run (off by
  default)` (frost-lint 2070 files; licensecheck 39 packages on Windows, 35 on WSL; featurecheck 0 problems). The test
  steps took 167.6 s (Windows, parallel at `-j 8`) and 257.8 s (WSL). On Windows the 11 `msbuild`, 17 `screenshot`
  and 1 `msvc` tests (`MsvcEnvironmentCapture.RunsVcvarsallAndCaches`) ran and passed; the `cmake` test
  `CMakeRealBuild.ConfigureBuildCleanReconfigure` ran and passed on both OSes (clang-cl through the captured MSVC
  environment on Windows, clang on WSL). The format check passed at the first attempt, so it cost no second run.
- **The skips:** the eleventh batch's, unchanged. Windows: the four `WatcherPerf` tests,
  `PollingWatcher.DirectorySymlinksAreNotFollowed` and `SafeWrite.SymlinksStayLinks`. WSL: the four `WatcherPerf`
  tests, `OsError.ErrnoTextStaysEnglishUnderATranslatedLocale`,
  `CrashpadReporter.PipeThatNeverAppearsTimesOutAndStopsTheHandler`,
  `MsBuildEvaluation.MapsEvaluatedMetadataToClangClFlags`,
  `MsBuildProvider.FailedEvaluationFallsBackToTheStaticModel` and
  `RhiGlyphPainter.RendersTheDisplayListWhereTheRasterBackendDoes`.
- **No test was lost:** against the eleventh batch (win debug 2275, wsl debug 2164) the tree adds 52 tests on Windows
  and 51 on WSL, the `TEST` cases the slices add: `m3/editor-insight` 16 (`semantic_tokens_test.cpp` 6,
  `editor_insight_test.cpp` 7, `editor_insight_binding_test.cpp` 2 and one `ClangdE2E` case) and `m2/cmake` 36
  (`tests/build` 19, `tests/project` 13, `ui_cmake_tests` 3 and one compile-commands case), of which
  `MsvcEnvironmentCapture.RunsVcvarsallAndCaches` builds only on Windows. The follow-ups add two initializer values
  and one fixture file; no `TEST` line and no assertion line is removed, and the label check only gains two tags.
- **The pre-state's checks:** `main` was clean at ebd4b0d and equal to `origin/main` at the start; no untracked
  `Testing/` folder appeared in the repository root during this batch (the integrator's ctest runs used
  `--test-dir` on the build tree).
- **Processes:** the runner ended every process tree it started; no night.py lock was taken (build-gate takes none)
  and no background loop is left.
- `-Quick` builds no ASan, TSan or fuzz tree. The slices' sanitizer, fuzz, stress and `-Full` runs are in "Deferred
  to the hardening phase (ADR 0031)", with `-Full` of `main`.

#### Merge of `m2/find-in-files` (aca0ea8, eleventh batch)
- **The merge** (aca0ea8) of `m2/find-in-files` (2ce9819, on 52eb3d6) into `main` at b04a621: the Qt-free Find in
  Files engine in frost::search (file masks with `!` excludes; the Solution, Project, Directory and Open files scopes;
  every encoding the editor opens, through the load service and its large-file guard; open documents searched in their
  committed text; cancelling; the 10,000-match limit), Replace in Files with frost::document's new
  `SaveManager::rewriteClosedFile` (`src/document/src/rewrite.cpp`), and the new frost::ui_find (`src/ui/find`:
  FindSession, the Find/Replace popup, the Find tool window and FindFeature's actions), with `search.nextOccurrence`
  (Ctrl+Alt+Down) and `search.previousOccurrence` (Ctrl+Alt+Up) in the IntelliJ keymap and the Edit menu, and
  `window.find` under View > Tool Windows. FindFeature is not installed in MainWindow yet: the W1 unify slice does
  that (the pre-state; Next). The slice record below says more.
- **ADR 0045** (`docs/adr/0045-find-in-files.md`): the number is free on `main` (no 0044 on `main`; 0043 is
  `m1/editor-rhi`'s). Its references are right: 0018 (encodings), 0031 (feature-first) and 0038 (shell); the code's
  0019 (diff, D1), 0025 (the editor model's SearchPattern) and 0028 (save manager) are right too.
- **The module name clash** (the pre-state): `m1/shell-nav` (on `main`) and this slice both created frost::search in
  `src/search`, both in layer "search" at rank 7, which `cmake/FrostLayers.cmake` already had (neither side changed
  it). They are one library now:
  - `src/search/CMakeLists.txt`: one `frost_add_library(search LAYER search)` with both sets of sources
    (`fuzzy_path.cpp` beside `file_mask.cpp`, `find_in_files.cpp`, `replace_in_files.cpp` and `search_scope.cpp`) and
    the union of the dependencies (the slice's document, project, text_editor, text, storage, io and sched, and
    shell-nav's core). Rank 7 satisfies both sides: the slice links document and project (rank 6), shell-nav links
    core (rank 1), and the one consumer on `main`, frost::ui_workbench, is in layer ui (rank 9). The configure's layer
    check passed. Both public APIs (`fuzzy_path.hpp`; `file_mask.hpp`, `find_in_files.hpp`, `replace_in_files.hpp`
    and `search_scope.hpp`) are unchanged and share no name. The header note's TODO(M13) now names only the trigram
    index, since the fuzzy matcher has joined.
  - `tests/search/CMakeLists.txt`: one `search_tests` with `fuzzy_path_test.cpp`, `find_in_files_test.cpp` and
    `replace_in_files_test.cpp`, the slice's include path and `FROST_TINY_SLN_DIR`; label "unit" (`mod.search`). No
    test is dropped: 5 FuzzyPath and 17 Find/Replace in Files cases, 22 in all.
  - `src/CMakeLists.txt`: search is added once, inside the fuzz guard, since it now links document, project and RE2,
    which fuzz trees do not build; `main`'s unguarded `add_subdirectory(search)` (the tenth batch's resolution) is
    gone. Fuzz trees build no UI and no tests (`CMakePresets.json`), and no fuzz harness uses frost::search.
- **Three other conflicts**, each resolved so that both sides' intent survives:
  - `tests/CMakeLists.txt`: `main`'s list; one note for `search` naming ADR 0042 and ADR 0045.
  - `src/ui/CMakeLists.txt`: both header notes; `find` after `main`'s `shell`, `editor`, `toolwindows`, the guarded
    `lang`, `nav` and `workbench`.
  - `tests/ui/CMakeLists.txt`: `ui_find_tests` after `main`'s `ui_editor_tests`, `ui_nav_tests` and
    `ui_workbench_tests`, with its line in the header list.
- **Auto-merged:** `src/input/src/keymap_intellij.cpp` and `src/ui/shell/src/shell_menus.cpp` (the slice's lines
  beside `main`'s) and the three `intellij-*.txt` goldens (two added lines each). `keymap-reachability.txt` merged to
  `main`'s 213 actions; the follow-up below regenerates it.
- **The Directory scope's TODO(M2)** (the pre-state) stays: the engine's `io::scanTree` call sets
  `readGitignore = false`, clears `skipNames` and walks with the scope's own excludes on purpose, so switching to
  shell-nav's gitignore-aware scan changes the scope's behaviour and tests. It is not a one-line switch (Next).
- **The label check:** the slice adds no tagged suite (`search_tests` and `ui_find_tests` are "unit"), so
  `tests/tools/test_verify_support.py` needed no change.
- **The build of the merged tree** (aca0ea8): `night.py build-gate` (39.0 GB commit free), `cmake --preset
  win-clangcl` and `cmake --build --preset win-clangcl-debug -j 8`: exit 0, 119 steps. Then ctest
  `-L "mod.(input|search|ui)"` on the hidden desktop: 589/591, the two failures of the follow-up below
  (`ui_find_tests`' 6 cases passed).

#### Fixture and golden follow-up (3b0025f, eleventh batch)
- **The failure:** `TinySolution.SolutionScopeSearchesEveryProjectFile` and
  `TinySolution.ProjectScopeSearchesTheCurrentFilesProject` expected one `tinyAnswer` match in the tiny MSBuild
  fixture's `App/main.cpp` and found 2. `w1/run-service` (82c6c56, ninth batch) made that program print
  "tiny answer N" for its run tests, so it calls `tinyAnswer()` twice (lines 17 and 30); the slice was based before
  that.
- **The fix** (3b0025f): both tests expect 2 matches in `main.cpp`. `lib.cpp`, `lib.h` and the matched-file counts (3
  for the solution, 1 for App's project) are unchanged, and the fixture note says why `main.cpp` has two. The
  expectation follows the fixture; no assertion is removed or loosened. A fix forward, not a revert.
- **The keymap goldens** (the pre-state), regenerated from the merged tree with `FROST_UPDATE_GOLDENS=1` (input_tests
  on the hidden desktop; in that mode every golden test reports "golden updated"). Only `keymap-reachability.txt`
  changed: 213 actions and 225 sequences become 215 and 227 in all eight layout lines (the slice's two entries on top
  of `main`'s), still 0 gaps with the same dead-key strokes. The `intellij-windows/linux/macos` goldens were already
  right after the merge, and every other input golden is byte-identical, so only additions appear.
- **Checked:** the Debug build (exit 0) and ctest `-L "mod.(input|search)"` on the hidden desktop: 276/276 (254
  input, 22 search).

#### Format follow-up (4ecb9ab, eleventh batch)
- **The failure:** the first batch run (Verification below) passed every test on both OSes, but its format check
  failed on ten files the slice added: `src/document/src/rewrite.cpp`, `src/search/src/find_in_files.cpp` and
  `replace_in_files.cpp`, `src/ui/find/src/find_feature.cpp`, `find_popup.cpp`, `find_session.cpp` and
  `find_tool_window.cpp`, and `tests/search/find_in_files_test.cpp`, `replace_in_files_test.cpp` and
  `tests/ui/find/find_ui_test.cpp`. `.clang-format` has not changed since the slice's base (52eb3d6), so the slice's
  sources were committed unformatted (its hand-off names lint, licence and feature checks, not format).
- **The fix** (4ecb9ab): clang-format 23.1.4 `-i` on the ten files (line breaks at the 120-column limit, one
  regrouped include block in `rewrite.cpp`, one nested conditional aligned), plus one hand edit: FileMask's `?` case
  wrote `"a\xC3\xA9" "c.txt"` as two adjacent literals (a hex escape would swallow the `c`), which clang-format split
  over two lines; it is now `"a\303\251c.txt"`, the same bytes (U+00E9 in UTF-8) in octal escapes. No token of code
  or test changes otherwise. A fix forward, not a revert: the cause was clear and the change mechanical.
- **Checked:** `clang-format --dry-run --Werror` clean for every C/C++ file of `src/search`, `src/ui/find`,
  `src/document`, `tests/search` and `tests/ui/find`; the Debug build (exit 0, 50 steps); ctest
  `-L "mod.(search|document|ui)"` on the hidden desktop: 374/374.

#### Verification (eleventh batch, merged tree 4ecb9ab)
- Before the batch run: the Windows Debug build after the merge and after each follow-up, and the touched suites
  through ctest on the hidden desktop (above).
- **The first run** of `tools\verify.ps1 -Quick -Jobs 8`, on 3b0025f, through `run_hidden_nobox.py` (a hidden desktop;
  no window opened on it), after `night.py build-gate` (32.8 GB commit free): 487.6 s, exit code 1. Every test passed
  on both OSes (win debug 2269/2275, 6 skipped; wsl debug 2155/2164, 9 skipped), and frost-lint, licensecheck (both
  OSes) and featurecheck were ok, but the format check failed on the slice's ten files (the format follow-up above).
  No slice was reverted.
- **The run that counts**, the same command on 4ecb9ab (clean tree; this record not yet written), after `night.py
  build-gate` (39.2 GB commit free): 533.4 s, exit code 0. Windows ran its Debug leg (ctest `-j 8`) and the checks;
  WSL ran `tools/verify.sh` in the ext4 mirror (`~/frost-src-e235f3842261`): `Verified: win debug 2269/2275 (6
  skipped), wsl debug 2155/2164 (9 skipped), wsl tsan-quick not-run (off by default), wsl tidy not-run (off by
  default), wsl licensecheck ok, format ok, frost_lint ok, licensecheck ok, featurecheck ok, tidy not-run (off by
  default)` (frost-lint 2001 files; licensecheck 39 packages on Windows, 35 on WSL). The test steps took 145.3 s
  (Windows, parallel at `-j 8`) and 309.3 s (WSL). The 11 `msbuild` and 17 `screenshot` tests ran and passed on
  Windows; `mod.search` has its 22 tests on both OSes. `FileWatcher.NewDirectoryAndItsFilesAreSeen`, the slice's WSL
  flake, passed in both runs.
- **The skips:** the tenth batch's, unchanged. Windows: the four `WatcherPerf` tests,
  `PollingWatcher.DirectorySymlinksAreNotFollowed` and `SafeWrite.SymlinksStayLinks`. WSL: the four `WatcherPerf`
  tests, `OsError.ErrnoTextStaysEnglishUnderATranslatedLocale`,
  `CrashpadReporter.PipeThatNeverAppearsTimesOutAndStopsTheHandler`,
  `MsBuildEvaluation.MapsEvaluatedMetadataToClangClFlags`,
  `MsBuildProvider.FailedEvaluationFallsBackToTheStaticModel` and
  `RhiGlyphPainter.RendersTheDisplayListWhereTheRasterBackendDoes`.
- **No test was lost:** against the tenth batch (win debug 2246, wsl debug 2132) the tree adds 23 tests on each OS,
  the 23 `TEST` cases the slice adds: `search_tests` 17 (beside shell-nav's 5 FuzzyPath cases, 22 in all) and
  `ui_find_tests` 6. The follow-ups change two expected counts (1 to 2, the fixture's two calls), the reachability
  golden's counts and formatting; no `TEST` line and no assertion line is removed.
- **The pre-state's checks:** `main` was clean at b04a621 and equal to `origin/main` at the start; no untracked
  `Testing/` folder appeared in the repository root during this batch (the integrator's ctest runs used
  `--test-dir` on the build tree), so nothing had to be moved aside.
- **Processes:** the runner ended every process tree it started; no night.py lock was taken (build-gate takes none)
  and no background loop is left. The cmake, ninja, ctest and test processes still running at the end belong to other
  agents' worktrees (`m5-git-core` among them) and were left alone.
- `-Quick` builds no ASan, TSan or fuzz tree. The slice's sanitizer, fuzz, stress and `-Full` runs are in "Deferred
  to the hardening phase (ADR 0031)", with `-Full` of `main`.

#### Merge of `m1/shell-nav` (9d00def, tenth batch)
- **The merge** (9d00def) of `m1/shell-nav` (588ddfe) into `main` at ac253cd: in io `IFileSystem::canonicalPath`
  (Windows: the real case of every component through GetFinalPathNameByHandleW; MemFs and Linux: the lexical form)
  and the tree scan's `.ignore` files, default build-output excludes and skipped `.git/.vs/.svn/.hg`; the new
  frost::search (`src/search`: the fuzzy path matcher and `file:line[:col]`/`file(line)` parsing), frost::ui_nav
  (`src/ui/nav`, Qt-free: navigation history, recent files and locations, the session JSON with its yyjson store,
  DocumentRegistry, ProjectFiles and MergePanes) and frost::ui_workbench (`src/ui/workbench`: the Workbench with the
  File System view, Find Action, Go to File, Search Everywhere, Recent Files and Locations, Back/Forward, session
  restore, the hot-exit restore prompt, the editor banners, the merge view, Save All and autosave); in frost::ui_shell
  ListPopup's filter mode, disabled rows and section headers, EditorViewState with `viewState`/`restoreViewState`,
  `IEditorFactory::canonicalPath` and tabs keyed by it; and in frost::app persistent AppServices (the document stack,
  the hot-exit journal, sessions, a thread pool and the file watcher), MainWindow owning a Workbench, and main()
  opening folders and solutions as projects (else the last project) and offering recoverable journals after the first
  frame. Feature rows 28, 29, 76, 77, 78, 91 and 92 are `in-progress` with acceptance tests. The slice record below
  says more.
- **ADR 0042** (`docs/adr/0042-shell-navigation.md`): the number is unchanged and no other ADR on `main` uses it (0043
  is `m1/editor-rhi`'s). Its references are right: 0015 (appearance), 0021 (yyjson), 0026 (display map), 0028 (save
  manager), 0031 (feature-first) and 0038 (shell frame). No line the slice adds cites the shell as ADR 0035.
- **The branch's own merges** of `m1/shell-frame` 9576c24 (33dfc14) and `m1/save-manager` e2b2362 (0756a45) were
  already on `main` (three merge bases: e2b2362, 9576c24 and 2e298a8), so those parts were no-ops. The pre-state's
  check: the slice tree still had the shell's ADR as `docs/adr/0035-shell-frame.md`, and it did not come back; git
  kept `main`'s rename to `0038-shell-frame.md` (b1d05bc), so `docs/adr` has 0035 (the build service), 0038 (the
  shell frame) and 0042 (this slice), each once.
- **Nine conflicts**, each resolved so that both sides' intent survives:
  - `src/CMakeLists.txt`: `main`'s text plus the slice's `add_subdirectory(search)` after the fuzz-guarded block
    (frost::search needs only core, so fuzz trees build it too). The slice's second, unguarded
    `add_subdirectory(build)` is dropped: `main` builds build inside the guard since the seventh batch.
  - `tests/CMakeLists.txt`: `main`'s `frost_add_test_directory` list and guards, with `search` after `lang`, so
    `search_tests` has `mod.search`.
  - `src/ui/CMakeLists.txt`: both header notes; `nav` and `workbench` after `main`'s `shell`, `editor`, `toolwindows`
    and the guarded `lang`. Fuzz trees build no UI (`FROST_FUZZ` needs `FROST_BUILD_UI=OFF`), so nav's and
    workbench's frost::document dependency needs no guard.
  - `tests/ui/CMakeLists.txt`: `ui_nav_tests` and `ui_workbench_tests` after `ui_editor_tests`, with their lines in
    the header list; `ui_screenshot_tests`' line keeps `main`'s form (the kind "unit" with the tag "screenshot").
  - `src/app/CMakeLists.txt`: frost::app links the slice's ui_workbench, ui_nav, document, storage, project, settings
    and sched beside `main`'s ui_shell, ui, input, io, diag and core; one header note.
  - `src/app/include/frost/app/app_services.hpp` and `main_window.hpp`: the slice's header notes (ADR 0038 and 0042).
  - `src/app/src/main.cpp`: the slice's two hunks, the persistent AppServices passed to MainWindow, and the command
    line opening folders and solutions as projects (or restoring the last project) before files open in tabs.
    `main`'s diagnostics flow around them is unchanged.
  - `tests/features/matrix.json`: rows 28, 29, 76, 77 and 78 take the slice's acceptance tests and status (91 and 92
    merged without a conflict); their other fields and rows 26, 27, 30, 70 and 226 stay `main`'s (ADR 0029's
    milestones and completions, which the slice's base did not have).
- **The composition** (the pre-state): `src/app` on `main` had not changed since the seventh batch's b1d05bc, and
  neither `m1/editor-view` nor `w1/tool-windows` wired anything into it, so the `src/app` conflicts were the two
  resolutions of the shell-frame merge (`main`'s b1d05bc and the slice's 33dfc14) plus the slice's composition. No
  composition piece was defined twice; shell-nav's structure stands, and `main`'s TODO(M16) note in `main.cpp`, the
  `.clang-tidy` files of `src/app` and `tests/app`, and `tests/app`'s `frost_desktop` lock and `PROCESSORS 2` stay.
  The new IEditorView and IEditorFactory members have defaults, and nothing on `main` but the shell's placeholder, the
  shell tests' fakes and the slice's DocumentEditorFactory implements them. `main`'s app tests passed in the batch run
  (Verification below). `w1/workbench` was not merged (the pre-state; Next).
- **Goldens and the label check** (the pre-state): the slice changes nothing under `tests/input` and adds no tagged
  suite (`search_tests`, `ui_nav_tests` and `ui_workbench_tests` are "unit"), so neither the keymap goldens nor
  `tests/tools/test_verify_support.py` needed an update; `KeymapReachability.Golden` and `tools.verify_support`
  passed in the batch run.
- **The build of the resolved tree** (before the merge commit, which records the same tree): `night.py build-gate`
  (35.2 GB commit free) and `cmake --build --preset win-clangcl-debug -j 8`: exit 1 at step 273 of 350, one compile
  error in `ui_workbench_tests` (the follow-up below).

#### Long-line option follow-up (cfbd46e, tenth batch)
- **The failure:** `WorkbenchTest.BannersShowLongLinesAndOutOfDateFiles` set
  `LoadServiceOptions::maxEditableLineChars`, which the eighth batch's long-line follow-up (4a9954b) renamed to
  `maxEditableLineBytes` when the rule moved to `kLongLineCapBytes`. The slice was based before it, so its own run
  never saw the rename.
- **The fix** (cfbd46e): the test sets `maxEditableLineBytes = 10`. Its long line is 50 ASCII `x`, 50 bytes as well as
  50 characters, so the case still opens a line over the cap read-only with the long-line banner; nothing else in the
  test changes and nothing is weakened. The slice's source never named the option. A fix forward, not a revert: the
  cause was clear and the change one identifier.
- **Checked:** `night.py build-gate` (37.8 GB commit free) and the Debug build: exit 0, 96 steps; then the slice's
  suites through ctest on the hidden desktop: 71/71 (WorkbenchTest, the ui_nav models, FuzzyPath and the app's
  MainWindow cases among them).

#### Verification (tenth batch, merged tree cfbd46e)
- Before the batch run: the Windows Debug build after the merge and after the follow-up (above), and the slice's
  suites after the follow-up.
- **The first run** of `tools\verify.ps1 -Quick -Jobs 8`, on cfbd46e, through `run_hidden_nobox.py` (a hidden desktop;
  no window opened on it), after `night.py build-gate` (37.5 GB commit free): 596.5 s, exit code 1. Every test passed
  on both OSes (win debug 2246/2252, 6 skipped; wsl debug 2132/2141, 9 skipped) and every other check was ok, but
  frost-lint failed on one file that is not in the tree: `Testing/Temporary/CTestCostData.txt`, under an untracked
  `Testing/` folder in the repository root (an empty ctest run's `CTestCostData.txt` and `LastTest.log`, written at
  02:43:56, after this session's first `git status` had shown the tree clean; frost-lint checks untracked files too).
  This session ran no ctest from that directory; the folder was moved, not deleted, to the integrator's scratchpad,
  and no slice was reverted.
- **The run that counts**, the same command on cfbd46e (clean tree; this record not yet written), after `night.py
  build-gate` (33.9 GB commit free): 475.7 s, exit code 0. Windows ran its Debug leg (ctest `-j 8`) and the checks;
  WSL ran `tools/verify.sh` in the ext4 mirror (`~/frost-src-e235f3842261`): `Verified: win debug 2246/2252 (6
  skipped), wsl debug 2132/2141 (9 skipped), wsl tsan-quick not-run (off by default), wsl tidy not-run (off by
  default), wsl licensecheck ok, format ok, frost_lint ok, licensecheck ok, featurecheck ok, tidy not-run (off by
  default)` (frost-lint 1975 files; licensecheck 39 packages on Windows, 35 on WSL). The test steps took 155.9 s
  (Windows, parallel at `-j 8`) and 266.7 s (WSL). The 11 `msbuild` and 17 `screenshot` tests ran and passed on
  Windows; `mod.search` has its 5 tests on both OSes.
- **The skips:** the ninth batch's, unchanged. Windows: the four `WatcherPerf` tests,
  `PollingWatcher.DirectorySymlinksAreNotFollowed` and `SafeWrite.SymlinksStayLinks` (no symlink right for this
  account). WSL: the four `WatcherPerf` tests, `OsError.ErrnoTextStaysEnglishUnderATranslatedLocale`,
  `CrashpadReporter.PipeThatNeverAppearsTimesOutAndStopsTheHandler`,
  `MsBuildEvaluation.MapsEvaluatedMetadataToClangClFlags`,
  `MsBuildProvider.FailedEvaluationFallsBackToTheStaticModel` and
  `RhiGlyphPainter.RendersTheDisplayListWhereTheRasterBackendDoes`.
- **No test was lost:** no `TEST` line and no assertion line is removed between ac253cd and cfbd46e; the follow-up
  renames one option in a test's set-up. Against the ninth batch (win debug 2220, wsl debug 2111) the tree adds 32
  tests on Windows and 30 on WSL, the 32 `TEST` cases the slice adds: `tests/ui` 22 (`ui_workbench_tests` 14,
  `ui_nav_tests` 8), `tests/search` 5, `tests/io` 3 and `tests/app` 2. Two of them build only on Windows:
  `RealFileSystem.CanonicalPathGivesOneSpellingPerFile` and `WorkbenchWindows.CaseVariantsOpenOneDocument`.
  `frost_process_tests`' Linux cache now also redirects `XDG_DATA_HOME` (the GUI's journal and sessions), an
  addition.
- **Processes:** the runner ended every process tree it started; no night.py lock was taken (build-gate takes none)
  and no background loop is left. The ctest, test and `verify.sh` processes still running at the end belong to other
  agents' worktrees (`m3-editor-insight`, `m2-cmake`, `w1-workbench`) and were left alone.
- `-Quick` builds no ASan, TSan or fuzz tree. The slice's sanitizer, fuzz, stress and `-Full` runs are in "Deferred
  to the hardening phase (ADR 0031)", with `-Full` of `main`.

#### Merge of `w1/run-service` (fcc0a46, ninth batch)
- **The merge** (fcc0a46) of `w1/run-service` (82c6c56) into `main` at d34334c: RunService, RunSession and
  `run_target` in frost::build, the `onDone` callback on `BuildService::build`, ProcessSpec `rawArguments` and
  `newConsole` in io, `parseConfigurationProperties` in project, the new frost::ui_run (`src/ui/run`: RunConsole,
  RunController and the run actions), Ctrl+F5 (`run.runWithoutDebugging`) as a Visual Studio alias in the IntelliJ
  keymap (unbound on macOS, where the swap would give VoiceOver's Meta+F5), and a synthetic `App.vcxproj.user` and a
  richer `main.cpp` in the `tiny_sln` fixture; the slice record below says more. ADR 0040
  (`docs/adr/0040-run-service.md`); the number is unchanged and no other ADR on `main` uses it, and its "ADR 0035" is
  the build service, as on `main`. The branch's own merge (8ea53fb) of `w1/build-service` 8d77400 was already on
  `main`, so that part was a no-op.
- **Six conflicts**, each resolved so that both sides' intent survives:
  - `src/CMakeLists.txt` and `tests/CMakeLists.txt`: `main`'s text. The slice commit changes neither file; the branch
    only lacked `main`'s later additions (diff, syntax, settings, document and lang; `frost_add_test_directory` and its
    guards), so `tests/build` keeps `mod.build`.
  - `src/ui/CMakeLists.txt`: both header notes; the slice's `if(TARGET frost::build)` around `add_subdirectory(run)`
    stays.
  - `tests/build/CMakeLists.txt`: `build_msbuild_tests`' note keeps `main`'s form (8ee7a1d: the kind "integration"
    with the tag "msbuild") and gains the slice's RunService runs; the new `build_run_tests` is "integration".
  - `tests/ui/CMakeLists.txt`: `ui_run_tests` after `ui_toolwindows_tests`, with its line in the header list.
  - `src/project/src/vcxproj_reader.cpp`: both new functions side by side, `main`'s `clCompileMetadata`
    (`w2/clangd-diagnostics`) and the slice's `parseConfigurationProperties`.
- **The keymap goldens** (the pre-state): the slice's regenerated input goldens (one `run.runWithoutDebugging` line in
  each `intellij-*.txt`; 211 to 212 actions and 223 to 224 sequences in `keymap-reachability.txt`) merged without a
  conflict, since `main` had not touched them since the slice's base. `w2/clangd-nav`'s merge regenerated them once
  more (its merge section below).
- **Not wired yet:** nothing in `src/app` uses frost::ui_run; the W1 workbench follow-up does that (Next).
- **The orchestrator's decision on its first known bug:** cmd.exe interpreting `^ & | < >` and `%VAR%` in the external
  console's arguments is queued as a follow-up: a tiny own console helper exe (`frost-console-host`) that starts the
  program directly with the exact command line, waits, prints "Press any key to continue" and keeps the exit code,
  replacing the `cmd /c` wrapper (Next).
- **The build after the merge commit:** `night.py build-gate` (39.2 GB commit free) and `cmake --build --preset
  win-clangcl-debug -j 8`: exit 0, 209 steps.

#### Merge of `m1/editor-rhi` (97e490e, ninth batch)
- **The merge** (97e490e) of `m1/editor-rhi` (9438b85) into `main` at fcc0a46: the QRhi glyph-atlas editor renderer
  behind IEditorRenderer (EditorGlyphAtlas, RhiGlyphPainter, RhiEditorRenderer with RhiEditorViewport, and the
  backend choice in `editor_backend`), the `editor.renderer` setting (auto, raster or rhi; auto picks raster in a
  remote session, on a WARP adapter and on Linux), the lazy QRhi attach after the first raster frame, a run-time
  fallback that keeps the editor state, and atlas rebuilds on font, zoom and DPI changes; the slice record below says
  more. ADR 0043 (`docs/adr/0043-editor-qrhi-renderer.md`); the number is unchanged and no other ADR on `main` uses
  it, and its references (ADR 0007 decisions 1, 3, 5 and 8, ADR 0011 A1, ADR 0037) are right. The branch's own merge
  (dd43253) of `m1/editor-view` 3acd71c was already on `main`, so that part was a no-op (the pre-state).
- **Two conflicts**, each resolved so that both sides' intent survives: `src/CMakeLists.txt` takes `main`'s text (the
  branch only lacked document, lang and build's move into the fuzz guard), and `tests/ui/CMakeLists.txt` takes
  `main`'s header list with the slice's QRhi note on `ui_editor_tests` (`editor/editor_rhi_test.cpp` joined its
  sources without a conflict).
- **The pins** (the pre-state): the slice changes no theme and no theme or registry pin. Nothing under
  `resources/themes`, `src/ui/model`, `src/ui/theme_compiler` or `tests/ui/model` changes, so `kExpectedRegistryHash`
  and the theme blob size stay the eighth batch's. The settings registry gains one entry, `editor.renderer` (an enum,
  default `auto`, application scope, under Editor/General/Appearance), with its typed key `key::editorRenderer`, which
  `SettingsRegistry.TypedKeysMatchTheRegistry` checks; the registry has no pinned count or golden (its size test is a
  lower bound), so nothing else needed an update.
- **The orchestrator's decisions:** the view-level QRhi path is unverified on screen (a QRhiWidget never initializes
  under the offscreen QPA); the W1 workbench follow-up adds a hidden-desktop render self-test, and the preview defaults
  to raster if that test fails (Next). A theme change that does not rebuild the atlas is a recorded deviation (the
  atlas holds coverage only; ADR 0043).
- **The build after the merge commit:** `night.py build-gate` (40.6 GB commit free) and the Debug build: exit 0, 81
  steps.

#### Merge of `w2/clangd-nav` (29869f9, ninth batch)
- **The merge** (29869f9) of `w2/clangd-nav` (660a1e9) into `main` at 97e490e: in frost::lang the MSBuild-evaluated
  compile-commands provider and the provider chain (existing, then MSBuild, then static), the ILspRequester seam,
  models for completion, signature help, hover, navigation, usages, highlights, symbols, rename, code actions and
  formatting, and WorkspaceEdit parsing with its applier; the new frost::ui_lang (`src/ui/lang`: the widgets and
  LanguageController, with the IntelliJ actions registered); and `navigate.relatedFiles` = Ctrl+Alt+Home (macOS
  Ctrl+Meta+Up) in the keymap; the slice record below says more. ADR 0041
  (`docs/adr/0041-clangd-navigation-completion-msbuild-commands.md`); the number is unchanged and no other ADR on
  `main` uses it, and its references (0016, 0031, 0032, 0034 and 0036) are right. The branch's own merge (49f5bb0) of
  `w2/clangd-diagnostics` e7d9ccc was already on `main`, so that part was a no-op.
- **Four conflicts**, each resolved so that both sides' intent survives:
  - `tests/CMakeLists.txt`: `main`'s text; settings and lang already come in through `frost_add_test_directory`.
  - `src/ui/CMakeLists.txt`: both header notes (shell, editor, ui_run, then ui_lang), and the slice's
    `if(TARGET frost_lang)` around `add_subdirectory(lang)` after `main`'s shell, editor and toolwindows.
  - `tests/lang/CMakeLists.txt`: `lang_clangd_tests`' note keeps `main`'s form (the kind "integration" with the tag
    "clangd"). `lang_msbuild_tests` (Windows only) already had the tags-after-kind form on the branch (`LABELS
    integration msbuild clangd`), as the orchestrator asked, and its note now names the kind and tags the same way.
  - `tests/ui/CMakeLists.txt`: `ui_lang_tests`' line after `ui_run_tests`' in the header list; its target merged
    without a conflict after `ui_run_tests`.
- **The keymap goldens, regenerated** (the pre-state): both slices took `keymap-reachability.txt` from 211 to 212
  actions and from 223 to 224 sequences on every layout row, so git merged the identical change once and
  `KeymapReachability.Golden` failed on the merged tree (213 actions, 225 sequences). Before the merge commit, the
  goldens were regenerated from the merged Windows Debug tree with `FROST_UPDATE_GOLDENS=1` and `input_tests`
  (hidden), as `tests/input/support/golden.hpp` says. The update run rewrites every input golden; only
  `keymap-reachability.txt` changed: its eight count lines (213 actions, 225 sequences, 0 gaps on each layout and
  platform), with the dead-key lines unchanged. Against d34334c the three `intellij-*.txt` goldens gain exactly two
  lines each (`run.runWithoutDebugging` and `navigate.relatedFiles`) and lose none. `input_tests` then passed 234/234.
  The reachability test's hard asserts (de-DE and en-US complete on both platforms, pl-PL and fr-FR against their
  in-code list of expected gaps) are unchanged, so the regeneration cannot hide a gap.
- **Not wired yet:** nothing implements IEditorLanguageHost over the real editor, so none of the features work in the
  running app (Next). The orchestrator's note: the MSBuild evaluation cache ignores environment-variable changes unless
  an imported file changes (deferred, and the slice record's known bug).
- **The build after the resolution** (before the merge commit, since the goldens needed the merged tree): `night.py
  build-gate` (39.7 GB commit free) and the Debug build: exit 0, 82 steps.

#### Label-check follow-up (76d5e7f, ninth batch)
- **The failure:** the first batch run (on 29869f9) failed one test on Windows, `tools.verify_support`
  (`BuildTreeLabelsTest.test_one_kind_label_and_tags_after_it`). That test, from the seventh batch's label follow-up
  (8ee7a1d), pins which suites carry the "msbuild" and "clangd" tags, and `w1/run-service` and `w2/clangd-nav` were
  based before it, so their own runs never saw it. Six tests had a tag outside the pinned suites: `MsBuildRun.*` (2,
  `build_msbuild_tests`, "msbuild") and `MsBuildEvaluationE2E.*` (2, `lang_msbuild_tests`, "msbuild" and "clangd").
  Every one of them had the right kind ("integration") and the `frost_desktop` lock.
- **The fix** (76d5e7f, `tests/tools/test_verify_support.py`): the pinned prefixes gain `MsBuildRun.` (msbuild) and
  `MsBuildEvaluationE2E.` (msbuild and clangd), and the note names `lang_msbuild_tests`. The other rules (one kind
  label, a tag only on its suites, the kind and the lock for the integration suites) are unchanged, so nothing is
  weakened; the unit-labelled `MsBuildEvaluation.*` and `MsBuildProvider.*` in `lang_unit_tests` still must not carry
  a tag. A slice fix forward, not a revert: the cause was clear and the change small.
- **Checked:** `tools.verify_support` passed in the Windows Debug tree (hidden ctest, 11.0 s); then the batch run
  again (the Verification below).

#### Verification (ninth batch, merged tree 76d5e7f)
- Before the batch run: the Windows Debug build after each of the three merges (above), and `input_tests` after the
  golden regeneration.
- **The first run** of `tools\verify.ps1 -Quick -Jobs 8`, on 29869f9 (clean tree), through `run_hidden_nobox.py` (a
  hidden desktop; no window opened on it), after `night.py build-gate` (40.5 GB commit free): 471.9 s, exit code 1.
  Windows failed one test, `tools.verify_support`, and was otherwise 2213/2220 (6 skipped); WSL passed (2102/2111, 9
  skipped) and every check was ok. The cause and the fix forward are the label-check follow-up above; no slice was
  reverted.
- **The run that counts**, the same command on 76d5e7f (clean tree; this record not yet written), after `night.py
  build-gate` (40.7 GB commit free): 400.2 s, exit code 0. Windows ran its Debug leg (ctest `-j 8`) and the checks;
  WSL ran `tools/verify.sh` in the ext4 mirror (`~/frost-src-e235f3842261`): `Verified: win debug 2214/2220 (6
  skipped), wsl debug 2102/2111 (9 skipped), wsl tsan-quick not-run (off by default), wsl tidy not-run (off by
  default), wsl licensecheck ok, format ok, frost_lint ok, licensecheck ok, featurecheck ok, tidy not-run (off by
  default)` (frost-lint 1944 files; licensecheck 39 packages on Windows, 35 on WSL). The test steps took 125.7 s
  (Windows, parallel at `-j 8`) and 233.9 s (WSL). The 11 `msbuild` tests (the seven before, `MsBuildRun`'s two and
  `MsBuildEvaluationE2E`'s two) and the 17 `screenshot` tests ran and passed on Windows.
- **The skips:** Windows, the same six as in the eighth batch: the four `WatcherPerf` tests,
  `PollingWatcher.DirectorySymlinksAreNotFollowed` and `SafeWrite.SymlinksStayLinks` (no symlink right for this
  account). WSL, the eighth batch's six (the four `WatcherPerf` tests,
  `OsError.ErrnoTextStaysEnglishUnderATranslatedLocale` and
  `CrashpadReporter.PipeThatNeverAppearsTimesOutAndStopsTheHandler`) and three new ones, each skipped on purpose off
  Windows: `MsBuildEvaluation.MapsEvaluatedMetadataToClangClFlags` (its canned evaluation uses Windows paths),
  `MsBuildProvider.FailedEvaluationFallsBackToTheStaticModel` (MSBuild evaluation runs on Windows only) and
  `RhiGlyphPainter.RendersTheDisplayListWhereTheRasterBackendDoes` (QRhi's Null backend on Linux; ADR 0043).
- **No test was lost:** no `TEST` line and no assertion line is removed between d34334c and 76d5e7f. The lines that
  change on purpose: the eight count lines of `keymap-reachability.txt` (the regeneration above), the label check's
  two pinned prefix lists (the follow-up above) and the editor harness, whose `show()` is now an option that defaults
  to on. Against the eighth batch (win debug 2121, wsl debug 2018) the tree adds 99 tests on Windows and 93 on WSL,
  the 99 `TEST` cases the slices add: `w1/run-service` 37 (`tests/build` 29, `tests/ui` 5, `tests/io` 2,
  `tests/project` 1), `m1/editor-rhi` 13 (`tests/ui`) and `w2/clangd-nav` 49 (`tests/lang` 36, `tests/ui` 13). Six of
  them build only on Windows: `MsBuildRun`'s two, `MsBuildEvaluationE2E`'s two,
  `RealProcessLauncher.RawArgumentsReachTheChildVerbatim` and `RunSession.TheExternalConsoleWrapperKeepsTheExitCode`.
- **Processes:** the runner ended every process tree it started; no night.py lock was taken (build-gate takes none)
  and no background loop is left.
- `-Quick` builds no ASan, TSan or fuzz tree. The slices' sanitizer, fuzz, stress and `-Full` runs are in "Deferred to
  the hardening phase (ADR 0031)", with `-Full` of `main`.

#### Merge of `m1/editor-view` (bde77a5, eighth batch)
- **The merge** (bde77a5) of `m1/editor-view` (3acd71c) into `main` at 52eb3d6: frost::ui_editor (`src/ui/editor`)
  with EditorView, the renderer seam with a raster backend, QtTextShaper, highlighting, key routing over the IntelliJ
  keymap, the find/replace bar, Go to Line, IME, mouse, clipboard, live settings and the status/signals/factory API;
  in the model `commands::pasteLines`, the `deleteLines` caret merge and `frost::text::kLongLineCapBytes`; the slice
  record below says more. ADR 0037 (`docs/adr/0037-editor-view.md`); the number is unchanged and no other ADR on
  `main` uses it. The branch's own merges of `m1/editor-model` 0b4aac1 (6ce7513), `m1/syntax` 681c749 (0976882) and
  `m1/settings` 481fc26 (b50fb7d) were already on `main`, so those parts were no-ops.
- **Six conflicts**, each resolved so that both sides' intent survives, and with the same resolutions as
  `w1/workbench`'s own merge of the slice (591ad72, on 8ee7a1d, which is `main` without the seventh batch's record):
  the merged tree equals 591ad72's apart from `docs/progress.md`, so `w1/workbench`'s later merge stays plain.
  - `src/CMakeLists.txt`, `tests/CMakeLists.txt` and `vcpkg.json`: `main`'s text. The branch only lacked `main`'s later
    additions (document, build, lang and diag; `frost_add_test_directory` and its guards; spdlog). Its
    `add_subdirectory(text/editor)` is already done by `tests/text/CMakeLists.txt`, so the editor model's tests keep
    `mod.text`.
  - `src/ui/CMakeLists.txt`: both subdirectories (`shell`, then `editor`) and both header notes.
  - `tests/ui/CMakeLists.txt`: `ui_editor_tests` after `ui_shell_tests`, with its line in the header list.
  - `tests/features/matrix.json`: rows 57, 85, 94 and 250 take the slice's acceptance tests and `in-progress`; every
    other row stays `main`'s (ADR 0029's milestones for rows 59, 66, 95, 246 and 251-256).
- **The theme pins** (the pre-state): the slice adds 37 `Editor.*`/`Syntax.*` colour keys to the four Glacier themes and
  updates `ui_model_tests`' `kExpectedRegistryHash` (0x229dd62c1484c1a3) and the pinned theme blob size, as the tests
  instruct. `m1/shell-frame`'s merge changed neither pin: no commit between 023f354 and 52eb3d6 touches `src/ui/model`,
  `src/ui/theme_compiler`, `resources/themes` or `tests/ui/model`, so the slice's values are the merged tree's and
  nothing was recomputed. `Registry.TablesConsistent` and the theme blob tests passed in the batch run.
- **The build after the merge commit:** `night.py build-gate` (35.4 GB commit free) and `cmake --build --preset
  win-clangcl-debug -j 8`: exit 0, 150 steps.

#### Long-line follow-up (4a9954b, eighth batch)
- **kLongLineCapBytes in the load service** (the pre-state's follow-up): `m1/save-manager`'s placeholder
  `kMaxEditableLineChars` (1 Mi characters) is now `kMaxEditableLineBytes = frost::text::kLongLineCapBytes` (1,000,000
  bytes, ADR 0037), and `LoadServiceOptions::maxEditableLineChars` is `maxEditableLineBytes`. `ReadOnlyReason::LongLine`
  now means a line of more bytes than the cap, its break excluded: the cap past which the editor view stops shaping a
  row. ADR 0028 decision 7 names the new constant. Nothing else is wired (`w1/workbench` does that); neither
  `w1/workbench` nor `m1/editor-rhi` uses the old names.
- **Still O(1) for almost every text:** the snapshot summary counts the longest line in characters. Snapshot content is
  well-formed UTF-8, so a line has one to four times as many bytes as characters: a text no larger than the cap, or
  whose longest line has at most a quarter of the cap in characters, has no long line, and one whose longest line has
  more characters than the cap has one. Only the texts in between are measured line by line (`Snapshot::linesFrom`,
  O(size), at load).
- **`m1/save-manager`'s test stays meaningful:** `LoadServiceTest.OverlongLinesOpenReadOnly` keeps its boundaries
  (exactly the cap is editable, one byte more is read-only, a clean reload that brings a long line) and now checks
  bytes, not characters: two-byte characters that fill the cap stay editable (a CRLF does not count), one more makes
  the line long; a file whose line with the most characters is not the one with the most bytes; a large file of short
  lines; and restored hot-exit text. The old rule fails the new cases.
- **Slips on the way:** the first build failed on `text::LineIndex` (it is `frost::LineIndex`), and a PowerShell
  `Set-Content -Encoding utf8` put a BOM on `load_service.cpp`; both were fixed before the commit.
- **The build after the commit:** `night.py build-gate` (33.9 GB commit free) and the Debug build: exit 0, then
  `document_unit_tests` 34/34 (hidden) and clang-format clean on the three changed sources.

#### Merge of `w1/tool-windows` (e574965, eighth batch)
- **The merge** (e574965) of `w1/tool-windows` (c81008c) into `main` at 4a9954b: frost::ui_toolwindows
  (`src/ui/toolwindows`) with the Solution Explorer, the Build output pane, Problems, BuildActions with the shortcut
  table, ConfigurationCombo, TrustDialog and TrustPrompter, BuildController with GUI-thread marshalling and
  ISaveAllHandler, and in frost::input `KeymapService::setModuleDefaults`; the slice record below says more. ADR 0039
  (`docs/adr/0039-build-tool-windows.md`); the number is unchanged and no other ADR on `main` uses it, and its "ADR
  0035" is the build service, as on `main`. The branch's own merge (6a591e8) of `w1/build-service` 8d77400 was already
  on `main`, so that part was a no-op.
- **Three conflicts**, each resolved so that both sides' intent survives, and as in `w1/workbench`'s merge 43908a5: the
  merged tree equals 43908a5's apart from `docs/progress.md` and the long-line follow-up.
  - `src/io/include/frost/io/scripted_process_launcher.hpp`: both sides hold the same three ScriptedProcess fields
    (`racesTerminate`, `outputHeld`, `leftovers`) in a different order; `main`'s order (after `chunkBytes` and
    `chunkInterval`, from the seventh batch's merge of `w1/build-service`) stays.
  - `tests/CMakeLists.txt`: `main`'s text; `tests/build` already comes in through `frost_add_test_directory`.
  - `src/ui/CMakeLists.txt`: `toolwindows` joins after `shell` and `editor`.
- **Orchestrator decisions on its questions:** Build Solution stays Ctrl+Shift+B (the Visual Studio habit) as the
  single `kBuildShortcutDefaults` entry, although it shadows the IntelliJ keymap's Go to Type Declaration
  (`navigate.typeDeclaration`) while a solution is open; Ctrl+Shift+B against Ctrl+F9 is the user's open question
  (Questions for the user). The `StallHooks.ASlowSlotIsOneStallAndOneReport` flake it saw once under load is
  `m1/crash-diag`'s known timing flake (that slice record's Known bugs); it is now in the deferred list as well.
- **The build after the merge commit:** `night.py build-gate` (34.4 GB commit free) and the Debug build: exit 0, 152
  steps.

#### ADR-reference fix (791fa63, eighth batch)
- `createEditorView`'s note in `src/ui/editor/include/frost/ui/editor/editor_view.hpp` named the shell's ADR as 0035,
  its number before the seventh batch renumbered it; it reads ADR 0038 now. Comment only. `w1/workbench` and
  `m1/editor-rhi` keep that line as 3acd71c has it, so their merges stay clean. No other reference in the two slices
  is off: ADR 0039's "ADR 0035" is the build service, and ADR 0037's are 0011, 0025, 0026 and 0030.
- **The build after the commit** (after the batch run): its Verification bullet below.

#### Verification (eighth batch, merged tree e574965)
- Before the batch run: the Windows Debug build after both merges and the long-line follow-up (above), and
  `document_unit_tests` after the follow-up.
- **The run** of `tools\verify.ps1 -Quick -Jobs 8`, on e574965 (clean tree; the ADR-reference fix and this record not
  yet written), through `run_hidden_nobox.py` (a hidden desktop; no window opened on it), after `night.py build-gate`
  (34.1 GB commit free): 519.3 s, exit code 0. Windows ran its Debug leg (ctest `-j 8`) and the checks; WSL ran
  `tools/verify.sh` in the ext4 mirror (`~/frost-src-e235f3842261`): `Verified: win debug 2115/2121 (6 skipped), wsl
  debug 2012/2018 (6 skipped), wsl tsan-quick not-run (off by default), wsl tidy not-run (off by default), wsl
  licensecheck ok, format ok, frost_lint ok, licensecheck ok, featurecheck ok, tidy not-run (off by default)`
  (frost-lint 1872 files; licensecheck 39 packages on Windows, 35 on WSL). No test failed, so no slice was reverted
  and no fix was needed. The test steps took 201.9 s (Windows, parallel at `-j 8`) and 232.0 s (WSL). Another
  agent's verify ran beside it.
- **No bad objects this time:** none of the seventh batch's SEH 0xc0000005 crashes in the ScriptedProcessLauncher
  tests came back, so nothing was rebuilt with `SCCACHE_RECACHE=1`.
- **After the run:** the ADR-reference fix (791fa63, one comment) was built (Debug, 37 steps, exit 0), checked
  (clang-format, frost-lint 1872 files) and its 32 `Editor` tests in `mod.ui` passed (hidden ctest); a comment
  cannot change the counts above.
- **The skips:** the same six on each OS as in the seventh batch. Windows: the four `WatcherPerf` tests,
  `PollingWatcher.DirectorySymlinksAreNotFollowed` and `SafeWrite.SymlinksStayLinks` (no symlink right for this
  account). WSL: the four `WatcherPerf` tests, `OsError.ErrnoTextStaysEnglishUnderATranslatedLocale` and
  `CrashpadReporter.PipeThatNeverAppearsTimesOutAndStopsTheHandler` (Windows-only). The seven `msbuild` and 17
  `screenshot` tests ran and passed on Windows.
- **No test was lost:** no `TEST` line is removed between 52eb3d6 and e574965. Four assertion lines change on
  purpose: the `deleteLines` caret merge (ADR 0037), the two theme pins (604 body bytes, a 676-byte blob) and the
  long-line test's two-byte check, which now covers two documents. Against the seventh batch (win debug 2063, wsl
  debug 1960) the tree adds 58 tests on each OS, the 58 `TEST` cases the slices add: `tests/ui` 54
  (`ui_toolwindows_tests` 31, `ui_editor_tests` 23), `tests/text` 3 and `tests/input` 1. The long-line follow-up adds
  cases to an existing test.
- `-Quick` builds no ASan, TSan or fuzz tree. The slices' sanitizer, fuzz, stress and `-Full` runs are in "Deferred to
  the hardening phase (ADR 0031)", with `-Full` of `main`.

#### Merge of `w1/build-service` (eb82b95, seventh batch)
- **The merge** (eb82b95) of `w1/build-service` (8d77400) into `main` at 12edb19: BuildService, diagnostic resolution
  and index, English MSBuild output, infrastructure-only cleanup after MSBuild exits, the cancel-race fix, `$(VAR)`
  environment expansion in `.vcxproj`, and the new IProcess container calls (`containedProcesses`,
  `terminateContained`, `releaseContainer`, `abandonOutput`); the slice record below says more. The slice ran on
  `w1/project-sln` 15ba653 plus its own merge (84c332a) of `w1/build-msbuild` 111aad0, both on `main`.
- **ADR 0035** (`docs/adr/0035-build-service.md`) keeps its number; `m1/shell-frame`'s ADR, also written as 0035, is
  renumbered to 0038 (below). ADR 0035 supersedes ADR 0034 decisions 3 (language) and 4 (what ends after MSBuild
  exits), and ADR 0034's status line now says so.
- **Seven conflicts**, each resolved so that both sides' intent survives:
  - `src/CMakeLists.txt`: `build` moves into the `NOT FROST_FUZZ` block with storage, settings and project (it depends
    on frost::project, which fuzz trees do not build); `main`'s syntax and diag entries are unchanged.
  - `tests/CMakeLists.txt`: `main`'s `frost_add_test_directory` list and configure guards (`tests/build` was already
    in it).
  - `tests/build/CMakeLists.txt`: the slice's suite descriptions (BuildService over MemFs, BuildService over the real
    MSBuild) with `main`'s single kind label for `build_msbuild_tests`; its `msbuild` tag came back in the label
    follow-up (below).
  - `src/io/src/process_posix.cpp`: the slice's wake pipe, `/proc` reader and process-group listing; its own
    `openPidfd` is dropped for `main`'s `detail::openPidfd` (`child_reaper_posix.cpp`, ADR 0020).
  - `src/io/include/frost/io/scripted_process_launcher.hpp`, `src/io/src/scripted_process_launcher.cpp` and
    `tests/io/scripted_process_test.cpp`: `main`'s async-double fields (`chunkBytes`, `chunkInterval`) and includes
    and the slice's container fields (`racesTerminate`, `outputHeld`, `leftovers`) and includes.
- **The build after the merge commit:** `night.py build-gate` (39.1 GB commit free) and `cmake --build --preset
  win-clangcl-debug -j 8` (CMake re-ran on its own): exit 0, 144 steps, no compiler warning (only Qt's own "No qtpaths
  executable found" configure notice, as after every merge below).

#### Merge of `m1/shell-frame` (b1d05bc, seventh batch)
- **The merge** (b1d05bc) of `m1/shell-frame` (9576c24, on 023f354) into `main` at eb82b95: frost::ui_shell
  (`src/ui/shell`), frost::i18n in core and `qtr` in ui, and frost::app's AppServices, MainWindow on ShellWindow and
  the main() wiring; the slice record below says more.
- **ADR renumbered to 0038** (orchestrator decision: the number clashed with `w1/build-service`'s ADR 0035, which
  merged first). `docs/adr/0035-shell-frame.md` is `docs/adr/0038-shell-frame.md` (`git mv` in the merge, with a
  Number line saying so), and every "ADR 0035" that means the shell now reads "ADR 0038": the ADR's title, 22 files in
  `src/ui/shell`, `src/ui` (`tr.hpp`, `CMakeLists.txt`), `src/app` (`app_services.hpp`, `main_window.hpp`), `src/core`
  (`i18n.hpp`), `src/input/src/layout.cpp` and `tests/input/display_text_i18n_test.cpp`, and the merged comments in
  `src/app/src/main.cpp`, `src/app/CMakeLists.txt` and `src/core/CMakeLists.txt`. frost::build's references keep 0035;
  `matrix.json` had no ADR note to change.
- **Six conflicts**, each resolved so that both sides' intent survives:
  - `src/app/CMakeLists.txt`: frost::app links `main`'s frost::diag and the slice's ui_shell, ui, input and io;
    `frost` (Linux) and `frost_app.dll` link ui_shell, ui and diag; `main`'s crashpad-handler deployment stays.
  - `src/app/src/main.cpp`: `main`'s diagnostics flow (the plugin-preload warning in the log, the scoped QApplication,
    the stall watchdog and the diagnostics thread after the first frame, the exit log line and the flush; ADR 0022)
    around the slice's AppServices, the appearance install with its notifications, and the files from the command
    line. The slice's `TODO(M1)` about logging a failed preload is done by `main`'s code.
  - `src/core/CMakeLists.txt` and `tests/core/CMakeLists.txt`: `main`'s log facade (`log.cpp`, `log_test.cpp`) and the
    slice's i18n (`i18n.cpp`, `i18n_test.cpp`).
  - `tests/ui/CMakeLists.txt`: the slice's `ui_shell_tests` description and `main`'s single kind label for
    `ui_screenshot_tests` (its `screenshot` tag came back in the label follow-up).
  - `tests/features/matrix.json`: rows 55, 219 and 239-242 take the slice's status (`in-progress`) and acceptance
    tests and `main`'s milestones and `completes` (ADR 0029: rows 55, 239 and 240 complete in M15); row 226 stays
    `main`'s (M15).
- **The import checks** (the slice's merge note: `frost_app.dll` now links frost::ui_shell, ui, input and io
  statically): `frost_process_tests --gtest_filter=FrostProcess.*Import*:FrostProcess.AppDll*`, run hidden on the
  merged Debug tree. LauncherImportsOnlyKernel32, AppDllHasNoDependentLoadFlags, AppDllEmbedsNoManifest and
  AppDllImportsOnlyAllowedDlls passed, so the DLL still delay-loads ws2_32.dll and nothing else (79512d6).
- **Reserved action ids** (the slice's note): the shell's actions follow the IntelliJ keymap ids, plus
  `window.closeOtherTabs`, `window.closeAllTabs`, `window.closeAllButPinned`, `window.pinTab`, `window.notifications`,
  `view.toggleToolbar`, `view.toggleStatusBar`, `view.compactMode`, `view.zoomInIde`, `view.zoomOutIde`,
  `view.resetIdeZoom`, `file.openFile`, `file.exit` and `help.about`. Other slices must not register these ids.
- **Orchestrator decisions on its questions:** the renumbering above. The three `FrostProcess.Restart*` tests that
  fail when `frost_process_tests` runs directly through `run_hidden_nobox.py`, outside ctest, are environmental, not a
  regression; they pass under `verify.ps1` (Verification below).
- **The build after the merge commit:** `night.py build-gate` (40.8 GB commit free) and the Debug build: exit 0, 178
  steps, no compiler warning.

#### Merge of `w2/clangd-diagnostics` (db9d24e, seventh batch)
- **The merge** (db9d24e) of `w2/clangd-diagnostics` (e7d9ccc, on 023f354 plus its merge a96da6f of `m1/settings`)
  into `main` at b1d05bc: frost::lang (`src/lang`, layer lang at rank 7) with the LSP client, clangd supervision,
  compile-command providers, document sync and the diagnostics store, and the frost::project vcxproj reader's
  ClCompile metadata; the slice record below says more. ADR 0036 (`docs/adr/0036-clangd-lsp-client-diagnostics.md`);
  the number is unchanged and no other ADR on `main` uses it.
- **Four conflicts**, each resolved so that both sides' intent survives:
  - `src/CMakeLists.txt`: `lang` joins `main`'s `NOT FROST_FUZZ` block after `build` (it needs project, settings and
    yyjson).
  - `src/core/CMakeLists.txt`: `main`'s i18n and log sources. The slice's frost::core log facade is a byte-for-byte
    copy of `main`'s (from `m1/crash-diag`), so its add/add resolved to `main`'s files (orchestrator decision).
  - `tests/CMakeLists.txt`: `tests/lang` comes in through `frost_add_test_directory`, after `build`, so its tests
    carry `mod.lang`.
  - `tests/features/matrix.json`: row 98 takes the slice's `in-progress` and acceptance test; rows 59, 60, 66 and 99
    stay `main`'s (ADR 0029's milestones; `m1/settings`' row 59).
- **One change without a textual conflict:** `lang_clangd_tests` said `LABELS clangd`, which `main`'s `frost_add_test`
  refuses (one kind label, ADR 0027). In the merge it is `integration`: it starts real clangd processes, so it takes
  `RESOURCE_LOCK frost_desktop`. Its `clangd` tag came back in the label follow-up.
- **Orchestrator decisions on its questions:** the log facade above. The `.props`-sheet gap in the synthesized compile
  commands is being closed by `w2/clangd-nav` (in flight) with an MSBuild-evaluated provider (`msbuild
  -getItem:ClCompile`).
- **The build after the merge commit:** `night.py build-gate` (34.6 GB commit free) and the Debug build: exit 0, 64
  steps, no compiler warning.

#### Merge of `m1/save-manager` (5fbd262, seventh batch)
- **The merge** (5fbd262) of `m1/save-manager` (e2b2362) into `main` at db9d24e: frost::document (`src/document`, the
  new layer `document` at rank 6 in `cmake/FrostLayers.cmake`) with LoadService, FileDocument, SaveManager,
  AutosaveController and SavePolicies, and in frost::io `IFileSystem::safeWrite`, `parseAtomicTempName` and
  `removeStaleTempFiles`; the slice record below says more. ADR 0028 (`docs/adr/0028-save-manager.md`); the number is
  unchanged and no other ADR on `main` uses it. The branch's own merges of `m1/diff-merge` 7851f95 (6ef9c47) and
  `m1/settings` 481fc26 (fc17004) were already on `main`, so those parts were no-ops (orchestrator decision).
- **Five conflicts**, each resolved so that both sides' intent survives:
  - `src/CMakeLists.txt`: `document` joins `main`'s `NOT FROST_FUZZ` block after `project` (rank 6, below build and
    lang at 7); `diff` stays where `main` has it, after `text`.
  - `tests/CMakeLists.txt`: `tests/document` comes in through `frost_add_test_directory`, after `project`, so its
    tests carry `mod.document`.
  - `NOTICE` and `tests/fuzz/CMakeLists.txt`: `main`'s text, which already holds the JGit paragraph (wrapped) and the
    `diff_merge` target that the branch had from `m1/diff-merge`.
  - `tests/features/matrix.json`: rows I2 and 218 take the slice's acceptance tests (both stay `in-progress` until the
    UI is wired); every other row stays `main`'s.
- **Orchestrator decisions on its questions:** FrostLayers gets the `document` layer at rank 6. Its known bug
  "document keys are case-sensitive on Windows" is being fixed in `m1/shell-nav` (canonical real-case paths at every
  open).
- **Orchestrator decision on ADR 0019 Q5** (under Questions for the user until this batch; moved here): diff3-style
  conflict markers stay the default, and the save-manager prompt's labels are "Keep my version", "Take disk version"
  and "Compare..." (`m1/shell-nav` builds the merge view).
- **PLAN.md section 3.2** still lists SaveManager under `src/text`; ADR 0028 decision 1 and the comment at
  `FROST_LAYER_RANK_document` in `cmake/FrostLayers.cmake` record `src/document`. Not changed in this batch (deferred
  list).
- **The build after the merge commit:** `night.py build-gate` (34.6 GB commit free) and the Debug build: exit 0, 272
  steps, no compiler warning.

#### Label follow-up (8ee7a1d, seventh batch)
- **Tags after the kind label** (the pre-state's follow-up): `frost_add_test`'s `LABELS` starts with the kind (unit,
  integration, stress or perf; default unit), which alone sets the scheduling defaults; any labels after it are
  free-form tags, lower-case names that are not a kind. The labels reach `gtest_discover_tests` as one quoted
  argument, so ctest sees one LABELS value instead of a property per element (the reason the sixth batch had to cut
  them).
- **Restored:** `build_msbuild_tests` has `LABELS integration msbuild`, `ui_screenshot_tests` `LABELS unit screenshot`
  and `lang_clangd_tests` `LABELS integration clangd`, so `ctest -L msbuild`, `-L screenshot` and `-L clangd` select
  them again: 7, 17 and 3 tests in `ctest -N` on the Windows Debug tree, which has 2132 tests before and after the
  change. The two CMake comments that named a `-R` filter instead are updated.
- **The self-test:** `tools.verify_support`'s BuildTreeLabelsTest gains `test_one_kind_label_and_tags_after_it`: in
  the build tree every test has exactly one kind label, and the three tagged suites carry their tag, their kind and,
  for integration, the `frost_desktop` lock. It and the suite passed on the Windows Debug tree (hidden). ADR 0027's
  decisions 3 and 5 and its Consequences are amended to say so.
- **A slip on the way:** the first version took the tags with `list(SUBLIST ... 1 -1 ...)`, which CMake 4.4.5 rejects
  for a one-element list ("begin index: 1 is out of range"), so the configure failed; `list(POP_FRONT)` on a copy
  replaced it before the commit.
- **The build after the commit:** `night.py build-gate` (39.0 GB commit free) and the Debug build (CMake re-ran): exit
  0, 26 steps.

#### Verification (seventh batch, merged tree 8ee7a1d)
- Before the batch run: the Windows Debug build after each of the four merges and the label follow-up (above), the
  import checks after `m1/shell-frame`, and `tools.verify_support` after the follow-up.
- **The first run** of `tools\verify.ps1 -Quick -Jobs 8`, on 8ee7a1d (clean tree; this record not yet written) through
  `run_hidden_nobox.py` (a hidden desktop; no window opened on it), after `night.py build-gate` (40.9 GB commit free),
  517.5 s, exit 1: `win debug 2010/2063 (6 skipped)`, `wsl debug 1954/1960 (6 skipped)`; format, frost_lint (1814
  files), licensecheck and featurecheck ok. WSL was green. On Windows 47 tests failed, every one in code that runs on
  ScriptedProcessLauncher: `ScriptedProcessLauncher.*` and `ScriptedAsyncProcess.*` (22, `io_unit_tests`),
  `BuildSession.*`, `ServiceTest.*`, `StartMsBuild.*` and `ListVsInstances.*` (19, `build_unit_tests`),
  `CrashpadReporter.*` (5, `diag_tests`) and `DiffGit.RunnerFaults`. Each died at once with an access violation (SEH
  0xc0000005 in the test body, 0 ms).
- **No source change fixed it:** the merged scripted launcher matched both parents' code, and recompiling only
  `scripted_process_launcher.cpp.obj` and `scripted_process_test.cpp.obj` with `SCCACHE_RECACHE=1` made all 22 io
  tests pass. So every Debug object compiled since the first merge (278) was deleted and rebuilt with
  `SCCACHE_RECACHE=1` (exit 0, 382 steps, 114 s, no compiler warning), and ctest `--rerun-failed -j 8` (hidden) passed
  all 47. The likely cause is a bad object from the shared sccache cache or a stale incremental object; it is in the
  deferred list. Nothing in the tree was changed, so no fix commit.
- **The second run**, on 8ee7a1d again (this record not yet written), after `night.py build-gate` (40.4 GB commit
  free), 398.1 s, exit 0. Windows ran its Debug leg (ctest `-j 8`) and the checks; WSL ran `tools/verify.sh` in the
  ext4 mirror (`~/frost-src-e235f3842261`): `Verified: win debug 2057/2063 (6 skipped), wsl debug 1954/1960 (6
  skipped), wsl tsan-quick not-run (off by default), wsl tidy not-run (off by default), wsl licensecheck ok, format
  ok, frost_lint ok, licensecheck ok, featurecheck ok, tidy not-run (off by default)` (frost-lint 1814 files;
  licensecheck 39 packages on Windows, 35 on WSL). No test failed. The test steps took 135.4 s (Windows, parallel at
  `-j 8`) and 227.3 s (WSL, serial). Another agent's `-Quick` (`w1/tool-windows`, in its own worktree) ran beside the
  first run.
- **The skips:** on Windows the four `WatcherPerf` tests (outside optimised, unsanitised builds),
  `PollingWatcher.DirectorySymlinksAreNotFollowed` (creating a directory symlink fails for this account) and, new,
  `SafeWrite.SymlinksStayLinks` (the same reason; `m1/save-manager`'s known bug); on WSL the four `WatcherPerf` tests,
  `OsError.ErrnoTextStaysEnglishUnderATranslatedLocale` (no translated locale) and
  `CrashpadReporter.PipeThatNeverAppearsTimesOutAndStopsTheHandler` (Windows-only). The seven `msbuild` tests, the
  three `clangd` tests (on both OSes), the 17 `screenshot` tests and the `FrostProcess.Restart*` tests ran and passed.
- **No test was lost in the four merges:** no `TEST` and no assertion line is removed between 12edb19 and 8ee7a1d.
  Against the sixth batch (win debug 1890, wsl debug 1789) the tree adds 173 tests on Windows and 171 on WSL; the
  slices' test files add 170 `TEST` cases (`tests/lang` 57, `tests/document` 37, `tests/ui` 31, `tests/build` 21,
  `tests/io` 16, `tests/core` 5, `tests/project` 2, `tests/input` 1), and the rest are parameterised and platform-only
  cases.
- `-Quick` builds no ASan, TSan or fuzz tree. The slices' sanitizer, fuzz, stress and `-Full` runs are in "Deferred to
  the hardening phase (ADR 0031)", with `-Full` of `main`.

#### Merge of `m1/verify-tooling` (08b92fd, sixth batch)
- **The merge** (08b92fd) of `m1/verify-tooling` (2e286e0) into `main` at 2e298a8: parallel Windows ctest, no error
  boxes from tests, isolation defaults by kind label, `mod.*` module labels, the WSL PATH filter, `tools/perf.ps1` and
  the B28 harness, and clang-tidy and the TSan quick leg behind off-by-default switches; the slice record below says
  what they hold. ADR 0027; the number is unchanged and no other branch uses it. The slice ran on 5f377e7, the
  piece-tree merge, 43 commits behind `main`.
- **Seven conflicts**, each resolved so that both sides' intent survives:
  - `tests/CMakeLists.txt`: every test directory comes in through `frost_add_test_directory`, `main`'s `input`,
    `storage`, `project`, `build`, `diag` (under `NOT FROST_FUZZ`) and `ui` included, so the slice's configure guard
    passes and every test gets its `mod.<directory>` label (the slice's merge hazard 1).
  - `tests/tools/CMakeLists.txt`: `main`'s `asset_fetch` and `symbolize` suites and the slice's `verify_support`,
    `frost_perf` and `verify_scripts` suites are all registered. They now run as scripts in the build directory, as
    the slice's working-directory guard requires; both of `main`'s suites find their files from `__file__`.
  - `tests/cmake/CMakeLists.txt`: `main`'s `io_no_static_init` test and the slice's `PROCESSORS 4` for
    `FrostRuntimeDlls.CopiesOncePerDirectory`.
  - `tests/text/CMakeLists.txt`: `main`'s suite descriptions (anchors and undo, the display map, the encodings) and
    the slice's parallel-ctest note and `PROCESSORS` settings.
  - `tests/io/process_test.cpp`: `main` had moved `ProcessWatch` into `process_env.hpp` (ADR 0020); the slice's
    member-initializer constructors (a clang-tidy fix) are applied there.
  - `tools/verify.ps1` and `tools/verify.sh`: the slice's restructured steps (the changed-file list, ctest `-j`, tidy,
    the TSan quick leg, `-LE '^stress$'`) with `main`'s `-Full`-only symbolize step (ADR 0022) after the Windows
    configurations and after the Linux Debug run.
- **The slice's other merge hazards**, applied in the merge:
  - Hazards 2 and 4: `ui_screenshot_tests` takes `LABELS unit` and `build_msbuild_tests` `LABELS integration`, since
    `frost_add_test` now refuses more than one label. A correction to the hand-off: on `main` both second labels
    (`screenshot` and `msbuild`) were real ctest labels (the old `PROPERTIES LABELS "${ARG_LABELS}"` passed the list
    as one argument; the generated test files had `[[LABELS]] [[integration;msbuild]]`), so they were not dropped
    before. No script or preset selects by either label, so no test is lost, but `ctest -L msbuild` now selects
    nothing; the two CMake comments say so and name a `-R` filter. Several labels per test were deferred; the
    seventh batch's label follow-up (above) brought both back as tags.
  - Hazard 3: `ui_native_tests`, which calls `gtest_discover_tests` itself, holds `RESOURCE_LOCK frost_desktop`.
  - Hazard 4: `build_msbuild_tests` (MSBuild, cmd and ping), `diag_integration_tests` (crash_child, the crashpad
    handler, llvm-symbolizer and llvm-readobj) and `frost_process_tests` (frost.exe and its self-tests) are
    integration suites, so they hold `frost_desktop` through the default. `diag_tests` starts no process (its crash
    reporter tests run on ScriptedProcessLauncher), and no suite needed `RUN_SERIAL`.
  - Hazard 5: the F2 TODO about the FindOpenGL searches (entry "M0 decisions") is replaced by a done note.
- **Orchestrator decisions on its questions:** B28's `-Base HEAD` method stays recorded in ADR 0027 only;
  `budgets.json` is not changed in this phase (a budget-text change goes to the user at hardening); `-Tidy` and
  `-TsanQuick` go back to on-by-default when the hardening phase starts (PLAN.md 6.4; ADR 0031 defers, never removes).
- **The build after the merge commit:** `night.py build-gate` (no lock, 40.7 GB commit free) and `cmake --build
  --preset win-clangcl-debug -j 8` (CMake re-ran on its own): exit 0, 186 steps, no compiler warning (only Qt's own
  "No qtpaths executable found" configure notice, as after every merge below).

#### Merge of `m1/syntax` (b706290, sixth batch)
- **The merge** (b706290) of `m1/syntax` (681c749) into `main` at 08b92fd: frost::syntax (tree-sitter 0.27.1, seven
  MIT grammars, our own queries, SyntaxSession and SyntaxTree) and the vendor-lock tooling; the slice record below
  says what they hold. ADR 0023; the number is unchanged and no other branch uses it.
- **Four conflicts**, each resolved so that both sides' intent survives:
  - `src/CMakeLists.txt`: `syntax` follows `input`, outside the `NOT FROST_FUZZ` blocks (it needs no vcpkg port;
    tree-sitter is vendored), and `main`'s storage, project, build and diag blocks are unchanged. The `syntax` rank
    (5) was already in `cmake/FrostLayers.cmake`.
  - `tests/CMakeLists.txt`: `tests/syntax` comes in through `frost_add_test_directory`, after `input`.
  - `tools/verify.ps1` and `tools/verify.sh`: the slice's format exclusion of `third_party/tree-sitter` and
    `third_party/grammars` is applied to `m1/verify-tooling`'s restructured format step.
  - Merged without conflict: `REUSE.toml`, `NOTICE`, `.gitattributes`, `cmake/FrostCompilerOptions.cmake`,
    `cmake/FrostEmbed.cmake`, `tools/asset_fetch.py`, `tools/frost_lint.py`, `tools/licensecheck.py` and their tests.
- **One interaction is left for the hardening phase:** `m1/verify-tooling`'s clang-tidy step (`-Tidy`, off) excludes
  only the banned probes, fixtures and `build/` (`_EXCLUDED` in `tools/verify_support.py`), so once tidy is on it
  would analyse the vendored tree-sitter C sources. Excluding `third_party/` there, as the format step does, is in
  the deferred list.
- **The build after the merge commit:** `night.py build-gate` (40.4 GB commit free) and the Debug build: exit 0, 56
  steps, no compiler warning.

#### Merge of `m1/editor-model` (b2a6b49, sixth batch)
- **The merge** (b2a6b49) of `m1/editor-model` (0b4aac1) into `main` at b706290: frost::text_editor, the Qt-free
  editor commands and frost::text::Editor, with RE2 (and Abseil) and utf8proc from vcpkg; the slice record below says
  what they hold. ADR 0025; the number is unchanged and no other branch uses it.
- **Two conflicts**, each resolved so that both sides' intent survives:
  - `vcpkg.json`: asio, cpptrace, crashpad, curl (Linux only, no default features), gtest, pugixml, re2, spdlog,
    sqlite3, utf8proc and xxhash, in name order.
  - `tests/CMakeLists.txt`: `main`'s directory list is kept, and `tests/text/editor` is added from
    `tests/text/CMakeLists.txt` (`add_subdirectory(editor)`), so its tests carry `mod.text`.
    `frost_add_test_directory(text/editor)` would label them `mod.text/editor`, which `tools.verify_support`'s label
    test rejects (a module label names a top-level test directory) and the TSan selection never names. Fuzz trees add
    only `tests/fuzz`, so the tests need no `NOT FROST_FUZZ` guard; `src/text/editor` keeps its own.
  - Merged without conflict: the root `CMakeLists.txt` (`find_package` of re2 and utf8proc under `NOT FROST_FUZZ`),
    `src/CMakeLists.txt` (`text/editor` under the same guard) and `Snapshot::reversedChunks` in frost::text.
- **Orchestrator decisions on its questions:** Up on the first row and Down on the last row keep the caret where it is
  (Rider behaviour). deleteLines with several carets should merge carets that land on the same line; that fix is being
  made in `m1/editor-view` (in flight).
- **The build after the merge commit:** `night.py build-gate` (37.6 GB commit free) and the Debug build: exit 0, 114
  steps (vcpkg installed abseil, re2 and utf8proc), no compiler warning.

#### Merge of `m1/diff-merge` (88d75ac, sixth batch)
- **The merge** (88d75ac) of `m1/diff-merge` (7851f95) into `main` at b2a6b49: frost::diff, the histogram line diff
  and the three-way merge cores; the slice record below says what they hold. ADR 0019; the number is unchanged and no
  other branch uses it. The slice ran on 6fb6826, `m1/piece-tree`'s head.
- **Four conflicts**, each resolved so that both sides' intent survives:
  - `src/CMakeLists.txt`: `diff` follows `text`, outside the `NOT FROST_FUZZ` blocks (it needs only core and text, and
    the new fuzz target links it).
  - `tests/CMakeLists.txt`: `tests/diff` comes in through `frost_add_test_directory`, after `text` and before `fuzz`,
    which reuses its support library.
  - `tests/fuzz/CMakeLists.txt`: `main`'s `io_ignore_rules` and `text_decode` targets and the slice's `diff_merge`
    target are all registered.
  - `NOTICE`: `main`'s asset and tree-sitter paragraphs, then the slice's JGit attribution as a paragraph of its own.
- **PLAN.md section 3.2** (ADR 0019 D1 and Q6, left to the integrator): the layout gains `src/diff/` (histogram line
  diff, refinement, three-way merge cores, ADR 0019), and `src/vcs/`'s entry reads "git (on src/diff's diff and
  merge)".
- **For `m1/save-manager`** (ADR 0019 D1): FrostLayers forbids edges between different layers of equal rank, so a
  target that links frost::storage (layer storage, rank 4) and frost::diff (layer text, rank 4) needs rank 5 or more.
- **Orchestrator decisions on its questions:** its LongPathsEnabled blocker is not a blocker. The two FrostProcess
  long-path tests failed only on its old base 6fb6826; `main` at 023f354 runs and passes them, and so does this
  batch's run (Verification). Q4: keep the 2^22 cap everywhere (option (a)). Q2: the rewritten histogram, which cites
  JGit's algorithm only, is accepted; no code-level port. Q1 and Q3 (a pinned classic-dialect git oracle; which git
  defines M5's criterion) are deferred to M5 and the hardening phase. Q5 was decided in the seventh batch (the merge
  of `m1/save-manager` above).
- **The build after the merge commit:** `night.py build-gate` (36.8 GB commit free) and the Debug build: exit 0, 73
  steps, no compiler warning.

#### Merge of `m1/settings` (8a5768e, sixth batch)
- **The merge** (8a5768e) of `m1/settings` (481fc26) into `main` at 88d75ac: frost::settings, the typed settings
  registry on yyjson 0.13.0 (MIT, vcpkg, PRIVATE); the slice record below says what it holds. ADR 0021; the number is
  unchanged and no other branch uses it.
- **Five conflicts**, each resolved so that both sides' intent survives:
  - The root `CMakeLists.txt`: `main`'s pugixml and the slice's yyjson `find_package` calls under `NOT FROST_FUZZ`.
  - `src/CMakeLists.txt`: `settings` joins `storage` and `project` in the `NOT FROST_FUZZ` block (fuzz trees install
    no vcpkg ports). The `settings` rank (5) was already in `cmake/FrostLayers.cmake`.
  - `tests/CMakeLists.txt`: `tests/settings` comes in through `frost_add_test_directory`, after `storage`.
  - `vcpkg.json`: utf8proc, xxhash and yyjson, in name order, after `main`'s entries.
  - `tests/features/matrix.json`: row 59 (EditorConfig) takes the slice's `in-progress` with its acceptance test; row
    60 keeps `main`'s `in-progress` with `EncodingRoundTrip.FixturesByteExact`; row I1 merged on its own (the slice's
    `in-progress`).
- **The build after the merge commit:** `night.py build-gate` (34.7 GB commit free) and the Debug build: exit 0, 42
  steps (vcpkg installed yyjson 0.13.0), no compiler warning.

#### Merge of `plan/thin-path` (414155a, sixth batch)
- **The merge** (414155a) of `plan/thin-path` (6315d86) into `main` at 8a5768e: ADR 0029, accepted with the user's
  answers, the thin path to a first usable build (a minimal debugger in U1's M4; the deferred halves of M1-M4 in the
  new M15, M16 and M17), W1 and the feature-first phase in PLAN.md section 7, gates moved with their features in
  `budgets.json` (targets unchanged), featurecheck and frost-lint for M0..M17 with M0 closed, and the retagged to-do
  markers; the slice record below says more. The number is unchanged and no other branch uses it (`main`'s ADRs
  after 0010 are now 0011 to 0023, 0025 to 0027 and 0029 to 0034; 0024 and 0028 are not on `main`). The branch had
  merged `main` at dcfd9ae; `main` was 21 commits further.
- **Two conflicts**, each resolved so that both sides' intent survives:
  - `src/app/src/main.cpp`: `main`'s note from `m1/crash-diag` (crash reports record `restartedFrom`; logs and dumps
    live under the cache root) is kept, its `TODO(M1)` keeps only restarting frost, and the branch's `TODO(M16)` takes
    registering frost and the AppUserModelID.
  - `tests/features/matrix.json`: row 59 (EditorConfig) takes `main`'s status and acceptance test (`m1/settings`) and
    the plan's owner, M15. `featurecheck.py generate` then left the file unchanged, and `featurecheck.py check`
    reports no problem.
- **The to-do markers:** frost-lint on the merged tree (1697 files) finds no violation, so every marker the batch's
  slices added names an open milestone of M0..M17. From now on, slices tag debugger work M4 and work that ADR 0029
  moved M15, M16 or M17 (the branch's note).
- **Orchestrator decision on its question:** the debugger contents in ADR 0029 decision 12 follow Q4's own wording
  (line breakpoints, stepping, call stack, threads, variables, watches, Evaluate, stop on crash, MSVC programs
  through PDBs, Windows and Linux); settled, not asked again.
- **The build after the merge commit:** `night.py build-gate` (35.0 GB commit free) and the Debug build: exit 0, 256
  steps (the comment edits in shared headers rebuilt most targets), no compiler warning.

#### Verification (sixth batch, merged tree 358ffd3)
- Before the batch run: the Windows Debug build after each of the six merges (above).
- **The first run** of `tools\verify.ps1 -Quick -Jobs 8`, on 414155a (with this record uncommitted) through
  `run_hidden_nobox.py` (a hidden desktop; no window opened on it), after `night.py build-gate` (no lock, 35.0 GB
  commit free), 472.9 s, exit 1: `win debug 1884/1890 (5 skipped)`, `wsl debug 1782/1789 (6 skipped)`, with one
  failure on each OS, `tools.verify_support`, and `format FAILED (1 files)`; frost_lint, licensecheck and
  featurecheck passed. Both came from the `m1/verify-tooling` merge:
  - `TsanSelectionTest.test_selection_matches_the_cmake_deps_oracle` (module `sched`): `['sched', 'text'] != ['io',
    'sched', 'text']`. The oracle derives the selection from the real CMake graph, and on `main` `src/io` links
    frost::sched (the reactor and watchers, ADR 0020), which the slice's base did not, so a sched change must also
    run io's TSan tests.
  - clang-format wanted the `ProcessWatch` constructor that the merge rewrote in `tests/io/process_env.hpp` (the
    slice's member initializer) on one line: `io::ProcessId` there is shorter than `frost::io::ProcessId` was in
    the slice's `process_test.cpp`.
- **The fix** (358ffd3), forward and without weakening: `_TSAN_CLOSURE["sched"]` in `tools/verify_support.py` now
  includes io, and the hand-written table test's two sched rows expect it (the selection only grows; the oracle
  test is unchanged); `process_env.hpp` is formatted with the pinned clang-format. `tools.verify_support` then passed
  on Windows (hidden desktop).
- **The second run**, on 358ffd3 (with this record uncommitted), after `night.py build-gate` (no lock, 34.3 GB commit
  free), 412.4 s, exit 0. Windows ran its Debug leg (ctest `-j 8`) and the checks; WSL ran `tools/verify.sh` in the
  ext4 mirror (`~/frost-src-e235f3842261`):
  `Verified: win debug 1885/1890 (5 skipped), wsl debug 1783/1789 (6 skipped), wsl tsan-quick not-run (off by
  default), wsl tidy not-run (off by default), wsl licensecheck ok, format ok, frost_lint ok, licensecheck ok,
  featurecheck ok, tidy not-run (off by default)` (frost-lint 1697 files; licensecheck 39 packages on Windows, 35 on
  WSL). No test failed. The test steps took 139.1 s (Windows, parallel at `-j 8`; 265.5 s and 255.1 s serially in the
  last two batches with fewer tests) and 228.2 s (WSL, serial). Other agents' `-Quick` runs (`m1/save-manager` and
  `w2/clangd-diagnostics`, in their own worktrees) ran at the same time.
- **The skips are the last batch's:** on Windows the four `WatcherPerf` tests (outside optimised, unsanitised builds)
  and `PollingWatcher.DirectorySymlinksAreNotFollowed` (creating a directory symlink fails for this account); on WSL
  the four `WatcherPerf` tests, `OsError.ErrnoTextStaysEnglishUnderATranslatedLocale` (no translated locale) and
  `CrashpadReporter.PipeThatNeverAppearsTimesOutAndStopsTheHandler` (Windows-only). The FrostProcess long-path tests
  (`RunsFromPathLongerThanMaxPath`, `PlatformPluginPathBoundary`), which failed on `m1/diff-merge`'s old base, ran
  and passed, and so did the six MSBuild integration tests, now under the `frost_desktop` lock.
- **No test was lost in the six merges.** Against the fifth batch (win debug 1671, wsl debug 1570) the tree adds 219
  tests on each OS, which is what the slices added over their bases: `m1/syntax` 42 (1176 and 1090 at 681c749,
  against 1134 and 1048 at e9c3214), `m1/editor-model` 48 (904 and 817 at 0b4aac1, against 856 and 769 at 877893b),
  `m1/diff-merge` 93 (the 92 `mod.diff` tests and the `diff_merge` corpus replay), `m1/settings` 33 and
  `m1/verify-tooling` 3 (the `verify_support`, `frost_perf` and `verify_scripts` suites); `plan/thin-path` adds none.
- `-Quick` builds no ASan, TSan or fuzz tree. The fuzz trees now build frost::diff and frost::syntax as well, and
  register the `diff_merge` target; neither fuzz tree was built. The slices' sanitizer, fuzz, stress and `-Full` runs
  are in "Deferred to the hardening phase (ADR 0031)", with `-Full` of `main`.

### Next
- **W1, the work-ready build** (ADR 0032): BuildService (ADR 0035), the shell (ADR 0038), the editor view (ADR 0037),
  the build tool windows (ADR 0039) and, since the ninth batch, RunService with frost::ui_run (ADR 0040) are on `main`,
  none of them wired into the app yet. Since the tenth batch `main` also has `m1/shell-nav`'s composition (ADR 0042:
  AppServices owns the document stack, the hot-exit journal, sessions, the thread pool and the watcher; MainWindow
  owns a Workbench). `w1/workbench` (in flight, on 8ee7a1d with its own merges 591ad72 and 43908a5 of the two slices)
  wires the W1 pieces in, but duplicates part of that composition (open project, the document service, the save
  actions, the hot-exit prompt, the external-change notification); a dedicated unify slice reconciles the two after
  the tenth batch, and `w1/workbench` is not merged as it stands. From `w1/tool-windows`'
  hand-off: one BuildController and one BuildServiceBackend per main window; `registerActions`;
  `setModuleDefaults(buildShortcutBindings())`; a TrustPrompter on the main window; ISaveAllHandler from the editor
  host; `openFile`/`openLocation` to the editor; ConfigurationCombo and the BuildActions QActions on the toolbar;
  `requestFailed` to notifications. From `w1/run-service`'s: RunConsole into the Run tool window,
  `RunController::bindStartupCombo(MainToolbar::runConfigurations())`, `registerRunActions` with the Solution
  Explorer's selection for `run.setStartupProject`, RunService created with `RunController::callbacks()` and
  `makeRunBuilder(buildService)`, and `RunService::defaultStatePath()`. From `m1/editor-rhi`'s (orchestrator
  decision): a render self-test of the QRhi viewport on a hidden desktop, with the preview defaulting to raster if it
  fails, since the view-level QRhi path is unverified on screen. From `m1/editor-view`'s: the error list feeds
  `setLineMarkers`, and the views of one document share one SyntaxSession. W1 docks the Solution Explorer with
  `toolWindows().setContent("project", ...)` and the build output and problems windows with
  `setContent("run"/"problems", ...)`, registers `build.*` and `run.*` actions (which light up the toolbar slots and
  the Build/Run menus) and fills `mainToolbar().runConfigurations()`. Then opening a `.sln`/`.slnx` from the command
  line, File > Open and the recent list, then the rest of U1 in ADR 0029's order.
- **W2, clangd** (ADR 0036): the UI slice wires ClangdService into the app (start on project open with the Existing
  then the Solution providers; open, change, save and close from the editor's Document ChangeSets), squiggles from
  DiagnosticsStore, and a Problems window that merges build and live diagnostics; then completion and go-to-definition
  through `ClangdService::request()`. `w2/clangd-nav` (ADR 0041, on `main` since the ninth batch) has the models,
  frost::ui_lang and the MSBuild-evaluated compile-command provider; the wiring implements IEditorLanguageHost over
  EditorView and IWorkspaceDocuments over the open documents, docks the usages panel, and feeds
  `solutionCompileCommandsChain` with `frost::build::findMsBuild` and the live trust state.
- **`frost-console-host`** (orchestrator decision on `w1/run-service`'s first known bug): a tiny own console helper exe
  that starts the program directly with the exact command line, waits, prints "Press any key to continue" and keeps
  the exit code, replacing the external console's `cmd /c` wrapper, so cmd.exe no longer interprets `^ & | < >` and
  `%VAR%` in the user's arguments.
- **The shell's consumers** (ADR 0038): the editor view is on `main`; `w1/workbench` (or the unify slice) wraps
  `createEditorView` in the shell's IEditorFactory, maps EditorViewStatus to EditorStatus and connects the status
  signals; adapters bind IShellSettings and IKeymapSettings to the m1/settings registry (in-memory defaults until
  then). Find Action on ListPopup is on `main` since the tenth batch (`m1/shell-nav`). The shell's action ids are
  reserved (its merge section above).
- **`m1/shell-nav`'s hand-off** (ADR 0042): swap PlaceholderEditorFactory for the real editor factory under
  DocumentEditorFactory in AppServices; that factory, over `m1/editor-view`'s EditorView, implements the seam's
  `viewState`/`restoreViewState` and `IEditorFactory::canonicalPath`; `w1/tool-windows`' document bindings go through
  the DocumentRegistry; and the settings-file actions bind to `SettingsStore::prepareForEditing` once AppServices
  holds a SettingsStore (frost::settings itself is on `main` since the sixth batch; the hand-off's "when m1/settings
  lands" means that binding).
- **`m2/find-in-files`' hand-off** (ADR 0045): W1 (the unify slice) installs FindFeature in MainWindow and connects
  `openLocation` (to the editor), `selectedText` (from the editor view) and `documentEdited` (to `main`'s
  `Editor::follow`, so an open editor redraws after a replace). `openLocation` has to map the engine's UTF-8 byte
  columns to the editor's columns (the slice record's known bug). Then its TODO(M2)s: Replace in Files for closed
  files on a background lane with progress (it runs on the GUI thread now, accepted for the moment by the
  orchestrator), and the Directory scope through `m1/shell-nav`'s gitignore-aware scan (io `scanTree` with
  `.gitignore`, `.ignore` and the default excludes, ADR 0042). Later: Replace from the Find tool window, tabs for
  several searches, the last query, mask and scope persisted through m1/settings with history drop-downs, and Alt
  mnemonics for the toggles.
- **`m3/editor-insight`'s hand-off** (ADR 0047): the workbench (the W1 unify slice) creates one EditorInsightBinding
  per editor and calls `attach(clangdService)` after `openDocument`; it sends build results through
  `setBuildDiagnostics(buildService.diagnosticsForDocument(path))` from BuildService's `onDiagnostic` and
  `onDiagnosticsCleared`, puts InsightStatusIndicator in the status bar with `setView(activeEditor)`, connects
  `problemsViewRequested` to the Problems tool window, and routes the LanguageController host's `setUsageHighlights`
  through `toUsageHighlights` into `EditorView::setUsageHighlights`. The binding's first known bug makes the order
  binding: each edit goes to clangd (`changeDocument`) before the 300 ms token debounce fires. W1 can move its own
  marks (spelling, run-to-cursor, breakpoint tints) onto `setDecorations("<owner>", ...)`. `m1/editor-rhi`'s GPU
  backend has to draw the new display-list parts (decorations, the stripe, chrome and chromeText); until it does,
  only the raster backend shows the insight. (It draws `m5/git-core`'s change stripes since 25d83a8.)
- **`m2/cmake`'s hand-off** (ADR 0046): W1 wires CMakeToolWindow and CMakeTreeModel into the Solution Explorer and the
  ToolWindowManager for a folder with a CMakeLists.txt, and adds a BuildController adapter for CMakeService (its
  BuildState, BuildOutputKind lines and diagnostics mirror BuildService's; profiles are the configurations and
  targets the projects), and puts BuildDirectoryCompileCommandsProvider (with
  `CMakeService::activeBuildDirectory`) into clangd's provider chain for CMake folders.
- **`m5/git-core`'s hand-off** (ADR 0048): wire the git UI into the running workbench. One GitController over
  GitService per project (with the shell's BackgroundTaskManager and NotificationCenter), the Commit window in the
  Commit tool window (`tool_windows::kCommit`, whose focus already sets `CommitViewFocus`), the branch widget in the
  status bar, the git console, `registerGitActions` with GitActionTargets, `vcsFileColorProvider` on the Solution
  Explorer (`SolutionTreeModel::setFileColorProvider`), the editor tabs (`EditorTabs::setTitleColorProvider`) and
  `m1/shell-nav`'s File System view (on `main` since the tenth batch; ADR 0048's "the view does not exist yet" was
  true of the slice's base only), and one EditorChangeMarkers per EditorView. Then the M5 diff follow-ups, first an
  editable right (working-copy) side in the diff viewer (orchestrator decision: it stays read-only until then).
- **The SaveManager's consumers** (ADR 0028): one manager on the document thread; AutosaveController fed by input
  events, focus loss and a timer; the merge view driven by PendingMerge and `resolveExternalChange` (with the Q5
  labels above; changes on adjacent lines in both buffer and disk count as a conflict, the same rule as git); banners
  for `DiskState::OutOfDate` and `ReadOnlyReason::LongLine`; `restore()` after `findRecoverableJournals` on startup.
  `m1/shell-nav` brought the merge view, the banners, autosave and the restore prompt in the tenth batch; the editor
  host feeding the view's `setFileInfo`/`markSaved` is still `w1/workbench`'s (or the unify slice's). The long-line
  rule uses `kLongLineCapBytes` since the eighth batch (its long-line follow-up above).
- **The in-flight slices:** `w1/workbench` (the W1 wiring above), held for the unify slice that reconciles it with
  `m1/shell-nav`'s composition; the unify slice also takes up `m3/editor-insight`'s and `m2/cmake`'s wiring above.
  `m5/git-core` merged in the thirteenth batch, `m3/editor-insight` and `m2/cmake` in the twelfth, `m2/find-in-files`
  in the eleventh, `m1/shell-nav` in the tenth; `m1/editor-rhi`, `w1/run-service` and `w2/clangd-nav` in the ninth.
- **The frost::text_editor consumers** (ADR 0025): `m1/editor-view` (on `main`) binds keys to `commands::*`, calls
  `Editor::run`, supplies the Qt ITextShaper, sets `pageRows` from the viewport height, paints the EditorUpdate rows
  and implements IOutlineProvider over the syntax outline (SyntaxOutlineProvider). An index slice may add a
  semantic one.
- **The frost::syntax consumers** (ADR 0023): the editor view (on `main`) applies each ChangeSet to SyntaxSession,
  calls `poll()` from the parse-ready hook, takes highlights for the visible range and uses `outline()` for next and
  previous member; `enclosingRanges` for extend selection is still unused. Sharing one SyntaxSession among the views
  of a document is W1's.
- **The editor view, later** (ADR 0037): the QRhi backend is on `main` (ADR 0043, the ninth batch); an on-screen
  validation of its viewport when on-screen runs are allowed, after the hidden-desktop self-test above. Editor-only
  zoom (Ctrl+wheel), and in the hardening phase the B5 measurement, B5/B6 and B1/B2/B15 with QRhi on the user's
  5120x1392 work area, and the token-contrast thresholds.
- **The frost::settings consumers** (ADR 0021): `m1/shell-nav` (on `main`) has the settings-file actions; they open
  the path that `prepareForEditing()` returns once AppServices holds a SettingsStore (until then a missing file is
  created as `{}`); the composition root binds the keymap, appearance and SaveManager readers to
  SettingsStore snapshots, feeds TrustStore decisions into `setProjectTrusted`, and starts `follow()` on watches of
  `watchDirectories()` or forwards the project root watch's batches to `applyChanges()`.
- **ADR 0029's moves:** large-file mode and B15's F1 gate move to M15 (until then M1's large-file guard refuses files
  of 128 MB or more; `budgets.json`), and EditorConfig (row 59) is M15's; the rest of the 2026-11-01 entry's Next
  stands with that re-tagging.

### Deferred to the hardening phase (ADR 0031)
Kept here until U1; the hardening phase works through it (ADR 0031, Consequences). Newest first; the items from
`m1/crash-diag` down are carried forward from the 2026-11-01 entry.
- **From the thirteenth batch's merge** (the integrator):
  - A review of the merge resolutions (the independent review that ADR 0031 moves to the hardening phase): the theme
    registry's key order and the two recomputed pins, `display_list.hpp`, `editor_view.hpp`'s API and signals, the
    click order in `editor_view_input.cpp`, the CMake lists and the label check's "git" rule.
  - A review of the follow-up 25d83a8 (the QRhi change stripes and their test).
  - A pixel comparison of the change stripes between the raster and the QRhi backends
    (`DrawsTheChangeStripesAsSolidQuads` checks the quads; `RendersTheDisplayListWhereTheRasterBackendDoes` has no
    stripes in its list).
- **From `m5/git-core`** (ADR 0048), as its hand-off lists them:
  - ASan, TSan and UBSan builds of frost::vcs and frost::ui_vcs. GitRunner's pipe threads and GitService's two
    serial queues and snapshot mutex are the TSan targets.
  - Fuzzing the porcelain v2 parser, `checkoutBlockers` and `gitFailure`'s stderr classification.
  - Stress and differential runs of the side-by-side diff against `git diff --histogram` beyond the six fixtures.
    ADR 0019 Q3 (which git release defines the newer histogram dialect) stays open (orchestrator decision), and the
    test's documented allowance (ADR 0019 D6) is unchanged.
  - Perf and budget gates: the process-start cost per git call on Windows, the 300 ms marker debounce and the refresh
    debounce (300 ms, at most 2 s late) are unmeasured.
  - Screenshot goldens for the Commit window, the DiffViewer, the gutter stripes, the branch widget and the git
    console; verify `-Full`; clang-tidy; the independent review the core rules call for.
  - Feature follow-up (orchestrator decision): an editable right (working-copy) side in the diff viewer.
  - Feature follow-ups recorded in ADR 0048: `frost-askpass` (credential prompts inside the IDE), commit signing, a
    persistent `cat-file --batch`, partial (hunk) commits and changelists, stash and shelve, LFS UI, running the
    change-marker diff off the GUI thread for very large files, and the File System view's colours (seam only). The
    QRhi drawing of the stripes, also listed there, was done at the merge (25d83a8).
  - Wiring the git widgets and actions into the running workbench (ADR 0048, Deferred; this entry's Next).
- **From the twelfth batch's merges** (the integrator):
  - A review of the merge resolutions (the independent review that ADR 0031 moves to the hardening phase):
    `editor_view.hpp`'s note and signals and `src/ui/editor/CMakeLists.txt`'s sources (the insight beside the QRhi
    backend); `src/build/CMakeLists.txt`'s sources, DEPS and TODO(M4), and the placement of
    `BuildDirectoryCompileCommandsProvider::locate()` in `compile_commands.cpp`; the `tests/ui` and `tests/build`
    CMake lists.
  - A review of the follow-ups 63aefbc (the two DisplayText fields in `editor_rhi_test.cpp`) and 96adc58 (the presets
    fixture's `CMakeUserPresets.json` and its `.gitignore` exception), and of the label check's new "cmake" and
    "msvc" rules (bcc3f32).
  - A pixel comparison of the insight parts between the raster and the QRhi backends once the QRhi backend draws them
    (`RhiGlyphPainter.RendersTheDisplayListWhereTheRasterBackendDoes` covers text runs and the gutter only).
- **From `m2/cmake`** (ADR 0046), as its hand-off lists them:
  - Sanitizer builds (ASan, TSan, UBSan) for the new project, build and ui_cmake code.
  - Fuzz targets for the presets reader, the File API reader and the GNU/CMake output parsers.
  - Stress, long differential and perf/budget runs (for example large File API replies, many reconfigures, watcher
    churn).
  - Screenshot goldens for CMakeToolWindow and the CMake tree; `-Full`.
  - Malicious-repository and trust-abuse tests (planted toolchain files, symlinked or junctioned build folders that
    leave the project, very large or deeply nested presets).
  - Real end-to-end runs with a Visual Studio generator and with cl.exe (only Ninja with clang-cl or clang is tested
    for real).
  - Icons in the CMake tree and polish of the tool window.
  - Wiring CMakeToolWindow, CMakeTreeModel and the CMake service into the W1 workbench (Solution Explorer,
    ToolWindowManager, Build menu and a BuildController adapter) on `main` (Next).
  - The cmake/msvc tag rules in the label check, which the slice left out to avoid a merge conflict: added in the
    merge bcc3f32 (the orchestrator's decision), so nothing of it is left.
  - Independent review of the build and project code (moved to the hardening phase by ADR 0031).
- **From `m3/editor-insight`** (ADR 0047), as its hand-off lists them:
  - Sanitizer builds (ASan, TSan, UBSan) for the new lang, editor and ui_lang code.
  - Fuzz targets for `decodeSemanticTokens`, `applySemanticTokensEdits`, `parseSemanticTokensResult` and
    `decodeInactiveRegions`.
  - Perf work and budgets: range mapping costs O(ranges) per edit plus O(ranges x edits) when tokens from an older
    version arrive; `diagnostics()` and `insightSummary()` are recomputed several times per paint (including the
    build/live duplicate check).
  - Screenshot goldens of squiggles, the error stripe, the inspection widget, the spinner and the balloon (checked
    only through the display list).
  - Contrast thresholds for the `Semantic.*` colours and the new marker and stripe colours (token colours are not
    policed yet, as with `Syntax.*`).
  - Handling `workspace/semanticTokens/refresh` (refreshSupport is announced as false).
  - A finer analysing state from clangd's fileStatus (today it is based on the diagnostics' text version).
  - Sharing tokens between two views of the same document (each view has its own binding).
  - An end-to-end test of `EditorInsightBinding::attach()` against a real ClangdService (covered separately by the
    lang e2e test and the scripted-server binding test).
  - Translation (`tr()`) of the new English strings: the balloon, tooltips and status text.
  - Independent review of the lang and editor changes (moved to the hardening phase by ADR 0031).
- **From the eleventh batch's merges** (the integrator):
  - A review of the merge resolutions (the independent review that ADR 0031 moves to the hardening phase): the folded
    frost::search (`src/search/CMakeLists.txt`'s sources, DEPS and rank 7; one `search_tests` in
    `tests/search/CMakeLists.txt`), `add_subdirectory(search)` moved inside the fuzz guard, and the CMake header notes.
  - A review of the follow-ups 3b0025f (the TinySolution counts after `w1/run-service`'s fixture change, and the
    eight count lines of `keymap-reachability.txt`) and 4ecb9ab (clang-format of the slice's ten files and the octal
    form of one test literal).
  - `FileWatcher.NewDirectoryAndItsFilesAreSeen` (io) is timing-sensitive under load in WSL (orchestrator decision on
    `m2/find-in-files`' first run, where it failed once; it passed alone three times and the full rerun was green):
    stress runs of it under load, then a wait that does not depend on timing.
- **From `m2/find-in-files`** (ADR 0045), as its hand-off lists them:
  - Sanitizers (ASan/TSan) and the `-Full` legs (ADR 0031).
  - Fuzzing `FileMask::parse` and `globMatch`.
  - Stress tests: editing documents while a search runs, rapid search restarts and cancels, many large files.
  - A perf gate for search throughput on the R2a/R2b corpora; budget numbers for search latency.
  - Screenshot goldens for the Find popup and the Find tool window.
  - Independent review of `SaveManager::rewriteClosedFile` and `replaceInFiles` (data safety), moved to the hardening
    phase.
  - TODO(M2): run Replace in Files for closed files on a background lane with progress (it runs on the GUI thread
    now).
  - TODO(M2): use `m1/shell-nav`'s gitignore-aware scan for the Directory scope.
  - W1 wiring: install FindFeature in MainWindow and connect `openLocation` (to the editor), `selectedText` (from the
    editor view) and `documentEdited` (to `main`'s `Editor::follow`).
  - Replace from the Find tool window, and tabs for several searches in it.
  - Persisting the last query, mask and scope through m1/settings; query and mask history drop-downs; Alt mnemonics
    for the Cc/W/.* toggles.
  - Plural forms in status and summary texts (they read "1 files").
  - A trigram index or fuzzy matching (TODO(M13)).
- **From the tenth batch's merges** (the integrator):
  - A review of the merge resolutions (the independent review that ADR 0031 moves to the hardening phase):
    `src/app/src/main.cpp` (the persistent services and the command line's project handling inside `main`'s
    diagnostics flow), `src/app/CMakeLists.txt`'s DEPS, `add_subdirectory(search)` outside the fuzz guard (inside it
    since the eleventh batch, whose review item covers that), and the matrix rows that keep `main`'s milestones.
  - A review of the long-line option follow-up (cfbd46e; one identifier in `tests/ui/workbench/workbench_test.cpp`).
- **From `m1/shell-nav`** (ADR 0042), as its hand-off lists them:
  - Feature-first (ADR 0031) hardening: independent review (this touches the core-adjacent io `canonicalPath` and
    `tree_scan`), sanitizers, fuzzing of `parseLocationQuery` and the session JSON reader, stress and mutation runs,
    `verify -Full`.
  - Perf and budget gates: Go to File and Find Action ranking latency on R2/R3-sized trees, the File System view
    model's rebuild cost on large trees, and the hot-exit scan's start-up cost after the first frame (B1).
  - Screenshot goldens for the popups, banners, merge view and File System view.
  - On-screen (non-offscreen) runs of mouse back/forward, focus-loss autosave and real window deactivation.
  - A real-disk end-to-end of watcher-driven external changes reaching the merge view (the tests use MemFs batches;
    the real watcher is only checked for start and stop).
  - Linux `canonicalPath` is lexical only (no symlink or case resolution); a realpath-based version and its test.
  - Watcher exclusions for `.git/` and build folders (they are watched now; batches under `.git/` are ignored for
    rescans).
  - Session writes on a timer or after changes (sessions are saved on project close and window teardown only, so a
    crash loses the session changes since then).
  - Untitled-buffer tabs after a hot-exit restore (only documents with paths are reopened).
  - Settings-file creation through `SettingsStore::prepareForEditing` (AppServices has no SettingsStore yet; a
    missing file is created as `{}` and migrated on load).
  - Translation catalogues for the new strings (they go through `qtr`/`tr` already).
- **From the ninth batch's merges** (the integrator):
  - A review of the merge resolutions: the CMake header notes and the guarded `add_subdirectory` calls in
    `src/ui/CMakeLists.txt` (ui_run on `TARGET frost::build`, ui_lang on `TARGET frost_lang`), and the two new
    functions side by side in `src/project/src/vcxproj_reader.cpp` (the independent review that ADR 0031 moves to the
    hardening phase).
  - A review of the keymap-golden regeneration in 29869f9 (the eight count lines of `keymap-reachability.txt`; its
    merge section above).
- **From `w2/clangd-nav`** (ADR 0041), as its hand-off lists them:
  - Sanitizers (ASan/TSan/UBSan), fuzzing (the snippet parser, the MSBuild evaluation JSON, the `-pp` import parser),
    stress, mutation and perf/budget gates, screenshot goldens and `verify -Full` for the new code.
  - Independent review of the frost::lang changes (moved to the hardening phase by ADR 0031).
  - Workbench wiring: IEditorLanguageHost over EditorView, IWorkspaceDocuments over the open documents, docking the
    find-usages panel, and passing `frost::build::findMsBuild` plus the live trust state into
    `solutionCompileCommandsChain` (`TODO(M2)`).
  - MSBuild evaluation of several projects in parallel (today one at a time).
  - Environment variables in the evaluation cache key (only the imported files' size and mtime are compared), and
    `Directory.Build.props` files created after the first evaluation.
  - clangd tweaks that need `workspace/executeCommand` and server-initiated `applyEdit` (only code actions that carry
    their own edit are offered).
  - Dedicated atlas icons for symbol and completion kinds (letter badges are used for now).
  - Highlighting the matched characters in the lookup rows; Rider's persistent toggle for highlight usages.
  - Full snippet template mode: tab stops are followed by shifting them with the document size change, which assumes
    edits happen inside the current placeholder.
- **From `m1/editor-rhi`** (ADR 0043), as its hand-off lists them:
  - Sanitizers, fuzzing, stress runs and independent review (ADR 0031 hardening phase).
  - B5/B6 measurements on screen, a PresentMon present-mode check, swap-chain frame latency, a quiet-desktop control.
  - B1/B2/B15 measurement of the lazy QRhi attach (which cost of the window-level RHI switch lands on B2/B15), and
    warming D3D11 on a worker thread.
  - On-screen validation of the QRhi viewport in a real shown window (the first QRhi viewport switches the top-level
    window to RHI composition; a possible one-time flicker is untested), and multi-monitor and mixed-DPI moves on real
    hardware.
  - Screenshot goldens for the QRhi backend.
  - An atlas eviction policy (a full 4096-texel atlas is cleared and refilled); glyph gamma and LCD subpixel AA.
  - Precompiled shaders (qsb); today the D3D11 backend compiles the HLSL at pipeline creation.
  - Re-evaluating auto when the session changes at run time (an RDP connect or disconnect while running), and adapter
    changes on multi-GPU systems.
  - A Linux QRhi leg (Vulkan/GL shaders; ADR 0007 decision 8); Linux uses raster and the pixel test skips on the Null
    backend.
  - A real device-lost recovery test on a GPU (only the detection path exists; the tests use the forced failure hook).
- **From `w1/run-service`** (ADR 0040), as its hand-off lists them:
  - Sanitizer builds (ASan, TSan, UBSan) of RunService, RunSession and RunController threading.
  - Fuzz targets for the `-getProperty` JSON parsing, `splitWindowsArguments`, macro expansion and
    `parseConfigurationProperties`.
  - Stress or long runs: many reruns or Stops in a row, Stop racing the program's exit, large or fast output into the
    Run console.
  - Perf or budget gates: the MSBuild evaluation (about 1 s) on the first run, RunConsole appending large output,
    reading the whole exe to find its PE subsystem.
  - Screenshot goldens of the RunConsole; `verify -Full`; the independent review of the io (`process_win`
    `newConsole`/`rawArguments`) and build changes.
  - A real launch with `newConsole=true` is never tested, on purpose, so no window opens; only its ProcessSpec and the
    cmd tail (with pipes) are tested.
  - Wiring into the app: the Run tool window, `MainToolbar::runConfigurations` and the Solution Explorer context menu
    are not wired into `src/app`, because `m1/shell-frame` and `w1/tool-windows` were not in the slice's base (both are
    on `main` now). `RunController::bindStartupCombo(QComboBox*)` and `registerRunActions` are ready for that merge.
  - One console tab per run (`TODO(M4)`); a PTY, colours and carriage-return overwriting in the Run console (the
    terminal is M5).
  - Run configurations beyond the startup project, CMake targets (M2/M3), the debugger (M4).
- **From the eighth batch's merges** (the integrator):
  - A review of the long-line follow-up (4a9954b), document code: the byte rule's character bounds and its line walk;
    and a measurement of that walk at load on a text near 128 MiB whose longest line has between a quarter of the cap
    and the cap in characters (B5 and the load path).
  - `StallHooks.ASlowSlotIsOneStallAndOneReport` (`tests/app`): `m1/crash-diag`'s known timing flake (its slice
    record), seen once more under the full parallel verify load in `w1/tool-windows`' own run, where it passed alone
    and on the re-run. It passed in this batch's run.
- **From `w1/tool-windows`** (ADR 0039), as its hand-off lists them:
  - Sanitizers (ASan/UBSan/TSan) over `ui_toolwindows_tests`, especially TSan on the BuildController relay.
  - Fuzzing, stress runs, mutation checks, perf/budget gates, screenshot goldens, `verify -Full`.
  - Independent review of the slice (feature-first phase, ADR 0031).
  - Capping the output pane's own line count (the controller's replay is capped at 200 000 lines, but the
    QPlainTextEdit is not).
  - Problems grouped by file (optional in scope).
  - Show All Files in the Solution Explorer (`TODO(M2)` in `solution_tree_model.hpp`).
  - Highlighting the matched characters during speed search.
  - A real `explorer.exe /select` and `xdg-open` launch check (only the spec and a scripted launch are tested).
  - On-screen interaction tests (focus-out ending speed search, the context-menu popup, the window-modal trust dialog
    over a real main window).
  - Tests with an installed FrostStyle checking the actual icons and tint colours (tests run without a style, so icons
    are null and tints use fallbacks).
- **From `m1/editor-view`** (ADR 0037), as its hand-off lists them:
  - Sanitizer builds (ASan/TSan/UBSan), fuzz targets and runs, stress or differential runs, mutation checks, `verify
    -Full`: not run, as the feature-first phase requires.
  - Perf and budget gates: measuring the InputToPaint marker against B5 (the hook is in place, nothing feeds ETW or the
    budget yet); measuring `kLongLineCapBytes` against B5; the glyph-cache size.
  - Editor screenshot goldens and pixel checks (tests read the display list only).
  - Contrast thresholds for the `Syntax.*` token colours (only `Editor.foreground` on `Editor.background` is in the
    contrast policy; `TODO(M1)` in `theme_registry.hpp`).
  - The QRhi glyph-atlas renderer behind IEditorRenderer (raster only at the time; `m1/editor-rhi` brought it in the
    ninth batch, and its own deferred items are under `m1/editor-rhi` above).
  - EditorSettingsBinding: reading `.editorconfig` off the GUI thread, and the race where a settings listener on
    another thread runs while the binding is being destroyed.
  - IME with several carets (only the primary caret composes), and the IME replacementStart/Length attributes.
  - Paste with several carets does not split the clipboard text per caret; drag auto-scroll has no timer (it only
    scrolls when the mouse moves).
  - Caret column against glyphs for ZWJ emoji sequences and fallback fonts whose glyphs are wider than the shaper's
    cells.
  - `tr()` wrapping of the find bar, Go to Line and action names (`TODO(M1)`: it waited for `m1/shell-frame`'s
    `tr.hpp`, which is on `main` now).
  - Several views sharing one SyntaxSession per document (the W1 integration slice).
  - Independent review of the text/editor model changes (moved to the hardening phase by ADR 0031).
- **From the seventh batch's merges** (the integrator):
  - Find why the Windows Debug tree held a bad object in this batch (its Verification): 47 tests on
    ScriptedProcessLauncher crashed with 0xc0000005 until the objects compiled since the first merge were rebuilt with
    `SCCACHE_RECACHE=1`, with no source change. Suspects: the sccache cache shared by every worktree and agent
    (`E:\sdk\sccache-cache`), or a stale incremental object.
  - A review of the merge resolutions: `src/app/src/main.cpp` (`main`'s diagnostics flow around the shell's start-up),
    `src/io/src/process_posix.cpp` (the slice's helpers on `main`'s `detail::openPidfd`; built and run only in the WSL
    leg) and `frost_add_test`'s tag handling (8ee7a1d).
  - A configure-time test that `frost_add_test` refuses a first label that is not a kind and a malformed tag
    (`tools.verify_support` checks only the labels a good tree ends up with).
  - PLAN.md section 3.2's layout for `src/document` (it still lists SaveManager under `src/text`; ADR 0028 decision
    1).
- **From `m1/save-manager`** (ADR 0028), as its hand-off lists them:
  - Sanitizer builds (ASan/UBSan/TSan) and `verify -Full` for frost::document and the new io code.
  - Fuzzing the journal-label parser (`decodeJournalLabels`) and `parseAtomicTempName`.
  - Full fault injection beyond MemFs Write/AtomicRename faults and the single kill -9 test (crash at every step of
    ReplaceFileW / rename / in-place rewrite, SQLite VFS faults during journal puts).
  - Stress and long differential runs (many documents, watcher storms against SaveManager, repeated kill loops).
  - A backup copy before the in-place rewrite of hard-linked files (a crash mid-rewrite can tear the file; the journal
    still holds the buffer).
  - Evaluating REPLACEFILE_IGNORE_ACL_ERRORS for ReplaceFileW (currently flags 0, strict ACL merge).
  - Moving the encode, write and journal puts of `save()` to a background lane (the `TODO(M1)` in `save_manager.hpp`);
    saves currently block the owner thread.
  - Case-insensitive document-key normaliser for Windows paths (storage's `TODO(M2)`).
  - Saving through a dangling symlink (currently fails with NotFound instead of creating the target).
  - Perf and budget gates for save, journal and restore (B20/B21) and large-file saves.
  - Independent review of the io/storage-touching code (moved to hardening by ADR 0031).
  - UI wiring: merge view, frame-deactivation and idle hooks in the shell, out-of-date and read-only banners.
- **From `w2/clangd-diagnostics`** (ADR 0036), as its hand-off lists them:
  - Fuzzing FrameDecoder and `parseJson` (and the publishDiagnostics decoder).
  - Sanitizer runs (ASan/UBSan/TSan) of the JSON-RPC connection, Deadline and the ClangdService supervisor.
  - Stress tests: restart loops, crash during initialize or shutdown, cancellation storms, many open documents, large
    didChange batches.
  - Perf gates: keystroke-to-didChange latency, publishDiagnostics mapping cost, B24/B26 clangd memory and index
    budgets.
  - ResourceGovernor-driven clangd `-j` sizing by free commit, and a restart after the first full index (ADR 0008).
  - Delaying or dropping Composition-origin ChangeSets (IME preedit) before didChange.
  - Synthesized flags beyond the ClCompile ItemDefinitionGroup: per-file item metadata, imported `.props` sheets,
    AdditionalOptions, PCH (PrecompiledHeader/ForcedInclude of the pch), TreatWChar_tAsBuiltInType, non-configuration
    Conditions (all need MSBuild evaluation, M4).
  - Wiring GeneratorCompileCommandsProvider to a user configuration (`TODO(M4)`).
  - Re-anchoring stale diagnostics to newer text versions in the editor; the Problems window and editor squiggles
    (UI).
  - Independent review of `src/lang` and the frost::project reader change (moved to hardening by ADR 0031).
  - clang-tidy on the new files (verify reports tidy not-run).
  - Goldens for the synthesized `compile_commands.json`.
  - Settings-driven clangd options (extra args, log level) and a workspace/configuration schema.
- **From `m1/shell-frame`** (ADR 0038), as its hand-off lists them:
  - Sanitizer builds (ASan/TSan) of `ui_shell_tests`, including TSan over BackgroundTask and
    `NotificationCenter::post`.
  - Fuzzing, stress and mutation runs; no review agents (ADR 0031).
  - Perf and budget gates: B1 menu/shortcut latency and shell start-up time on screen.
  - Screenshot goldens of the shell, and pseudo-localization goldens.
  - `verify -Full`.
  - On-screen tests with real native key delivery (all shell tests send synthetic QKeyEvents offscreen).
  - Telling apart tabs of files that share a name (path suffix in the tab title).
  - Status-bar encoding and line-separator popups (Reload in / Convert to, ADR 0018); the widgets show values only.
  - Frameless title bar, Windows snap layouts and a merged menu/toolbar row like Rider's.
  - Drag docking, floating and undocked tool windows, split editors, more than one window per side.
  - m1/settings adapters for IShellSettings and IKeymapSettings (in-memory defaults for now).
  - Real translation catalogues (only the ITranslator seam and pseudo-localization exist).
  - Find Action popup: `m1/shell-nav`'s job per `find_action.hpp`; the popup framework it should reuse is in place.
  - Keyboard focus cycling through the toolbar and status bar beyond focusing their first widget.
  - Find Action usage counts and the Keymap settings page.
- **From `w1/build-service`** (ADR 0035), as its hand-off lists them:
  - Sanitizers (ASan/UBSan/TSan), fuzzing, stress, mutation, perf gates, screenshot goldens and verify -Full were not
    run (feature-first phase, ADR 0031).
  - A real MSBuild test where a post-build step starts a detached process and that process outlives the build. Only
    covered by the scripted launcher and by the real `io_test_child` container tests.
  - A real MSBuild test of the cancel-versus-exit race (covered by the scripted launcher only).
  - Progress reports finished projects only; 'project started' events and exact per-project progress wait for
    FrostIDE.MSBuildLogger (`TODO(M4)`).
  - Document-path matching ignores ASCII case only on Windows; non-ASCII case folding is not done.
  - Concurrency hardening of BuildService (cancel during the window where MSBuild is being launched, destruction while
    a Save-All completion is in flight, many quick build/cancel cycles) has no tests yet.
  - Linux leg: `containedProcesses` depends on `/proc`; other POSIX systems return Unsupported (macOS stays
    unsupported).
  - The output grace (1 s) and the infrastructure image list are fixed; no setting for them yet.
- **From the sixth batch's merges** (the integrator):
  - Exclude `third_party/` (the vendored tree-sitter and grammar sources) from the clang-tidy step, as the format step
    does (`_EXCLUDED` in `tools/verify_support.py`), before `-Tidy` goes back on.
  - A review of the merge resolutions: the merged `tools/verify.ps1` and `tools/verify.sh` (the symbolize step inside
    the restructured flow), the `ProcessWatch` constructors in `tests/io/process_env.hpp`, and the label cuts (the
    labels came back as tags in the seventh batch, 8ee7a1d).
- **From `plan/thin-path`** (ADR 0029), as its hand-off lists them:
  - No independent review of the plan changes, and no `verify -Full` run.
  - The U1 scenario's debug steps were checked against the corpus source files on disk (`not.cpp`, `winmain.cpp`)
    but never run; spike S10 in M4 checks lldb-dap on cl.exe-built Notepad++.
  - Other ADRs from `main` still use the old slice name `m1/large-file` in ordinary text (ADR 0018's section headings,
    the `encoding_detection.hpp` and `text_file.hpp` comments); only the to-do markers were retagged.
- **From `m1/settings`** (ADR 0021), as its hand-off lists them:
  - Fuzzing `SettingsDocument::parse` and the span scanner, and the EditorConfig parser and glob matcher.
  - Sanitizer runs (ASan, UBSan, TSan) of `settings_unit_tests`.
  - A stress test for concurrent reloads and writes: two reloads of one file can publish out of order, and two
    concurrent `set()` calls on one file can lose an update (`editFile` reads, edits and writes without a per-file
    lock).
  - A bound on backtracking in the EditorConfig glob matcher (nested `*` and `**` can be slow on adversarial patterns;
    only the recursion depth is capped, at 64).
  - Case-insensitive path comparison on Windows in `scopeOf()` and the watcher path rules (paths are compared after
    `normalizePath` only).
  - An integration test against the real native file watcher (only MemFsWatcher is covered).
  - Removing the only member of an object drops any comments inside it.
  - Performance or budget checks for snapshot rebuilds (republishing is O(keys x 3) per change).
  - The Settings dialog UI (M15) and wiring the three actions into the shell (`m1/shell-nav`).
  - Composition-root adapters that feed `keymap.*`, `ui.*` and `save.*`/`localHistory.*` into frost::input, the ui
    model and SaveManager (settings may not depend on them).
  - Importers from VS Code, Rider and Visual Studio settings (the `TODO(M11)` in `src/settings/CMakeLists.txt`).
- **From `m1/diff-merge`** (ADR 0019), as its hand-off lists them:
  - Recheck issue 2: exact new-dialect git pins (pin the measured git-fewer cases instead of bounding at twice the
    measured rate). The half-done WIP pins were reverted to b4e652f's state and `tests/diff/git_new_dialect_pins.hpp`
    removed.
  - Perf re-measurement after the partner path and histogram reuse: `DiffPerf.WorkCapSweep`, `WorkUnitCost`,
    `Pathological` (P1-P7), `CapScale` at full scale, the EvenlySpaced timings and `PeakMemory` (the run cache adds
    12 B per B line and exact counts 3 B per id). Not re-timed in the feature-first phase; ADR 0019 says so.
  - Sanitizer (ASan, UBSan, TSan) runs, fuzz runs beyond the corpus replay, `diff_stress_tests`, long git
    differentials, mutation checks and `verify -Full`.
  - Tail-drop narrowing for regions that are a prefix of the indexed one (the reverse-peel pattern still rebuilds the
    index).
  - The O(D^2) walk that remains for very dense evenly spaced edits (every other line still degrades).
  - Finer degradation when the cap strikes while interning (currently one whole-file hunk or conflict).
  - Release-build timing of the `DefaultCap.*` inputs against B21's 50 ms (work units are build-independent; times
    were not taken).
  - Q1 and Q3 of ADR 0019 (a pinned classic-dialect git oracle in `E:\sdk`; which git defines M5's "matches git diff
    --histogram"), deferred to M5 and the hardening phase by the orchestrator.
- **From `m1/editor-model`** (ADR 0025), as its hand-off lists them:
  - Sanitizer (ASan, UBSan, TSan) runs, fuzz targets and stress or differential tests for the commands and
    SearchPattern.
  - A QTextBoundaryFinder cross-check of the grapheme boundaries and Unicode's GraphemeBreakTest.txt conformance run
    (the `TODO(M1)` in `unicode.hpp`).
  - B5 timing and perf gates for the commands, search and replace all on large files; no `-Full` run, goldens or
    clang-tidy.
  - Regex search on long lines and multi-line patterns without copying: Lines mode copies each line, Whole mode
    copies the whole text on every call.
  - Home and End by display row under soft wrap (they go by buffer line now).
  - Multi-caret and column-mode creation commands (M15, out of the slice's scope).
  - Smart keys beyond the basic table: language-aware auto-indent, outdenting a closing brace while typing, and
    remembering which closers were auto-inserted, for typing over them.
  - Feature-matrix rows 39, 44, 45, 85, 94 and I6 still have no acceptance test or status update from this slice.
- **From `m1/syntax`** (ADR 0023), as its hand-off lists them:
  - Sanitizer builds (ASan, UBSan, TSan), fuzzing of the TSInput and edit mapping and of the queries, stress and
    differential runs, perf and budget gates (B5: the 2 ms incremental target is not measured), goldens and `-Full`.
  - A counting allocator with a syntax memory cap (`ts_set_allocator`) and a `syntaxMemory` stat.
  - Releasing old trees off the owner thread (the `TODO(M1)` in `tree_state.hpp`).
  - Narrowing the `-Weverything` suppression around the tree-sitter runtime to the warnings it actually emits.
  - Compile-time and binary-size measurements of the grammars in ADR 0023.
  - Fetching and pinning `.tar.gz` vendor archives in `asset_fetch.py` (vendor locks are `--verify` only; its
    `TODO(M1)`).
  - Fold ranges and the Structure-view model (M15, ADR 0029).
  - The Markdown inline grammar and language injection for fenced code (the `TODO(M4)` in `markdown/highlights.scm`).
  - Rows for the feature matrix, if syntax needs its own.
- **From `m1/verify-tooling`** (ADR 0027), as its hand-off lists them:
  - clang-tidy in verify on by default (`-Tidy` is fully wired but off); after the merge, a `tidy --all` run on both
    OSes. The TSan quick leg on by default (`-TsanQuick` / `--tsan-quick` is wired but off); its first run in a fresh
    mirror builds the whole TSan tree. Both go back on when the hardening phase starts (orchestrator decision).
  - The root cause of the 0xc0000142 start failures: not reproduced. The hidden desktop's heap is the normal 20480 KB;
    running out of system commit memory is a candidate (chrome.exe failed with 0xC000012D and 0xC0000142 on
    2026-10-31). Failures can no longer raise boxes, but a recurrence would still fail tests.
  - A soak of parallel ctest at high `-j` (8 and 24) on the merged `main`; only `-j 4` (a probe) and `-j 6` were run
    in the slice. (This batch's `-Quick` ran `-j 8` once; Verification.)
  - Parallel ctest in `verify.sh` (the WSL leg stays serial).
  - Narrowing or lifting the `frost_desktop` lock: the 124 tests behind it were the critical path at `-j 6` (22.6 s to
    52.9 s).
  - Schedule tuning: FrostRuntimeDlls takes `PROCESSORS 4` of 6 slots for about 20 s, which delays the start of the
    locked chain; the perf suites also run alone in Debug, where nothing is asserted.
  - Speeding up or splitting `tools.frost_perf` (21-40 s, the slowest single test) and `tools.verify_support`
    (12-25 s); they add about 35-60 s of serial time to the WSL leg.
  - B28's "after" measurement with `perf.ps1` inside a `night.py` measure lock, and the `budgets.json` B28 method text
    for `-Base HEAD` (needs the user's approval; not changed in this phase).
  - Sanitizer builds, fuzz runs, stress runs and `verify -Full` were not run.
- **From `m1/crash-diag`** (ADR 0022), as its hand-off lists them:
  - `verify -Full` with its Release, ASan and fuzz configurations and the new symbolize step, which has never run
    in a gate.
  - Sanitizer builds of frost::diag.
  - `diag_stress_tests` (the sampler under heap and loader churn, the watchdog's park and wake rounds).
  - Fuzz targets for the freeze-report writer, the minidump reader and `tools/symbolize.py`'s parsers.
  - Property tests of `planPrune` at scale.
  - ADR 0022's measurements: the handler start p50, B1 before and after (with `night.py measure`), the self-tests'
    wall times in Release, and B19 memory.
  - An independent review of the security-relevant code: the pipe DACL patch, the pruner's link safety, fatal-path
    re-entrancy and `ProcessSpec::posixInheritedFds`. With it, a review of the integrator's two fixes at the merge:
    4d42a50 (`LinkingFs`) and 79512d6 (`frost_app.dll` may delay-load ws2_32.dll and nothing else).
  - Adopt `m1/storage`'s cache-root resolver in `frost/diag/paths.hpp` (its `TODO(M1)`); `m1/storage` is on
    `main`.
  - Resolve the io `TODO(M1)`s that log the child's executable, working directory and arguments, now that
    frost::log exists.
  - Add the crash handler's pipe to the M2 listener-enumeration test (row I9) and to PLAN.md 5.2.
  - WER module registration or `WerAddExcludedApplication` for `__fastfail` crashes (permanent HKCU writes; not
    done).
- **From `w1/build-msbuild`** (ADR 0034), as its hand-off lists them:
  - Sanitizer runs of `build_unit_tests` (BuildSession's threads and cancel races).
  - Fuzzing `parseDiagnosticLine` and the JSON reader.
  - Large-output and stress tests: hundreds of MB of output, many builds, start and cancel loops.
  - Measure the per-build PDB server cost and the ending of stragglers on large solutions (ADR 0034's
    `TODO(M4)`), and confirm that `_MSPDBSRV_ENDPOINT_` isolates a build from a concurrent Visual Studio build.
  - GNU-format diagnostics for a future CMake driver; localized category words (I12, M4).
  - A test that no process (mspdbsrv included) outlives a normal, uncancelled build.
  - Discovery through the VS Setup COM API with caching; an x86 and arm64 MSBuild fallback.
  - A real end-to-end build with the ClangCL toolset.
  - Async pipes on the frost::io reactor instead of two blocking reader threads per build (the `TODO(M1)` in
    `build_session.hpp`).
- **From `w1/project-sln`** (ADR 0033), as its hand-off lists them:
  - Fuzz targets for the `.sln`, `.slnx`, `.vcxproj` and `.filters` readers (they need a fuzz tree that installs
    vcpkg ports, as ADR 0014 notes for storage).
  - Sanitizer runs of `project_unit_tests`.
  - Perf of `SolutionModel::load` against B23 on large solutions (R2a/R2b), and of wildcard walks.
  - Stress: deep or huge wildcard trees (`globMatch` is exponential in the number of `**`) and very large `.sln`
    files.
  - A size cap on project and solution files before parsing.
  - Non-ASCII case folding on Windows for path keys, lookups and trust.
  - The trust store: resolve symlinks and junctions before comparing; multi-instance safety; move it into M2's
    application settings.
  - The MSBuild semantics the static reader skips: Remove/Update, environment-variable properties, property
    functions, conditions, imported `.props`/`.targets` (M2 path (c)).
  - Windows-absolute paths in project files read on Linux; non-UTF-8 ANSI `.sln` files.
  - An independent review of the trust code (a security area).
- **From `m1/display-map`** (ADR 0026), as its hand-off lists them:
  - The display-map property test against a brute-force oracle (an M1 exit criterion) and long differential runs.
  - Fuzzing and sanitizer runs over DisplayMap.
  - B5 with soft wrap on, and memory per wrapped row (no measurements yet).
  - Background or lazy wrapping of very large files and long lines.
  - UAX #14 line breaking and UAX #29 grapheme clusters; UCD-generated width tables (the `TODO(M1)` in
    `text_shaper.hpp`).
  - An O(1)-per-row DisplayRowCursor.
  - A hanging-indent option for continuation rows.
  - Mutation and stress tests of the block splice.
- **From `m1/keymap-de`** (ADR 0030), as its hand-off lists them:
  - The xkb layout oracle (test-only, approved in ADR 0030; the `TODO(M1)` in its tests).
  - The Linux active-layout reader through libxkbcommon (it needs a named system-library entry in
    `tools/licensecheck.py`).
  - Rule 3.6 on real de-CH, es and Nordic layout tables (M11).
  - Sanitizer, fuzz and stress runs (`input_stress_tests` with the new rule), Release and `-Full` runs.
  - An independent review of the layout-rule change.
  - The real native key path on the real desktop (`m1/automation-bench`).
- **From `m1/encodings`** (ADR 0018), as its hand-off lists them:
  - Mutation checks of `decodeBlocks` (review issue 1, test strength).
  - Measure the transient load peak (review issue 2: the payload-sized reservation that the shrink hides, which no
    unit test observes) and add a B15/B26 gate for it.
  - Sanitizer runs: Windows ASan, WSL ASan+UBSan and WSL TSan (`EncodingConcurrency`, and the gconv mutex
    workaround in `codec_posix.cpp`).
  - Fuzz runs: 60 s `text_decode` smokes on both OSes with check (d), and a corpus merge. Only its corpus replay
    (`fuzz_replay.text_decode`) ran; no fuzz tree was built for this merge.
  - The stress label (`text_encoding_stress_tests`: the full-BMP differential, `LosslessProperty` at 2000 and 20000
    seeds).
  - The Release perf gates (`text_encoding_perf_tests`: D15's 1.5x UTF-8 load ratio, the detection bounds,
    throughput) and `verify -Full`.
  - Re-measure the committed memory of loaded 32 MiB UTF-16LE and windows-1252 documents against ADR 0018's figures.
  - A re-review of ADR 0018's "Review follow-up" section and its comment wording.
  - Decide whether to file an upstream TSan report about gconv module loads (LLVM 23.1.4, glibc 2.39).
- **From `m1/io-reactor-watch`** (ADR 0020), as its hand-off lists them:
  - Sanitizer runs (ASan+UBSan, TSan) of the io unit, integration and stress tests. TSan matters most for the
    reactor's shutdown, the WatchQueue awaiters, the inotify wd tree and async pipe cancellation.
  - The `io_stress_tests` label (50k-file watcher stress, rename storms, overflow loops, 64 MiB to 1 GiB pipe
    streams, 200k coalescer seeds) is written but has not run in WSL.
  - The `io_perf_tests` reports (change-to-batch latency, shutdown with 10 watches, inotify set-up per 10k
    directories, polling per 10k files) and the start-up cost of asio's static initialisers; ADR 0020's WSL
    measurement column.
  - A fuzz run of `io_ignore_rules` (only its corpus replay ran). No fuzz tree was built for this merge.
  - An independent review of the reactor, the watch queue and the async pipes, and of the comment-only
    `scheduler.hpp` edit with its ADR 0002 amendment.
  - Windows cross-directory moves arrive as Removed plus Created (FileId pairing and the USN journal are M13).
  - Windows polling calls `status()` per file; switch the snapshot to listings with attributes.
  - Who owns ThreadPool's timers on the reactor and Windows high-resolution waits (the `TODO(M1)` in
    `thread_pool.hpp`, ADR 0002; sched needs a timer seam).
  - Who owns helper-process priorities (BELOW_NORMAL plus EcoQoS, SCHED_IDLE) in the io launcher.
- **From `m1/storage`** (ADR 0014, low): `openStore` and `Database::open` do not yet re-check the path after
  locking, as `HotExitJournal::create` does, so the residual POSIX removal race stays open (`store.hpp` and ADR 0014
  decision 8 state it, 39837c1).
- **From `m1/storage`'s verification:** perf-smoke and coverage were not run; `tools/perf.ps1 -Smoke` and a coverage
  leg do not exist yet (ADR 0014, Context, "Tooling gaps"). The journal fuzz target waits for fuzz trees that
  install vcpkg ports (ADR 0014 question 4, under Questions for the user).
- **`-Full` of `main`** (Release, ASan, TSan and the fuzz legs). The M1 merges since the `m0` sign-off ran
  `-Quick` only; each slice's own sanitizer results stand (the slice records).
- **The theme and icon-atlas fuzz targets** (moved from Next; ADR 0015, Consequences: the `TODO(M1)` "after
  m1/piece-tree", which is on `main` now): libFuzzer adapters for `tests/ui/fuzz/theme_blob_harness.cpp` and
  `icon_atlas_harness.cpp`, registered with `frost_add_fuzz_target` over `tests/fuzz/corpus/theme_blob` and
  `icon_atlas`. `frost::ui_model` is Qt-free but lives under `src/ui`, which fuzz trees skip (`FROST_FUZZ` needs
  `FROST_BUILD_UI=OFF`), so the registration has to build ui_model there; the `theme_json` harness needs Qt Core
  until the theme compiler moves to m1/settings' JSON library. It needs a fuzz-tree build and smoke on both OSes,
  which `-Quick` does not cover. Until then `ui_model_tests`' `fuzz_replay_test.cpp` replays the corpora in every
  normal tree, as on the branch.
- **The `input_keymap` fuzz target** (moved from Next; ADR 0016, Consequences; the `TODO(M1)`s named above):
  register it with `frost_add_fuzz_target` over `runKeymapFuzzInput` and `tests/fuzz/corpus/input_keymap`, build
  and smoke it in `win-clangcl-fuzz` and `linux-clang-fuzz`, and only then delete `KeymapFuzzReplay`. That test
  also runs seeded mutations of the corpus, so its removal must not lose them (keep them as a unit test, or show
  the fuzz legs cover them); nothing is weakened.
- **Re-measure B28** with ADR 0010's harness (moved from Next; the slice record "M1 first slice", "B28 effect").

### Blockers
- None. The hand-off notes of the thirteenth batch (`m5/git-core`), of the twelfth (`m3/editor-insight`,
  `m2/cmake`), of the eleventh
  (`m2/find-in-files`), of the tenth (`m1/shell-nav`), of the ninth (`w1/run-service`, `m1/editor-rhi`,
  `w2/clangd-nav`), of the eighth (`m1/editor-view`, `w1/tool-windows`), of the seventh
  (`w1/build-service`, `m1/shell-frame`, `w2/clangd-diagnostics`, `m1/save-manager`) and of the sixth
  (`m1/verify-tooling`, `m1/syntax`, `m1/editor-model`, `m1/settings`, `plan/thin-path`) name none; `m1/diff-merge`'s
  LongPathsEnabled item is not a blocker (its merge section above).
- B1 warm (about 195 ms on screen against p50 150 ms) stays M1 work (ADR 0011, A3; entry "M0 complete").

### Questions for the user
- **Build Solution's shortcut** (`w1/tool-windows`, ADR 0039): Ctrl+Shift+B (Visual Studio) or Ctrl+F9 (the IntelliJ
  keymap's Build)? Until you decide, Build Solution is Ctrl+Shift+B, the single `kBuildShortcutDefaults` entry
  (orchestrator decision). The shadowing that comes with it: Ctrl+Shift+B is also the IntelliJ keymap's Go to Type
  Declaration (`navigate.typeDeclaration`), which Build Solution shadows while a solution is open; while a build runs,
  or with no solution open, the build action is disabled and Ctrl+Shift+B falls through to Go to Type Declaration
  (Visual Studio would report "build already in progress" instead; the slice record's known bug).

Apart from that, no slice of the thirteenth, the twelfth, the eleventh, the tenth, the ninth, the eighth, the seventh or
the sixth batch asks one in its hand-off (`m5/git-core`, `m3/editor-insight`, `m2/cmake`, `m2/find-in-files` and
`m1/shell-nav` list no question); the orchestrator's decisions on their questions are in the merge sections above
and, for `m5/git-core`, `m2/find-in-files` and `m2/cmake`, in their slice records.
ADR 0019 Q5 (diff3-style markers and the save-manager prompt's labels), which the last integrator listed here, is
decided: diff3 stays the default, and the labels are "Keep my version", "Take disk version" and "Compare..." (the merge
section of `m1/save-manager` above).

The open questions in the 2026-11-01 entry's Questions for the user still stand: `w1/project-sln`'s (environment
variables and imported `.props` in the SDK's projects), `m1/keymap-de`'s two, `plan/w1`'s command-list file,
`m1/storage`'s six, `m1/theme-icons`' nine and `m1/undo-anchors`' four.

### Slice record: `m5/git-core` (ADR 0048)

The slice kept no record in this log; this is its hand-off note, recorded at the merge. A lean slice of the
feature-first phase (ADR 0031): f98193c on d34334c. Worktree `.claude\worktrees\m5-git-core`. (Merge note: merged
into `main` as d67f420, with the follow-up 25d83a8; the 2026-11-02 entry above.)

#### Done
- **The slice (f98193c):** frost::vcs over the git CLI and frost::ui_vcs (the Commit window, the side-by-side diff
  viewer, the editor's change markers, the branch widget, the git console and the `vcs.*` actions), the editor's
  DisplayChangeStripe, the colour seams in the Solution Explorer and the editor tabs, ContextKeys `CommitViewFocus`
  and `DiffViewFocus` with Ctrl+D, F7 and Shift+F7 under them, 14 theme keys, the label check's "git" rule, ADR
  0048 (`docs/adr/0048-git-core.md`) and tests.
- **The theme pins** changed on purpose on its older base: `kExpectedRegistryHash` 0x01f21b52f86152e7 and the theme
  blob 660/732; recomputed at the merge for the union with `m3/editor-insight`'s keys (the merge section above).
- **Verification at f98193c** (its own `-Quick`), on both legs: win debug 2169/2175 (6 skipped), wsl debug 2066/2072
  (6 skipped); the WSL leg needed no code fixes. The last session's only edit was a comment correction in
  `display_list.hpp`. Every process it started was ended; nothing points into the worktree any more, and no WSL
  process uses its mirror (`~/frost-src-d145f9b7c9e6`). Not merged or pushed by the slice; `docs/progress.md` and
  PLAN.md untouched.
- **Orchestrator decisions on its questions:** ADR 0019 Q3 stays deferred; F7/Shift+F7 under `DiffViewFocus` are
  accepted (as in IntelliJ); the diff viewer's right side stays read-only (a later M5 follow-up).

#### Known bugs
- None found. Every suite passes on both OSes. Diff fixtures run against the newer histogram dialect (Windows git
  2.56) still rely on the ADR 0019 D6 allowance (git may report fewer changed lines, at most once). That is
  documented, not a regression.

#### Left
- Its hand-off's Next (this entry's Next): wire the git UI into the workbench, then the M5 diff follow-ups (an
  editable right side). The re-check of the keymap goldens and the theme pins on the merged tree that it asked for
  was done at the merge.
- The items in this entry's "Deferred to the hardening phase (ADR 0031)", marked as `m5/git-core`'s.

### Slice record: `m2/cmake` (ADR 0046)

The slice kept no record in this log; this is its hand-off note, recorded at the merge. A lean slice of the
feature-first phase (ADR 0031): ce467e4 on 52eb3d6. Worktree `.claude\worktrees\m2-cmake`. (Merge note: merged into
`main` as bcc3f32, with the follow-up 96adc58; the 2026-11-02 entry above.)

#### Done
- **Qt-free CMake support** in frost::project (presets, profiles, the File API model and the view model) and
  frost::build (tool discovery, the vcvarsall capture and its cache, CMakeService, the GNU and CMake output parsers,
  and a parser factory in BuildSession).
- **The settings** `cmake.profiles` and `tools.ninja.path`; the clangd provider that follows the active build
  directory (BuildDirectoryCompileCommandsProvider).
- **frost::ui_cmake** (the tree model, the controller and the tool window).
- **ADR 0046** (`docs/adr/0046-cmake-projects.md`).
- **Verification at ce467e4** (its own `-Quick`), on both OSes: win 2093/2099, wsl 1989/1995. Not merged or pushed by
  the slice; `docs/progress.md` and PLAN.md untouched.

#### Known bugs
- CMakeService prepares the tools and the MSVC environment once per service and reuses them. If a cmake or ninja
  binary is replaced while the service runs, that is only noticed when the version check or the launch fails.
- The ui_cmake widgets are not hosted by the workbench yet (the slice's tree had no `src/ui/toolwindows`), so the tool
  window is reachable only from tests until W1 wires it in.
- Found at the merge (fixed by 96adc58): the presets fixture's `CMakeUserPresets.json` was not committed, because the
  repository's `.gitignore` ignores that name; it lived untracked in the slice's worktree.

#### Left
- Its hand-off's Next (this entry's Next): wire CMakeToolWindow and CMakeTreeModel into the W1 Solution Explorer and
  ToolWindowManager, and add a BuildController adapter for CMakeService. The cmake/msvc tag rules of the label check
  were added at this merge (the orchestrator's decision).
- The merge conflicts it expected (`src/ui` and `tests/ui` CMake lists, the settings registry and keys, maybe
  `build_session.hpp`): the CMake lists and `compile_commands.cpp` conflicted, the settings files and
  `build_session.hpp` auto-merged (the merge section above).
- The items in this entry's "Deferred to the hardening phase (ADR 0031)", marked as `m2/cmake`'s.

### Slice record: `m3/editor-insight` (ADR 0047)

The slice kept no record in this log; this is its hand-off note, recorded at the merge. A lean slice of the
feature-first phase (ADR 0031): eb033ab on 52eb3d6 with its merges 7d2fab1 of `m1/editor-view` 3acd71c and d969d15 of
`w2/clangd-nav` 660a1e9, and a1fd262, a copy of `main`'s label-check fix 76d5e7f. Worktree
`.claude\worktrees\m3-editor-insight`. (Merge note: merged into `main` as a2626b4, with the follow-up 63aefbc; the
2026-11-02 entry above.)

#### Done
- **The slice (eb033ab):** semantic tokens with full and delta requests, clangd's inactiveRegions, EditorView's
  insight seams, squiggles, the error stripe, the inspection widget, the status-bar indicator, F2/Shift+F2 with the
  balloon, EditorInsightBinding, 28 theme colours, ADR 0047 (`docs/adr/0047-editor-insight.md`) and tests.
- **The theme pins** change on purpose: `kExpectedRegistryHash` 0x31cfb245a8dcffe0 and the theme blob 716/788 for the
  28 new `Semantic.*` and marker keys.
- **Verification at eb033ab** (its own `-Quick`), on both legs: win 2148/2154 (6 skipped), wsl 2041/2049 (8 skipped).
  Not merged or pushed by the slice; `docs/progress.md` and PLAN.md untouched.

#### Known bugs
- The binding's token requests and the analysing state assume the workbench sends each edit to clangd
  (`changeDocument`) before the 300 ms debounce fires. If it doesn't, tokens can describe older text and analysing
  never clears.
- Inactive regions are mapped against the snapshot of the last published diagnostics. This assumes clangd sends
  diagnostics before inactiveRegions for each build (its usual order); if the order were reversed after an edit, the
  regions would be one version behind until the next build.
- The F2 balloon and the inspection widget size their text as character count times the monospace cell width.
  Proportional or wide (CJK) text in a message can overflow the balloon.
- The inspection widget sits on top of the text in the top-right corner (as in Rider) and can cover the end of a long
  first line. The stripe always takes 11 px of width, even when no language server is attached.
- Build diagnostics are placed when they are set; after later edits they follow the text, but a rebuild is needed to
  fix their positions.

#### Left
- Its hand-off's Next (this entry's Next): the workbench creates one EditorInsightBinding per editor and wires it to
  ClangdService, BuildService, the status bar and the LanguageController host; W1 can move its own marks onto
  `setDecorations`; `m1/editor-rhi`'s GPU backend has to draw the new display-list parts (decorations, the stripe,
  chrome and chromeText).
- The items in this entry's "Deferred to the hardening phase (ADR 0031)", marked as `m3/editor-insight`'s.

### Slice record: `m2/find-in-files` (ADR 0045)

The slice kept no record in this log; this is its hand-off note, recorded at the merge. A lean slice of the
feature-first phase (ADR 0031): 2ce9819 on 52eb3d6. Worktree `.claude\worktrees\m2-find-in-files`. (Merge note:
merged into `main` as aca0ea8, with the follow-ups 3b0025f and 4ecb9ab; the 2026-11-02 entry above.)

#### Done
- **frost::search's Find in Files engine:** masks, scopes, encodings, open documents, cancelling and the 10,000-match
  limit; Replace in Files with `SaveManager::rewriteClosedFile`.
- **frost::ui_find:** the popup, the Find tool window and the actions; the two new keymap entries with regenerated
  goldens.
- **ADR 0045**; `search_tests` (17) and `ui_find_tests` (6).
- **Verification at 2ce9819** (its own `tools\verify.ps1 -Quick -Jobs 6`), green on both legs: win debug 2080/2086 (6
  skipped), wsl debug 1977/1983 (6 skipped); lint, licence and feature checks ok. The first run hit a flaky WSL
  FileWatcher test that the slice does not touch; it passed alone three times and the full rerun was green. No
  processes or locks were left running. Not merged or pushed by the slice.

#### Known bugs
- Each new search cancels the previous one and then waits for it on the GUI thread. If very large files are being
  searched, typing can stall for a moment.
- Match columns are UTF-8 byte offsets. The tab fallback passes them to `IEditorView::goToLine`, which counts
  characters, so the caret lands on the wrong column on non-ASCII lines until W1's callback maps them.
- Replace in an open document edits its FileDocument, but an open editor widget only redraws once W1 connects
  `documentEdited` to `Editor::follow`.
- Status texts are not plural-aware ("2 replacements in 1 files").
- The first verification run failed one WSL test, `FileWatcher.NewDirectoryAndItsFilesAreSeen` (io, not touched by
  this slice). It passed three times when rerun alone, and the full rerun was green. It looks timing-sensitive under
  load.

#### Left
- Its hand-off's Next (this entry's Next): W1 installs FindFeature in MainWindow and connects `openLocation`,
  `selectedText` and `documentEdited` (`main`'s EditorView and `Editor::follow`); then the TODO(M2) items, Replace on
  a background lane and the gitignore-aware Directory scope through shell-nav.
- Its merge-order note: the branch touches `shell_menus.cpp` (3 added lines) and `keymap_intellij.cpp` with its
  goldens, so after another branch's keymap change the goldens are regenerated (`FROST_UPDATE_GOLDENS=1`) and the diff
  reviewed. That was done at this merge (the follow-up 3b0025f).
- The orchestrator's decisions on its points: the `FileWatcher.NewDirectoryAndItsFilesAreSeen` flake is not its code
  (io) and is in the deferred list as a timing-sensitive test; Replace in Files running on the GUI thread for closed
  files is accepted for now (TODO(M2), deferred).
- The items in this entry's "Deferred to the hardening phase (ADR 0031)", marked as `m2/find-in-files`'.

### Slice record: `m1/shell-nav` (ADR 0042)

The slice kept no record in this log; this is its hand-off note, recorded at the merge. A lean slice of the
feature-first phase (ADR 0031): 588ddfe on 2e298a8 plus its merges 33dfc14 of `m1/shell-frame` 9576c24 and 0756a45
of `m1/save-manager` e2b2362. Worktree `.claude\worktrees\m1-shell-nav`. (Merge note: merged into `main` as 9d00def,
with the follow-up cfbd46e; the 2026-11-02 entry above.)

#### Done
- **New libraries:** frost::search, frost::ui_nav and frost::ui_workbench; in io `canonicalPath` and the tree scan's
  ignore files and default excludes.
- **frost::app is wired:** persistent AppServices, MainWindow owns the Workbench, main() opens a project or restores
  the last one, and the hot-exit prompt runs after the first frame.
- **ADR 0042** (`docs/adr/0042-shell-navigation.md`). `tests/features/matrix.json`: rows 28, 29, 76, 77, 78, 91 and
  92 moved to `in-progress` with acceptance tests.
- **Verification at 588ddfe** (its own `-Quick`): win debug 1906/1912 (6 skipped), wsl debug 1802/1808 (6 skipped),
  the checks ok (tidy not-run). Not merged or pushed by the slice; it left `docs/progress.md` and PLAN.md untouched,
  as instructed.

#### Known bugs
- The File System view rebuilds its whole QStandardItemModel on every rescan (expansion and selection are kept). This
  is slow on very large trees, and a watcher batch under the root triggers a full rescan.
- The merge view's panes are QPlainTextEdits fed from display rows, not the real editor view, so there is no syntax
  colouring and no editing inside the panes. Choices are made per chunk only.
- Search Everywhere has only Files and Actions sections (Classes and Symbols wait for M3/clangd).
- Recent Locations stores places (path, line, column) without a code snippet preview.
- Command-line files whose suffix is `.sln`/`.slnx` always open as projects. Opening such a file as text needs
  File > Open File.

#### Left
- The items in this entry's "Deferred to the hardening phase (ADR 0031)", marked as `m1/shell-nav`'s.
- Its hand-off's Next (this entry's Next): swap PlaceholderEditorFactory for the real editor factory under
  DocumentEditorFactory in AppServices, implementing the seam's `viewState`/`restoreViewState` and
  `IEditorFactory::canonicalPath` over `m1/editor-view`'s EditorView; `w1/tool-windows`' document bindings through the
  DocumentRegistry; the settings actions bound to `SettingsStore::prepareForEditing`. The expected conflicts with
  `m1/editor-view` and `w1/tool-windows` did not come up in `src/app`, since neither had wired anything there (the
  merge section above).

### Slice record: `w2/clangd-nav` (ADR 0041)

The slice kept no record in this log; this is its hand-off note, recorded at the merge. A lean slice of the
feature-first phase (ADR 0031): 660a1e9 on top of its merge 49f5bb0 of `w2/clangd-diagnostics` e7d9ccc. Worktree
`.claude\worktrees\w2-clangd-nav`. (Merge note: merged into `main` as 29869f9; the 2026-11-02 entry above.)

#### Done
- **frost::lang:** the MSBuild-evaluated compile-commands provider and the provider chain (existing, then MSBuild, then
  static); the ILspRequester seam; models for completion, signature help, hover, navigation, usages, highlights,
  symbols, rename, code actions and formatting; WorkspaceEdit parsing and the applier.
- **frost::ui_lang** (`src/ui/lang`, new): the widgets and LanguageController, with the IntelliJ actions registered.
- **Keymap:** `navigate.relatedFiles` = Ctrl+Alt+Home (macOS Ctrl+Meta+Up), and the four input goldens updated.
- **ADR 0041** (`docs/adr/0041-clangd-navigation-completion-msbuild-commands.md`), `lang_unit_tests`' new cases,
  `lang_msbuild_tests` (Windows only) and `ui_lang_tests`.
- **Verification at 660a1e9** (its own `-Quick`): win debug 1809/1814 (5 skipped), wsl debug 1703/1711 (8 skipped),
  the checks ok (tidy not-run). Not merged or pushed by the slice.

#### Known bugs
- Snippet tab stops are shifted by the overall document size change, so an edit typed outside the current placeholder
  can put later stops in the wrong place.
- The MSBuild cache does not notice a changed environment variable (such as an SDK root) unless one of the imported
  files also changes.
- None of these features work in the running app yet: nothing implements IEditorLanguageHost over the real editor.

#### Left
- The items in this entry's "Deferred to the hardening phase (ADR 0031)", marked as `w2/clangd-nav`'s.
- Its hand-off's Next (W2 in this entry's Next): implement IEditorLanguageHost over EditorView and IWorkspaceDocuments
  over the open documents, dock the usages panel, and feed `solutionCompileCommandsChain` with
  `frost::build::findMsBuild` and the live trust state; then the deferred hardening items.

### Slice record: `m1/editor-rhi` (ADR 0043)

The slice kept no record in this log; this is its hand-off note, recorded at the merge. A lean slice of the
feature-first phase (ADR 0031): 9438b85 on top of its merge dd43253 of `m1/editor-view` 3acd71c. Worktree
`.claude\worktrees\m1-editor-rhi`. (Merge note: merged into `main` as 97e490e; the 2026-11-02 entry above.)

#### Done
- **The QRhi glyph-atlas editor renderer** behind IEditorRenderer (`src/ui/editor`).
- **The `editor.renderer` setting** and its auto rule (a remote session, WARP or Linux picks raster), the lazy QRhi
  attach after the first raster frame, a run-time fallback that keeps the editor state, and atlas rebuilds on font,
  zoom and DPI changes.
- **ADR 0043** (`docs/adr/0043-editor-qrhi-renderer.md`) and `ui_editor_tests`' `editor_rhi_test.cpp`.
- **Verification at 9438b85** (its own `-Quick`): win debug 1924/1929 (5 skipped), wsl debug 1821/1828 (7 skipped),
  the checks ok. Not merged or pushed by the slice. Its process hygiene: every process it started had exited; no
  night.py lock or background loop was left.

#### Known bugs
- Under the offscreen QPA a QRhiWidget never initializes and emits `renderFailed`, so the view-level QRhi path (attach,
  then fallback) is tested only up to the failure, and actual on-screen QRhi rendering inside EditorView is unverified.
  The painter itself is pixel-tested offscreen on WARP.
- A theme change does not rebuild the atlas (by design: the atlas holds coverage only). The slice text listed theme
  changes with atlas rebuilds; ADR 0043 records this deviation.
- After a run-time fallback, QRhi is not retried until `editor.renderer` changes; a transient device loss leaves raster
  on for the rest of the session.

#### Left
- The items in this entry's "Deferred to the hardening phase (ADR 0031)", marked as `m1/editor-rhi`'s.
- Its hand-off's Next: an on-screen validation of the QRhi viewport when on-screen runs are allowed (the W1 workbench
  follow-up adds a hidden-desktop render self-test first; this entry's Next), and in the hardening phase B5/B6 and
  B1/B2/B15 with QRhi on the user's 5120x1392 work area.

### Slice record: `w1/run-service` (ADR 0040)

The slice kept no record in this log; this is its hand-off note, recorded at the merge. A lean slice of the
feature-first phase (ADR 0031): 82c6c56 on 2e298a8 plus its merge 8ea53fb of `w1/build-service` 8d77400. Worktree
`.claude\worktrees\w1-run-service`. (Merge note: merged into `main` as fcc0a46; the 2026-11-02 entry above.)

#### Done
- **frost::build:** RunService, RunSession and `run_target`, and the `onDone` callback on `BuildService::build`.
- **io and project:** ProcessSpec `rawArguments` and `newConsole`; `parseConfigurationProperties`.
- **frost::ui_run** (`src/ui/run`, new): RunConsole, RunController and the run actions.
- **Keymap:** Ctrl+F5 as a Visual Studio alias (`run.runWithoutDebugging`) in the IntelliJ keymap.
- **Fixture:** a synthetic `App.vcxproj.user` and a richer `main.cpp` in `tests/build/fixtures/tiny_sln`.
- **ADR 0040** (`docs/adr/0040-run-service.md`), `build_unit_tests`' run cases, `build_run_tests`,
  `build_msbuild_tests`' runs and `ui_run_tests`.
- **Verification at 82c6c56** (its own `-Quick`): win debug 1732/1737 (5 skipped), wsl debug 1625/1631 (6 skipped),
  the checks ok. Not merged or pushed by the slice.

#### Known bugs
- In the external console, cmd.exe interprets `^ & | < >` and `%VAR%` in the user's argument string, and `%` in the
  program path, because the program is started through `cmd /c`. Visual Studio starts the program directly. The Run
  console passes arguments exactly as written. (Queued: `frost-console-host`; this entry's Next.)
- In the Run console, output from programs that do not flush stdout shows up late, because the C runtime fully buffers
  a pipe (documented; the external console is the default for that reason). Text the program prints through ANSI APIs
  (for example a path containing U+00E9 from `_getcwd`) shows as U+FFFD, since output is decoded as UTF-8.
- The fallback warning ("MSBuild could not report the properties ... imports were not read") is shown again on every
  run while the cached fallback properties are in use.
- The console shows only the latest run. Output from an older run of another project that is still going is dropped
  from view, though it is still delivered to RunService callbacks.

#### Left
- The items in this entry's "Deferred to the hardening phase (ADR 0031)", marked as `w1/run-service`'s.
- Its hand-off's Next, the shell integration (this entry's Next, W1): RunConsole in the Run tool window,
  `RunController::bindStartupCombo(MainToolbar::runConfigurations())`, `registerRunActions` with the Solution
  Explorer's selection for `run.setStartupProject`, RunService created with `RunController::callbacks()` and
  `makeRunBuilder(buildService)`, and `RunService::defaultStatePath()`.

### Slice record: `w1/tool-windows` (ADR 0039)

The slice kept no record in this log; this is its hand-off note, recorded at the merge. A lean slice of the
feature-first phase (ADR 0031): c81008c on top of its merge 6a591e8 of `w1/build-service` 8d77400, whose conflicts it
resolved by keeping both sides. Worktree `.claude\worktrees\w1-tool-windows`. (Merge note: merged into `main` as
e574965; the 2026-11-02 entry above.)

#### Done
- **frost::ui_toolwindows** (`src/ui/toolwindows`): the Solution Explorer, the Build output pane, Problems,
  BuildActions with the shortcut table, ConfigurationCombo, TrustDialog/TrustPrompter, BuildController with GUI-thread
  marshalling, and ISaveAllHandler.
- **frost::input:** `KeymapService::setModuleDefaults`.
- **ADR 0039** (`docs/adr/0039-build-tool-windows.md`) and `ui_toolwindows_tests` (31 tests).
- **Verification at c81008c** (its own `-Quick`): win debug 1727/1732 (5 skipped), wsl debug 1624/1630 (6 skipped),
  the checks ok (tidy not-run). Its first run had one unrelated StallHooks timing flake. Not merged or pushed by the
  slice.

#### Known bugs
- Linux: Open Containing Folder launches `xdg-open` uncontained; the child is not reaped and stays a zombie until
  FrostIDE exits (the existing io `TODO(M3)` for uncontained POSIX children).
- While a build runs, or with no solution open, Ctrl+Shift+B falls through to `navigate.typeDeclaration` (the build
  action is disabled, so the matcher tries the next candidate). Visual Studio would report "build already in
  progress" instead.
- `BuildController::openSolution` and `closeSolution` emit `diagnosticsCleared` after reading the backend's
  diagnostics. If a backend still had diagnostics at that moment, the Problems view would drop them until the next
  build. BuildService has none after an open, so this is latent.
- Problems: Enter on a row with no location (a project-level message, say) is consumed and does nothing.
- `StallHooks.ASlowSlotIsOneStallAndOneReport` (`tests/app`, not this slice) failed once under the full parallel
  verify load on Windows and passed alone and on the re-run: a timing flake to look at in hardening.

#### Left
- The items in this entry's "Deferred to the hardening phase (ADR 0031)", marked as `w1/tool-windows`'.
- The wiring in this entry's Next (W1, now `w1/workbench`'s); its shortcut question is under Questions for the user.

### Slice record: `m1/editor-view` (ADR 0037)

The slice kept no record in this log; this is its hand-off note, recorded at the merge. A lean slice of the
feature-first phase (ADR 0031): 3acd71c on 023f354 plus its merges of `m1/editor-model` 0b4aac1 (6ce7513),
`m1/syntax` 681c749 (0976882) and `m1/settings` 481fc26 (b50fb7d). Worktree `.claude\worktrees\m1-editor-view`.
(Merge note: merged into `main` as bde77a5; the 2026-11-02 entry above.)

#### Done
- **frost::ui_editor** (`src/ui/editor`): EditorView, the renderer seam with a raster backend, QtTextShaper,
  highlighting, key routing over the IntelliJ keymap, the find/replace bar, Go to Line, IME, mouse, clipboard, live
  settings and a status/signals/factory API.
- **Also in the commit:** the 37 theme keys, `pasteLines`, the `deleteLines` caret merge, `kLongLineCapBytes`, ADR
  0037 (`docs/adr/0037-editor-view.md`), matrix rows 57, 85, 94 and 250 `in-progress`, and 23 offscreen tests.
- **Verification at 3acd71c** (its own `-Quick`): win debug 1669/1674 (5 skipped), wsl debug 1580/1585 (5 skipped),
  the checks ok. Not merged or pushed by the slice.

#### Known bugs
- Highlighting and row painting copy each visible row's bytes. Soft wrap is on by default, so long lines become many
  short rows, but with wrap off a multi-megabyte line is still shaped up to `kLongLineCapBytes` per row, and `xAt` hit
  tests on it are O(line length).
- A view with an AppearanceManager follows zoom by rebuilding the font when the point size differs. Editor-only zoom
  (Ctrl+wheel) is not implemented.
- Without EditorKeyRouting (`services.keys` null) the view only types printable text: no navigation or shortcuts.

#### Left
- The items in this entry's "Deferred to the hardening phase (ADR 0031)", marked as `m1/editor-view`'s.
- Its hand-off's Next: the shell wraps `createEditorView` in its IEditorFactory, maps EditorViewStatus to EditorStatus
  and connects the status signals; the SaveManager feeds `setFileInfo`/`markSaved`; W1 wires the error list to
  `setLineMarkers` and shares one SyntaxSession per document (all `w1/workbench`'s now). The load service's use of
  `kLongLineCapBytes` is done (the long-line follow-up in this entry). Later: the QRhi backend (`m1/editor-rhi`, in
  flight), and in the hardening phase the B5 measurement and the token-contrast thresholds.

### Slice record: `m1/save-manager` (ADR 0028)

The slice kept no record in this log; this is its hand-off note, recorded at the merge. A lean slice of the
feature-first phase (ADR 0031): e2b2362 on top of its merges of `m1/diff-merge` 7851f95 (6ef9c47) and `m1/settings`
481fc26 (fc17004), whose CMake lists, NOTICE and `matrix.json` it resolved by keeping both sides. Worktree
`.claude\worktrees\m1-save-manager`. (Merge note: merged into `main` as 5fbd262; the 2026-11-02 entry above.)

#### Done
- **frost::document** (`src/document`, FrostLayers rank 6 through `FROST_LAYER_RANK_document`): LoadService,
  FileDocument, SaveManager (split over `save_manager.cpp`, `external_change.cpp` and `hot_exit.cpp`),
  AutosaveController, SavePolicies and the private journal labels.
- **New in frost::io:** `IFileSystem::safeWrite` (a default for doubles in `src/io/src/file_system.cpp`, overrides for
  Windows and POSIX), `parseAtomicTempName` and `removeStaleTempFiles`. The `TODO(M1)`s at `writeFileAtomic` are
  closed.
- **ADR 0028** (`docs/adr/0028-save-manager.md`, short, 10 decisions). Feature rows I2 and 218 name the acceptance
  tests; both stay `in-progress` until the UI is wired.
- **For the next slices:** the shell wiring in this entry's Next; `m1/editor-view` sets `kMaxEditableLineChars` in
  `load_service.hpp` (merge note: done in the eighth batch's long-line follow-up, as `kMaxEditableLineBytes` =
  `kLongLineCapBytes`). Changes on adjacent lines in both buffer and disk count as a conflict (the same rule as git), so
  the merge view must expect them.
- **Verification at e2b2362** (its own `-Quick`): win debug 1691/1697 (6 skipped), wsl debug 1602/1607 (5 skipped),
  the checks ok (tidy not-run).
- **Processes:** every process it started exited. A cmake/ninja/clang-cl build of another session's
  `scratchpad\runsvc\build.ps1` was left alone. No background loops or locks are left.

#### Known bugs
- Document keys are normalised paths compared case-sensitively, so on Windows opening the same file with different
  letter case gives two documents (storage `TODO(M2)` normaliser; being fixed in `m1/shell-nav`).
- The in-place rewrite of a hard-linked file is not atomic: a crash during it can leave a torn file (the hot-exit
  journal keeps the buffer).
- ReplaceFileW with flags 0 fails with IoError (file left unchanged) where the user can write the file but not merge
  its ACL.
- Saving through a dangling symlink fails with NotFound instead of creating the link's target.
- If the newest journal entry for a key is Corrupt, its journal is discarded even when an older journal held a
  readable copy of that key.
- `restore()` without a journal service (`SaveManagerServices::journal` null) restores into memory and still discards
  the old journals; production always passes a journal.
- `SafeWrite.SymlinksStayLinks` is skipped on this Windows machine (no Developer Mode or elevation), so Windows
  symlink saves are untested here; the test runs on Linux.

#### Left
- The items in this entry's "Deferred to the hardening phase (ADR 0031)", marked as `m1/save-manager`'s.
- The SaveManager's consumers in this entry's Next; the orchestrator's decisions on its questions and on ADR 0019 Q5
  are in the merge section above.

### Slice record: `w2/clangd-diagnostics` (ADR 0036)

The slice kept no record in this log; this is its hand-off note, recorded at the merge. A lean slice of the
feature-first phase (ADR 0031): e7d9ccc on 023f354 plus its merge of `m1/settings` (a96da6f). Worktree
`.claude\worktrees\w2-clangd-diagnostics`. (Merge note: merged into `main` as db9d24e; the 2026-11-02 entry above.)

#### Done
- **frost::lang** (`src/lang`, new): the LSP client, clangd supervision, compile-command providers, document sync and
  the diagnostics store; ADR 0036.
- **frost::project:** the vcxproj reader keeps the ClCompile metadata.
- **frost::core's log facade**, identical to `main`'s, so merging into `main` stayed clean.
- **Tests:** `tests/lang` with fixtures; matrix row 98 `in-progress`.
- **Verification at e7d9ccc** (its own `-Quick`): win debug 1614/1619 (5 skipped), wsl debug 1525/1530 (5 skipped);
  lint, format, licence and feature checks ok (tidy not-run). The `clangd` label ran 3/3 on both OSes.

#### Known bugs
- Synthesized commands approximate MSBuild. ItemDefinitionGroups with non-configuration Conditions are skipped.
  Entries with unresolved `$(...)`/`%(...)`/`@(...)` references are dropped. A missing RuntimeLibrary is guessed
  (`/MDd` for Debug configurations, otherwise `/MD`). Imported property sheets are not evaluated.
- On Linux the synthesized clang-cl commands have no MSVC/SDK system headers (`findMsvcEnvironment` returns
  Unsupported), so code that includes Windows or STL headers reports missing-header errors there. The tests avoid
  system headers.
- `workspace/applyEdit` is always answered `{applied:false}`, and `window/showMessageRequest` always answers null (no
  action chosen).
- didSave sends text only when the server asked for includeText. clangd does not, so this is fine for clangd, but
  other servers may differ.
- When a ChangeSet does not start from the snapshot the service last recorded (or comes from another Document), the
  change is sent as full text, which is correct but larger.
- Diagnostics from a publish older than the latest document version are kept and marked stale but not re-anchored.
- The clangd `-j` heuristic is fixed (cores/2, at most 8) until the M3 ResourceGovernor sizes it.

#### Left
- The items in this entry's "Deferred to the hardening phase (ADR 0031)", marked as `w2/clangd-diagnostics`'.
- The UI slice, then completion and go-to-definition (this entry's Next).

### Slice record: `m1/shell-frame` (ADR 0038)

The slice kept no record in this log; this is its hand-off note, recorded at the merge. A lean slice of the
feature-first phase (ADR 0031): one commit, 9576c24, on 023f354. Worktree `.claude\worktrees\m1-shell-frame`. Its ADR
was written as 0035 and is 0038 since the merge. (Merge note: merged into `main` as b1d05bc; the 2026-11-02 entry
above.)

#### Done
- **frost::ui_shell** (`src/ui/shell`): ShellWindow, ShortcutDispatcher, ShellMenus, MainToolbar, EditorTabs,
  PlaceholderEditorFactory, ShellStatusBar, ToolWindowManager v1, Popup/ListPopup/InputPopup, NotificationCenter and
  NotificationLogView, BackgroundTaskManager and ProcessesIndicator, and the IShellSettings and IEditorFactory seams.
- **frost::i18n::tr** in core, `qtr` in ui.
- **frost::app:** AppServices, MainWindow derived from ShellWindow, and the main() wiring (the appearance install with
  a notification fallback, files from the command line).
- **ADR 0038** (`docs/adr/0038-shell-frame.md`). Feature matrix rows 55, 219 and 239-242 `in-progress`, each with its
  acceptance tests.
- **Verification at 9576c24** (its own `-Quick`): win debug 1557/1562 (5 skipped), wsl debug 1468/1473 (5 skipped),
  the checks ok.
- **Processes:** the verify run, its monitor and every test run exited. The sccache server, shared with other agents'
  builds, was left running.

#### Known bugs
- One ShellWindow per ActionRegistry: a second window over the same registry gets AlreadyExists for every shell
  action, posts a 'Some shell actions could not be registered' warning, and its shell actions still drive the first
  window (no-ops once that window is destroyed). AppServices creates one registry per window, so the app is not
  affected.
- If a load from IShellSettings fails, `ToolWindowManager::storeLayout` starts from a default ShellLayout, so toolbar
  and status-bar visibility in that store reset to visible. Only reachable with a failing settings backend.
- With no appearance installed (tests, or a failed install), stripe and toolbar icons fall back to text labels.
- When `frost_process_tests` is run directly through `run_hidden_nobox.py`, outside ctest, three
  `FrostProcess.Restart*` tests fail on both this branch and `main`'s binary (environmental). They pass under
  `verify.ps1`.

#### Left
- The items in this entry's "Deferred to the hardening phase (ADR 0031)", marked as `m1/shell-frame`'s.
- The shell's consumers in this entry's Next (W1's tool windows and actions, `m1/editor-view`, the settings adapters,
  `m1/shell-nav`); its reserved action ids are in the merge section above.

### Slice record: `w1/build-service` (ADR 0035)

The slice kept no record in this log; this is its hand-off note, recorded at the merge. A lean slice of the
feature-first phase (ADR 0031): 8d77400 on top of its merge 84c332a (`w1/build-msbuild` 111aad0, merged with
`--no-ff`), on `w1/project-sln` 15ba653. Worktree `.claude\worktrees\w1-build-service`. (Merge note: merged into
`main` as eb82b95; the 2026-11-02 entry above.)

#### Done
- **BuildService** (`src/build`): configuration choice and persistence, solution and project Build/Rebuild/Clean, Busy
  refusal, the trust gate, the Save-All hook, cancel, progress, and callbacks on one service thread.
- **Diagnostics:** resolution and an index; English MSBuild output.
- **Process handling:** infrastructure-only cleanup after MSBuild exits (processes a build step started on purpose
  keep running) and the cancel-race fix, on new IProcess container calls in frost::io.
- **frost::project:** `$(VAR)` environment expansion in `.vcxproj`.
- **ADR 0035** (`docs/adr/0035-build-service.md`; 0034 was already taken). It supersedes ADR 0034 decisions 3 and 4.
- **Verification at 8d77400** (its own `-Quick`): win debug 1252/1252, wsl debug 1156/1156, the checks ok (tidy
  not-run). Not merged or pushed by the slice; `docs/progress.md` and PLAN.md were not touched.

#### Known bugs
- Progress counts only projects that print 'X.vcxproj -> output'. Clean and utility projects never count, so
  finished/expected can stay below expected for those builds.
- A diagnostic whose origin is a file without an extension (for example 'Makefile(3): error ...') is treated as a tool
  origin and is not jumpable.
- When a caller sets a UI language other than en-US, VSLANG is left alone, so localized cl/link output is still not
  parsed (I12, M4).

#### Left
- The items in this entry's "Deferred to the hardening phase (ADR 0031)", marked as `w1/build-service`'s.
- Wiring BuildService into `src/ui` and `src/app` (this entry's Next).

### Slice record: `plan/thin-path` (ADR 0029)

The branch kept no record in this log; this is its hand-off note, recorded at the merge. Three commits above 4d18dd5:
c680d56 (the user's answers applied and ADR 0029 accepted; the WIP commit is squashed in), 7add9d2 (a merge of `main`
at dcfd9ae, with the retags) and 6315d86 (W1 and the feature-first phase in section 7). Worktree
`.claude\worktrees\plan-thin-path`. (Merge note: merged into `main` as 414155a; the 2026-11-02 entry above.)

#### Done
- **ADR 0029 accepted:** the thin path to a first usable build, with a minimal debugger in U1 (decision 12: line
  breakpoints, stepping, call stack, threads, variables, watches, Evaluate, stop on crash, MSVC programs through
  PDBs, Windows and Linux) and the deferred halves of M1-M4 in M15, M16 and M17.
- **PLAN.md** section 7 with W1 and the feature-first phase; `budgets.json` gates moved with their features (targets
  unchanged); featurecheck and frost-lint for M0..M17, M0 closed; to-do markers retagged.
- **Verification at 6315d86** (its own `-Quick`): win debug 1520/1525 (5 skipped), wsl debug 1431/1436 (5 skipped),
  the checks ok.

#### Known bugs
- Other ADRs from `main` still use the old slice name `m1/large-file` in ordinary text (ADR 0018's section headings,
  the `encoding_detection.hpp` and `text_file.hpp` comments). Only the to-do markers were retagged.
- ADR 0029's "Done in this change" paragraph summarises the work across all the branch's commits, not one commit.

#### Left
- The items in this entry's "Deferred to the hardening phase (ADR 0031)", marked as `plan/thin-path`'s.
- Slices merging after this tag debugger work M4 and work that ADR 0029 moved M15, M16 or M17.

### Slice record: `m1/settings` (ADR 0021)

The slice kept no record in this log; this is its hand-off note, recorded at the merge. A lean slice of the
feature-first phase (ADR 0031): one commit, 481fc26, on 767312b. Worktree `.claude\worktrees\m1-settings`. (Merge
note: merged into `main` as 8a5768e; the 2026-11-02 entry above.)

#### Done
- **frost::settings** (`src/settings`, layer settings at rank 5, Qt-free, depends only on frost::io): about 51 keys
  with schemas, defaults and descriptions.
- **Scopes** default < application < `.frost/settings.json` < `.frost/workspace.json` (gitignored) < EditorConfig, and
  the executes/trust rule.
- **Byte-exact JSON editing** on yyjson 0.13.0 (MIT, vcpkg, linked PRIVATE; ADR 0021), migrations with goldens, live
  reload from FileChangeBatch and IDirectoryWatch, validation on save with notifications, and three Settings-dialog
  stand-in actions as data.
- **EditorConfig** resolution and mapping (charset and end_of_line onto `files.encoding`, `files.utf8Bom` and
  `files.lineSeparator`).
- **Matrix rows** I1 and 59 `in-progress`.
- **Verification at 481fc26** (its own `-Quick`): win debug 1332/1337, wsl debug 1244/1249 (the 5 skips per leg are
  the earlier watcher-perf, symlink and locale tests), the checks ok.

#### Known bugs
- If two `set()` calls race on the same scope file, one update can be lost (no per-file lock around
  read-modify-write).
- If the only member of a settings object is removed, comments inside the braces are dropped (the object becomes `{}`
  or `{\n}`).
- On Windows, `scopeOf()` and the watcher path matching are case-sensitive, so a save or change event reported with
  different letter case is not recognised as a settings file.
- EditorConfig: a pathological glob with many `*` and `**` can take exponential time; it is only depth-limited.

#### Left
- The items in this entry's "Deferred to the hardening phase (ADR 0031)", marked as `m1/settings`'s.
- The consumers in this entry's Next (`m1/shell-nav` and the composition root).

### Slice record: `m1/diff-merge` (ADR 0019)

The slice kept no record in this log; this is its hand-off note, recorded at the merge. A lean slice of the
feature-first phase (ADR 0031): one squashed commit, 7851f95, on 6fb6826; the JGit-like early draft is not in its
history. Worktree `.claude\worktrees\m1-diff-merge`. (Merge note: merged into `main` as 88d75ac; the 2026-11-02
entry above.)

#### Done
- **frost::diff** (`src/diff`, layer text at rank 4, Qt-free): the histogram line diff (JGit's algorithm, rewritten,
  run the way git runs it) with a Myers fallback under the 2^22 work cap, git's classic slider compaction,
  intra-line refinement, a unified-diff renderer, and the three-way merge cores (diff3 chunking, the resolution
  model, conflict markers).
- **The cap regression is fixed exactly, without raising the cap:** the interner's partner path and histogram reuse
  across regions. `DefaultCap.*`, `Histogram.Reuse*` and `Interner.PartnerPathIsExact` are added, and the perf
  `CapScale` assertions are invariants now. ADR 0019 is updated.
- **Tests:** `diff_tests` (unit), `diff_git_tests` (the differential against `git diff --histogram --no-index`,
  integration), `diff_stress_tests`, `diff_perf_tests`, and the `diff_merge` fuzz target with its corpus replay.
- **Verification at 7851f95** (its own `-Quick`, on 6fb6826): wsl debug 497/497; win debug 528/531 with the two
  FrostProcess long-path failures of that old base (not this slice's code; `main` passes them).

#### Known bugs
- Very dense evenly spaced edits (for example every other line of a 10k-line file) and lightly edited files above
  roughly 300k lines per side (diff) or 250k (merge) still degrade under the default cap. This is by design (Q4,
  option (a)); results stay valid and merges stay sound.
- (Merge note: its other known bug, the two FrostProcess long-path failures, belonged to its base 6fb6826; `main`
  passes those tests, the Verification above.)

#### Left
- The items in this entry's "Deferred to the hardening phase (ADR 0031)", marked as `m1/diff-merge`'s.
- `m1/save-manager` builds on it (rank 5 or more for a target that links frost::storage and frost::diff).

### Slice record: `m1/editor-model` (ADR 0025)

The slice kept no record in this log; this is its hand-off note, recorded at the merge. A lean slice of the
feature-first phase (ADR 0031): one commit, 0b4aac1, on 877893b (`m1/display-map`). Worktree
`.claude\worktrees\m1-editor-model`. (Merge note: merged into `main` as b2a6b49; the 2026-11-02 entry above.)

#### Done
- **frost::text_editor** (`src/text/editor`, layer text, Qt-free; ADR 0025): the pure editor commands and
  frost::text::Editor, the driver that applies them to a Document and its DisplayMap. It depends on frost::text plus
  RE2 (with Abseil) and utf8proc from vcpkg; the library and its `find_package` calls are guarded by `if(NOT
  FROST_FUZZ)`. frost::text itself only gained `Snapshot::reversedChunks`.
- **Commands:** grapheme cluster and word navigation (emoji, flags, ZWJ, combining marks, CRLF), typing and smart
  keys with their undo grouping, line operations and comments, movement and selection (vertical through the
  DisplayMap, Go to Line, members through IOutlineProvider), find and replace (plain, case, whole word, regex,
  replace all as one undo step).
- **Tests:** `text_editor_tests` (unit), in `tests/text/editor`.
- **Verification at 0b4aac1** (its own `-Quick`): win debug 904/904, wsl debug 817/817, the checks ok.
- **A tooling note for agents:** the tool-call layer turns backslash-u and double-backslash sequences in tool input
  into literal characters, so a backslash-u escape written into a C++ file became a raw non-ASCII character, and
  Python heredocs given a double backslash received a single one. Use `char32_t{0x...}` or hex escapes in sources,
  and the Edit tool for exact replacements.

#### Known bugs
- `previousGraphemeBoundary` scans forward from the line start, or from at most 4 KiB back on longer lines. Inside a
  long run of regional indicators or a very long ZWJ or combining sequence that starts more than 4 KiB back, the
  boundary can be off by one cluster.
- Typing over a closer uses a stateless rule (the line's opener and closer or quote count). It can step over a closer
  the user did not auto-insert, or type a second one after manual edits.
- In a plain case-sensitive search, a pattern holding a bare LF can match the LF inside a CRLF, so the match starts
  between CR and LF.
- Case-insensitive plain search and whole word rely on RE2's simple case folding; full case folding (German sharp s,
  Turkish dotless i) is not done.
- A regex that can match a line break (Whole mode) copies the whole text into a `std::string` on every find, which is
  slow on very large files.

#### Left
- The items in this entry's "Deferred to the hardening phase (ADR 0031)", marked as `m1/editor-model`'s.
- `m1/editor-view` (in flight) binds it to the view; the orchestrator's decisions on its questions are in the merge
  section above.

### Slice record: `m1/syntax` (ADR 0023)

The slice kept no record in this log; this is its hand-off note, recorded at the merge. A lean slice of the
feature-first phase (ADR 0031): one squashed commit, 681c749, on e9c3214. Worktree `.claude\worktrees\m1-syntax`.
(Merge note: merged into `main` as b706290; the 2026-11-02 entry above.)

#### Done
- **Vendored tree-sitter 0.27.1** plus seven MIT grammars (C, C++, C#, CMake, JSON, Markdown, XML) under
  `third_party/`, pinned in `third_party/vendor.lock.json`, with our own highlight and outline queries.
- **frost::syntax** (`src/syntax`, layer syntax, Qt-free): SyntaxSession and SyntaxTree (incremental parsing on a
  worker, highlight spans, the member outline, enclosing ranges), the vendor-lock tooling (`asset_fetch.py`,
  licensecheck, frost-lint), ADR 0023, `REUSE.toml` and `NOTICE`.
- **Two bugs found in its verification, fixed:** tree-sitter keeps a pointer to the TSQueryCursorOptions it is given,
  and that struct lived on the stack of the query run's constructor (an access violation in the C++ outline); the
  options now live in the QueryRun, which cannot be copied or moved. On Linux, tree-sitter-xml's `common/scanner.h`
  could not find `tree_sitter/parser.h` (clang-cl had resolved it the MSVC way, through the including file's
  directory); each grammar's `src` directory is now on its include path.
- **Verification at 681c749** (its own `-Quick -Jobs 6`): win debug 1176/1176, wsl debug 1090/1090, format,
  frost_lint, licensecheck and featurecheck ok.
- **A tooling note for agents:** in this environment Python's `write_text` on Windows writes CRLF and the Git Bash
  heredoc collapses backslashes; edit files with `newline='\n'` and with scripts written to files, or tracked files
  can end up CRLF (`verify.sh` would then break in WSL).

#### Known bugs
- The outline name of a JSON key that contains an escape (for example `"a\nb"`) may be only one fragment: the
  pattern captures `string_content`, which the escape splits into several children. A key `""` has no outline item.
- The CMake outline recognises `add_library`, `add_executable` and `add_custom_target` only in lower or upper case,
  not mixed case: CMake command names are case-insensitive and `#any-of?` is exact.
- C++: a member function with no return type that is named by a plain identifier is classed as a constructor;
  conversion operators and other special cases are not distinguished further. Free functions declared with pointer
  or reference declarators deeper than one level do not appear in the outline.
- Markdown highlights cover block structure only (headings, lists, quotes, code blocks, link definitions); emphasis,
  inline code and links inside paragraphs need the inline grammar.
- Highlights and the outline report `complete=false` until the language's queries finish compiling on the worker;
  the owner sees them after the next `poll()`.

#### Left
- The items in this entry's "Deferred to the hardening phase (ADR 0031)", marked as `m1/syntax`'s.
- The consumers in this entry's Next (the editor's SyntaxSession wiring).

### Slice record: `m1/verify-tooling` (ADR 0027)

The slice kept no record in this log; this is its hand-off note, recorded at the merge. A lean slice of the
feature-first phase (ADR 0031): 2e286e0, on top of 072dd89 (`tools/perf.ps1`), d6e14db and 59cf9c0, on 5f377e7; the
WIP commit bfd769a is squashed into 2e286e0. Worktree `.claude\worktrees\m1-verify-tooling`. (Merge note: merged into
`main` as 08b92fd; the 2026-11-02 entry above.)

#### Done
- **Parallel Windows ctest** (`-j`, `-TestJobs`) with no error boxes from tests (`--interactive-debug-mode 0`).
- **Isolation defaults by kind label** in `frost_add_test` (integration: `RESOURCE_LOCK frost_desktop`; perf:
  `RUN_SERIAL`; `RUN_SERIAL`, `RESOURCE_LOCK` and `PROCESSORS` keywords) and `mod.<directory>` module labels through
  `frost_add_test_directory`, with configure guards for both.
- **The WSL PATH filter** that removes the FindOpenGL configure cost (the F2 item of the entry "M0 decisions").
- **clang-tidy and the TSan quick leg** behind off-by-default switches (`-Tidy`, `-TsanQuick`), `tools/perf.ps1`
  and the B28 harness, and ADR 0027.
- **Measured:** the Windows Debug ctest from 135.3 s serial to 52.9 s at `-j 6`; the Linux re-configure from 30.45 s
  to 1.35 s.
- **Verification at 2e286e0** (its own `-Quick`, on 5f377e7): win debug 488/488, wsl debug 408/408, the checks ok.

#### Known bugs
- The cause of the 0xc0000142 start failures is unknown and they may recur. They now show up as failed tests in the
  log instead of boxes on the desktop.
- Its merge hazards (several labels, `add_subdirectory` of the newer test directories, `ui_native_tests` without a
  lock) are resolved in the merge (the merge section above).

#### Left
- The items in this entry's "Deferred to the hardening phase (ADR 0031)", marked as `m1/verify-tooling`'s.
- The orchestrator's decisions on its questions are in the merge section above; it asks the user nothing.

## 2026-11-01: M1 in progress

`main` has M1's first ten slices, the switch to the feature-first phase, the W1 plan and W1's first two slices, each
merged with `git merge --no-ff` in the main worktree under D23. `m1/piece-tree` at 6fb6826 (merge 455bb76),
`m1/input-keymap` at c78db87 (merge 3db37c5), `m1/undo-anchors` at 7ae2ab5 (merge 3163d0b) and `m1/theme-icons` at
73a5143 (merge 94ed47d) merged after the slice's independent reviews. `m1/process-feature-first` at d5f4082 (merge
5612d23) and `m1/storage` at 39837c1 (merge e9c3214) are the first feature-first batch (ADR 0031): a slice merges
after its own `-Quick`, and each batch gets one `-Quick` of the merged tree. The second batch is `plan/w1` at 43ee979
(merge b7ce4fb), which puts W1, the work-ready build, before the rest of U1 (ADR 0032), and `m1/io-reactor-watch` at
e0eaf75 (merge 4cce4c8). The third batch is `m1/encodings` at ab77994 (merge 6455c2b). The fourth batch is
`m1/keymap-de` at 8f80e22 (merge 9ca6a04), `m1/display-map` at 877893b (merge b36c089) and `w1/project-sln` at 15ba653
(merge dcfd9ae). The fifth batch is `w1/build-msbuild` at 111aad0 (merge afa8a35) and `m1/crash-diag` at 4ef7ae3
(merge 3de145c). The slice records follow this entry's sections as subsections, newest first: `m1/crash-diag`'s,
`w1/build-msbuild`'s, `w1/project-sln`'s, `m1/display-map`'s, `m1/keymap-de`'s, `m1/encodings`'s,
`m1/io-reactor-watch`'s, `m1/storage`'s, `m1/theme-icons`'s, `m1/undo-anchors`'s and `m1/input-keymap`'s, written
from their hand-off notes (none of these branches kept a record in this log), then `m1/piece-tree`'s two, kept as the
branch wrote them. Merge notes in them mark what has changed since.

### Done

#### Merge of `w1/build-msbuild` (afa8a35)
- **The merge** (afa8a35) of `w1/build-msbuild` (111aad0) into `main` at 023f354: frost::build, W1's MSBuild
  discovery, build driver and diagnostics parser; the slice record below says what they hold. ADR 0034 (no new
  dependency); the number is unchanged and no other branch uses it. `w1/build-service` (still running, on
  `w1/project-sln` 15ba653) merges 111aad0 inside its branch, so merging 111aad0 into `main` now keeps that later
  merge trivial.
- **One conflict**, resolved so that both sides' intent survives: `tests/CMakeLists.txt` adds `main`'s
  `tests/project` and the slice's `tests/build`, in that order. `src/CMakeLists.txt` merged without conflict:
  `build` follows the `NOT FROST_FUZZ` block of storage and project, since it depends only on io, so fuzz trees now
  build it too (neither fuzz tree was built). The `build` layer rank (7) was already in `cmake/FrostLayers.cmake`.
  `ErrorCode::Untrusted` is appended after `Internal`, so existing values keep their numbers. `git diff --check`
  flags only the fixture's `Tiny.sln`, which is CRLF on purpose (`tests/**/fixtures/**` is `-text`).
- **Orchestrator decisions** (implemented in `w1/build-service`, still running): build output is forced to English
  (`DOTNET_CLI_UI_LANGUAGE=en-US`, `VSLANG=1033`) so the error list is reliable; after a build only build
  infrastructure is ended (MSBuild nodes, mspdbsrv, VBCSCompiler), and programs that a post-build step started keep
  running, as in Visual Studio.
- **The build after the merge commit:** `night.py build-gate` (no lock, 37.2 GB commit free) and `cmake --build
  --preset win-clangcl-debug -j 8` (CMake re-ran on its own): exit 0, 384 steps (the new ErrorCode value rebuilt
  every target), no compiler warning (only Qt's own "No qtpaths executable found" configure notice).

#### Merge of `m1/crash-diag` (3de145c)
- **The merge** (3de145c) of `m1/crash-diag` (4ef7ae3) into `main` at afa8a35: frost::diag (crash minidumps
  through crashpad, frost::log, the UI stall watchdog and freeze reports, the self-tests and retention) and its
  wiring in `src/app`; the slice record below says what they hold. ADR 0022 (crashpad, cpptrace and spdlog through
  vcpkg, crashpad built by the pinned clang-cl from overlay ports); the number is unchanged and no other branch
  uses it (`main`'s ADRs after 0010 are now 0011 to 0018, 0020, 0022, 0026 and 0030 to 0034). The slice ran on
  5f377e7, the piece-tree merge, the oldest base of any slice merged so far; 4ef7ae3 replaces the WIP commit
  be509f2 saved before the PC restart.
- **Seven conflicts**, each resolved so that both sides' intent survives:
  - `src/io/src/process_posix.cpp`: `main` moved the body of `launch()` into `spawnPosixChild`, which `launch()`
    and `launchAsync()` share (ADR 0020). The slice's `ProcessSpec::posixInheritedFds` staging
    (`F_DUPFD_CLOEXEC` copies at or above 3 + k, `dup2` to 3 + i, `closefrom` from the first unpassed
    descriptor) moves into `spawnPosixChild` unchanged, so both paths pass the descriptors. `process.hpp` and the
    validation in `process_common.cpp` merged without conflict; the Windows launcher and the scripted launcher
    reject a non-empty list through `validateProcessSpec`.
  - `src/CMakeLists.txt` and `tests/CMakeLists.txt`: `main`'s input, storage, project and build and the slice's
    `diag` (under `NOT FROST_FUZZ`; rank 8, so after build) are all kept.
  - `vcpkg.json`: asio, cpptrace, crashpad, curl (Linux only, no default features), gtest, pugixml, spdlog (no
    default features), sqlite3 and xxhash, in name order.
  - `REUSE.toml`: the slice's table for its own `frost-getopt.patch` (Apache-2.0, FrostIDE) follows the
    `third_party/vcpkg-ports/**` table it overrides; `main`'s asset tables follow, so the `tests/ui/goldens/**`
    table is still the last one, as its comment says. No other path matches two of these tables.
  - `tests/features/matrix.json`: row I2 keeps `main`'s `in-progress` (storage); row I3 (crash and freeze
    reporting) takes the slice's `in-progress` with its five acceptance tests.
  - `tests/tools/CMakeLists.txt`: `main`'s `asset_fetch` suite and the slice's `symbolize` suite are both
    registered, and the header comment names both.
  - Merged without conflict: the root `CMakeLists.txt` (`find_package` of crashpad, cpptrace and spdlog under `NOT
    FROST_FUZZ`, after storage's and asio's), `CMakePresets.json` (`VCPKG_OVERLAY_PORTS`, which storage had added
    with the same value), `third_party/vcpkg-ports` (crashpad, cpptrace and vcpkg-tool-gn next to sqlite3),
    `cmake/FrostCompilerOptions.cmake` (`-Wl,--build-id=sha1` on Linux), `src/core` (frost::log and
    `Violation::terminating`), `src/app`, `tests/app`, `tests/core`, `tests/io`, and the `-Full`-only symbolize
    step in `tools/verify.ps1` and `tools/verify.sh`.
- **One of the slice's known bugs no longer applies:** `REUSE.toml`'s comment on `third_party/vcpkg-ports` names
  ADR 0014, which was not on the slice's base; it is on `main`, whose identical table the merge keeps.
- **Orchestrator decisions on the slice's questions** (conservative): crashpad's public-domain getopt is replaced
  by FrostIDE's own clean-room Apache-2.0 `getopt_long`, written from the POSIX specification and the glibc manual;
  no WER registry writes for `__fastfail` crashes (a documented gap); on Linux the process is non-dumpable and the
  minidump is still written; no crash handler when elevated; the 10^9-byte retention cap is fine; adding the handler
  pipe to PLAN.md 5.2 and to M2's listener enumeration is deferred (below). ADR 0022's text records the slice's
  choices; these decisions are recorded here.
- **The build after the merge commit:** `night.py build-gate` (no lock, 37.4 GB commit free) and `cmake --build
  --preset win-clangcl-debug -j 8` (CMake re-ran on its own; vcpkg built crashpad from the overlay port in about
  2 min with the pinned clang-cl and restored cpptrace, spdlog, zlib and the GN helper ports from the binary cache).
  It stopped at step 324 of 404 on the merge's one breakage: `main`'s `frost::io::IFileSystem` gained the pure
  virtual `listDirectoryWithDiagnostics` (ADR 0020), which was not on the slice's base, so the test double
  `LinkingFs` in `tests/diag/retention_test.cpp` was abstract (`-Wabstract-final-class`, an error under /WX).
- **The fix** (4d42a50): `LinkingFs` forwards `listDirectoryWithDiagnostics` to MemFs and adds its link entries
  as `listDirectory()` does, through one shared helper; no test, budget or warning changes. The rebuild after it:
  exit 0, 99 steps, no compiler warning.

#### Verification (batch, merged tree 79512d6)
- Before the batch run: the Windows Debug build after each merge and after the build fix (above).
- **The first run** of `tools\verify.ps1 -Quick -Jobs 8`, on 4d42a50 (with this record uncommitted) through
  `run_hidden_nobox.py` (a hidden desktop; no window opened on it), after `night.py build-gate` (no lock, 34.9 GB
  commit free), 674.7 s, exit 1: `win debug 1665/1671 (5 skipped)` with one failure,
  `FrostProcess.AppDllImportsOnlyAllowedDlls` (`m1/crash-diag`). The WSL leg (1564/1570, 6 skipped) and the checks
  passed.
- **The cause:** the test required `frost_app.dll` to have no delay imports, which held on the slice's base. On
  `main`, frost_io delay-loads ws2_32.dll into every binary that links it (`src/io/CMakeLists.txt`, ADR 0020:
  asio's Windows backend references Winsock, and `reactor.cpp`'s guard keeps the DLL from ever loading), and the
  slice's wiring links frost_io into `frost_app.dll` for the crash handler's IProcessLauncher, so the DLL has one
  delay import, `WS2_32.dll`.
- **The fix** (79512d6), so that both intents survive: the test lists every delay descriptor (a new helper,
  `delayImportedDlls`) and requires each to be ws2_32.dll. The old check looked at the first descriptor only, so
  any other delay-loaded DLL still fails, and more strictly than before. ws2_32.dll is a System32 KnownDLL (it is in
  this PC's KnownDLLs list), so where it would load from does not depend on frost's image path, which is the ADR
  0012 concern the test states; `FileWatcherWindows.WinsockIsNeverLoaded` checks that it never loads. The
  launcher's own check (`LauncherImportsOnlyKernel32`, no delay imports) is unchanged. After the rebuild,
  `frost_process_tests` `AppDll*` and `Launcher*` passed 7/7 on a hidden desktop.
- **The second run**, on 79512d6 (with this record uncommitted), after `night.py build-gate` (no lock, 35.3 GB
  commit free), 488.0 s, exit 0. Windows ran its Debug leg and the checks; WSL ran `tools/verify.sh` in the ext4
  mirror (`~/frost-src-e235f3842261`):
  `Verified: win debug 1666/1671 (5 skipped), wsl debug 1564/1570 (6 skipped), wsl licensecheck ok, format ok,
  frost_lint ok, licensecheck ok, featurecheck ok, tidy not-run` (frost-lint 1132 files; licensecheck 27 packages on
  Windows, 23 on WSL). No test failed. The test steps took 255.1 s (Windows) and 176.0 s (WSL). For its last
  three minutes another agent's `-Quick` (`w1/build-service`, in its own worktree) ran at the same time.
- **The six MSBuild integration tests** (label `msbuild`) ran in the Windows leg against VS 2022 Build Tools 17.14,
  5.0 s together.
- **The skips:** on Windows the four `WatcherPerf` tests (outside optimised, unsanitised builds) and
  `PollingWatcher.DirectorySymlinksAreNotFollowed` (creating a directory symlink fails for this account), as in the
  last batch; `LayoutOs.UsLayoutEqualsTheSimulatedTable` ran and passed again. On WSL the four `WatcherPerf` tests,
  `OsError.ErrnoTextStaysEnglishUnderATranslatedLocale` (no translated locale) and, new,
  `CrashpadReporter.PipeThatNeverAppearsTimesOutAndStopsTheHandler`, which is Windows-only (the slice's own WSL
  skip).
- **No test was lost in the two merges.** Against the fourth batch (win debug 1525, wsl debug 1436) the tree adds
  146 tests on Windows and 134 on WSL. That is what the two slices added over their bases: `w1/build-msbuild` 52 and
  43 (1186 and 1091 at 111aad0, against 1134 and 1048 at e9c3214) and `m1/crash-diag` 94 and 91 (579 and 496 at
  4ef7ae3, against 485 and 405 at 5f377e7).
- `-Quick` builds no ASan, TSan or fuzz tree, and `-Full`'s new symbolize step did not run. Fuzz trees build `src`
  without storage, project, diag and the UI, so the merges add frost::build, `ErrorCode::Untrusted` and
  `ProcessSpec::posixInheritedFds` to them; neither fuzz tree was built. The slices' sanitizer, fuzz, stress and
  `-Full` runs are in "Deferred to the hardening phase (ADR 0031)", with `-Full` of `main`.

#### Merge of `m1/keymap-de` (9ca6a04)
- **The merge** (9ca6a04) of `m1/keymap-de` (8f80e22) into `main` at abc014c: every default shortcut of the
  built-in IntelliJ-compatible keymap is reachable on de-DE; the slice record below says what it holds. ADR 0030;
  the number is unchanged and no other branch uses it. The slice also adds a pointer to ADR 0030 in ADR 0016's
  user decisions. 8f80e22 replaces the WIP commit a2b2570 saved before the PC restart.
- **No conflicts.** `tests/features/matrix.json` merged on its own: row 227's (keymaps) acceptance test is `ctest -R
  ^(IntelliJKeymap|KeymapReachability)\.`, as on the branch.
- **A behaviour change on Windows de-DE:** Ctrl+- was Fold Collapse and is now Comment Line (Ctrl+Shift+- Comment
  Block); Fold Collapse moves to Ctrl+ß and Ctrl+Num-. This is JetBrains' documented Linux behaviour, so Windows
  and Linux now agree (ADR 0030; reversible in one rule). Whether Comment Line should be Ctrl+# instead is asked
  under Questions for the user.
- **The build after the merge commit:** `night.py build-gate` (no lock, 39.0 GB commit free) and `cmake --build
  --preset win-clangcl-debug -j 8` (CMake re-ran on its own): exit 0, 79 steps, no compiler warning.

#### Merge of `m1/display-map` (b36c089)
- **The merge** (b36c089) of `m1/display-map` (877893b) into `main` at 9ca6a04: frost::text::DisplayMap; the slice
  record below says what it holds. ADR 0026; the number is unchanged and no other branch uses it. Like ADR 0031
  and 0032, ADR 0026 cites ADR 0029 (decision 9, the layer order), which is still only on `plan/thin-path`.
- **One conflict**, resolved so that both sides' intent survives: `src/text/CMakeLists.txt`. `frost::text` builds
  `main`'s anchor, document and undo-tree sources (ADR 0017) and codec sources with the per-OS `codec_win.cpp` or
  `codec_posix.cpp` (ADR 0018) together with the slice's `text_shaper.cpp` and four `display_*.cpp` sources, in
  one name-ordered list. The header comment describes ADR 0013, 0017, 0018 and 0026; its `TODO(M1)` keeps only
  `m1/large-file`. `tests/text/CMakeLists.txt` merged without conflict: `text_tests` gains `text_shaper_test.cpp`
  and `display_map_test.cpp`, next to the encodings executables.
- **The build after the merge commit:** `night.py build-gate` (no lock, 35.8 GB commit free) and `cmake --build
  --preset win-clangcl-debug -j 8` (CMake re-ran on its own): exit 0, 34 steps, no compiler warning (only Qt's own
  "No qtpaths executable found" configure notice).

#### Merge of `w1/project-sln` (dcfd9ae)
- **The merge** (dcfd9ae) of `w1/project-sln` (15ba653) into `main` at b36c089: frost::project, W1's static
  `.sln`, `.slnx`, `.vcxproj` and `.vcxproj.filters` readers, SolutionModel and the trust store; the slice record
  below says what they hold. ADR 0033 (pugixml 1.16, MIT, from the vcpkg baseline, PRIVATE to `frost_project`);
  the number is unchanged and no other branch uses it (`main`'s ADRs after 0010 are now 0011 to 0018, 0020, 0026,
  0030, 0031, 0032 and 0033). ADR 0034 (`w1/build-msbuild`) is not on any branch yet. (Merge note: it came with
  `w1/build-msbuild`'s merge afa8a35, above.)
- **No conflicts.** The root `CMakeLists.txt` finds pugixml next to SQLite and xxHash under `NOT FROST_FUZZ`;
  `src/CMakeLists.txt` adds `project` under the same guard as `storage` (fuzz trees install no vcpkg ports);
  `tests/CMakeLists.txt` adds `tests/project` after `tests/storage`; `vcpkg.json` lists asio 1.32.0, gtest 1.18.0,
  pugixml 1.16, sqlite3 3.54.1 and xxhash 0.8.4, in name order. The `project` layer rank (6) was already in
  `cmake/FrostLayers.cmake`. `git diff --check` flags only the fixture's CRLF files (`App.vcxproj`,
  `App.vcxproj.filters`, `SdkApp.sln`), which are CRLF on purpose; `tests/**/fixtures/**` is `-text`.
- **Orchestrator decision on the slice's trust question:** the trust file location
  (`%LOCALAPPDATA%\FrostIDE\data\trusted-roots.txt`, XDG on Linux) is fine until M2's settings.
- **The build after the merge commit:** `night.py build-gate` (no lock, 34.1 GB commit free) and `cmake --build
  --preset win-clangcl-debug -j 8` (CMake re-ran on its own; vcpkg installed pugixml 1.16): exit 0, 35 steps, no
  compiler warning (only Qt's own "No qtpaths executable found" configure notice).

#### Verification (batch, merged tree dcfd9ae)
- Before the batch run: the Windows Debug build after each of the three merges (above).
- `tools\verify.ps1 -Quick -Jobs 8` on dcfd9ae (with this record uncommitted) through `run_hidden_nobox.py` (a hidden
  desktop; no window opened on it), after `night.py build-gate` (no lock, 33.5 GB commit free), 510.3 s, exit 0.
  Windows ran its Debug leg and the checks; WSL ran `tools/verify.sh` in the ext4 mirror (`~/frost-src-e235f3842261`):
  `Verified: win debug 1520/1525 (5 skipped), wsl debug 1431/1436 (5 skipped), wsl licensecheck ok, format ok,
  frost_lint ok, licensecheck ok, featurecheck ok, tidy not-run` (frost-lint 1029 files; licensecheck 19 packages on
  Windows, 14 on WSL). No test failed. The test steps took 265.5 s (Windows) and 175.1 s (WSL).
- **The skips are the earlier batches' minus one:** on both OSes the four `WatcherPerf` tests (outside optimised,
  unsanitised builds); on Windows `PollingWatcher.DirectorySymlinksAreNotFollowed` (creating a directory symlink
  fails for this account); on WSL `OsError.ErrnoTextStaysEnglishUnderATranslatedLocale` (no translated locale).
  `LayoutOs.UsLayoutEqualsTheSimulatedTable`, which skipped in the last two batch runs and in `m1/keymap-de`'s own
  run, ran and passed this time (the active keyboard layout was en-US). Every test of the three slices ran.
- **No test was lost in the three merges.** Against the encodings merge (win debug 1454, wsl debug 1365) the tree
  adds 71 tests on Windows and 71 on WSL. That is what the three slices added over their bases:
  `m1/keymap-de` 10 on each OS (764 and 677 at 8f80e22, against 754 and 667 at 0110eff), `m1/display-map` 24 on
  each OS (856 and 769 at 877893b, against 832 and 745 at 2fef6ee) and `w1/project-sln` 37 on each OS (1171 and
  1085 at 15ba653, against 1134 and 1048 at e9c3214).
- `-Quick` builds no ASan, TSan or fuzz tree. Fuzz trees build `src` without storage, project and the UI, so the
  merges add the display map (`src/text`) and the layout rule 3.6 (`src/input`) to them; neither fuzz tree was
  built. The slices' sanitizer, fuzz, stress and Release runs are in "Deferred to the hardening phase (ADR 0031)",
  with `-Full` of `main`.

#### Merge of `m1/encodings` (6455c2b)
- **The merge** (6455c2b) of `m1/encodings` (ab77994) into `main` at 767312b: frost::text's load and save codec
  pipeline (22cbc80) and the fixes from the slice's two reviews (ab77994); the slice record below says what they
  hold. ADR 0018; the number is unchanged and no other branch uses it (`main`'s ADRs after 0010 are now 0011 to
  0018, 0020, 0031 and 0032). `tests/features/matrix.json` merged on its own: row 60 (encodings, BOM, EOL) is
  `in-progress` with `EncodingRoundTrip.FixturesByteExact` as its acceptance test, as on the branch.
- **Four conflicts**, each in a CMake list and each resolved so that both sides' intent survives:
  - `src/text/CMakeLists.txt`: `main`'s anchor, anchor-set, selection, document and undo-tree sources (ADR 0017)
    and the slice's codec, detection, line-separator and text-file sources with its per-OS `codec_win.cpp` or
    `codec_posix.cpp` (ADR 0018) are all built, in one name-ordered list. The header comment describes both ADRs;
    its `TODO(M1)` keeps only `m1/large-file`, since the undo and anchor work it also named is on `main`.
  - `tests/text/CMakeLists.txt`: the header comment lists `main`'s undo and anchor additions to `text_tests`,
    `text_stress_tests` and `text_perf_tests` and the slice's four `text_encoding_*` executables; the test targets
    themselves merged without conflict.
  - `tests/text/support/CMakeLists.txt`: `frost_text_test_support` keeps `main`'s UndoOracle and UndoDriver (and
    their private include of `src/text/src`); the slice's `frost_text_encoding_test_support` sits next to it. The
    header comment describes both libraries.
  - `tests/fuzz/CMakeLists.txt`: `main`'s `io_ignore_rules` target (ADR 0020) and the slice's `text_decode` target
    and its corpus are both registered; the header comment lists all three fuzz targets.
- **The FrostProcess failures that the slice's verification lists as known no longer apply.** It ran on its base
  6fb6826, which predates `m0/longpath`, so `FrostProcess.RunsFromPathLongerThanMaxPath` and
  `FrostProcess.PlatformPluginPathBoundary` fail there. `main` has the E1 launcher (ADR 0012); the merged tree's
  results are below.
- **Orchestrator decisions on the slice's questions** (conservative, matching Visual Studio):
  - Invalid UTF-8 keeps the lossless legacy fallback (the system ANSI page on Windows, 1252 on Linux; the status
    bar offers "Reload in UTF-8"), not VS Code-style U+FFFD (ADR 0018 D7's open question).
  - Files with no line break get CRLF on Windows and LF on Linux (D9, until `m1/settings`), and 1252 as the Linux
    legacy candidate is fine (D14's questions for `m1/settings`).
  - No upstream TSan report about the gconv false positive for now (deferred, below).
  - ADR 0018's text still calls these open; the decisions are recorded here.
- **The build after the merge commit:** `night.py build-gate` (no lock, 35.4 GB commit free) and `cmake --build
  --preset win-clangcl-debug -j 8` (CMake re-ran on its own): exit 0, 59 steps, no compiler warning (only Qt's own
  "No qtpaths executable found" configure notice).

#### Verification (batch, merged tree 6455c2b)
- Before the batch run: the Windows Debug build after the merge (above).
- `tools\verify.ps1 -Quick -Jobs 8` on 6455c2b (with this record uncommitted) through `run_hidden_nobox.py` (a
  hidden desktop; no window opened on it), after `night.py build-gate` (no lock, 37.8 GB commit free), 583.6 s,
  exit 0. Three other agents' `-Quick` runs (`w1/project-sln`, `w1/build-msbuild`, `m1/display-map`, in their own
  worktrees and WSL mirrors) ran at the same time, so the timings are not comparable with earlier batches. Windows
  ran its Debug leg and the checks; WSL ran `tools/verify.sh` in the ext4 mirror (`~/frost-src-e235f3842261`):
  `Verified: win debug 1448/1454 (6 skipped), wsl debug 1360/1365 (5 skipped), wsl licensecheck ok, format ok,
  frost_lint ok, licensecheck ok, featurecheck ok, tidy not-run` (frost-lint 961 files; licensecheck 18 packages on
  Windows, 13 on WSL). No test failed. The test steps took 346.8 s (Windows) and 172.4 s (WSL).
- **The skips are the previous batch's:** on both OSes the four `WatcherPerf` tests (outside optimised, unsanitised
  builds); on Windows `PollingWatcher.DirectorySymlinksAreNotFollowed` and `LayoutOs.UsLayoutEqualsTheSimulatedTable`
  (the active keyboard layout was again not en-US); on WSL `OsError.ErrnoTextStaysEnglishUnderATranslatedLocale`.
  None of them is in `m1/encodings`' tests, which all ran.
- **No test was lost in the merge.** Against the io merge (win debug 1304, wsl debug 1216) the tree adds 150 tests on
  Windows and 149 on WSL, exactly the slice's `-Quick` tests: `text_encoding_tests` 142 on Windows and 141 on WSL
  (one case is Windows-only), `text_encoding_integration_tests` 3, `text_encoding_perf_tests` 4 and
  `fuzz_replay.text_decode` 1. `text_encoding_stress_tests` (2 tests, label stress) is not in `-Quick`.
- `-Quick` builds no ASan, TSan or fuzz tree. The merge adds the `text_decode` fuzz target, whose corpus replay
  ran; no fuzz tree was built. The slice's sanitizer, fuzz, stress and Release perf runs are in "Deferred to the
  hardening phase (ADR 0031)", with `-Full` of `main`.

#### W1, the work-ready build (ADR 0032)
- **Plan:** W1, the work-ready build, comes before the rest of U1 (ADR 0032; the user's requirement statement of
  2026-11-01). W1: open `.sln`/`.slnx`, a Solution Explorer from static `.sln`/`.slnx`/`.vcxproj`/`.filters`
  readers, edit and save, Build/Rebuild/Clean through the installed MSBuild with Configuration|Platform, Save All
  before build, a trust prompt, build output, and an error list with click-to-jump and editor marks. Then clangd
  live diagnostics, navigation and completion, then the rest of U1. Docs only.
- **Lean slices running:** `w1/project-sln` (ADR 0033) and `w1/build-msbuild` (ADR 0034). Neither number is on
  `main` or on another branch yet; both slices are still at their base e9c3214. (Merge notes: `w1/project-sln`
  finished at 15ba653 and merged as dcfd9ae, above, with ADR 0033, and `w1/build-msbuild` finished at 111aad0 and
  merged as afa8a35, above, with ADR 0034.)
- **ADR 0032 cites ADR 0029** (the thin path), which is still only on `plan/thin-path`, as ADR 0031 does (below).
  No other ADR uses 0032.

#### Merge of `plan/w1` (b7ce4fb)
- **The merge** (b7ce4fb) of `plan/w1` (43ee979) into `main` at 5a754de: ADR 0032. Docs only, no conflicts. The
  number is unchanged and no other branch uses it (`main`'s ADRs after 0010 are now 0011 to 0017, 0031 and 0032).
- **The slice's verification at 43ee979:** frost_lint ok; docs only, no build.

#### Merge of `m1/io-reactor-watch` (4cce4c8)
- **The merge** (4cce4c8) of `m1/io-reactor-watch` (e0eaf75) into `main` at b7ce4fb: frost::io's asynchronous half
  (the slice record below says what it holds). ADR 0020; the number is unchanged and no other branch uses it
  (`main`'s ADRs after 0010 are now 0011 to 0017, 0020, 0031 and 0032). The slice also amends ADR 0002 (a
  comment-only edit of `scheduler.hpp`) and ADR 0003.
- **Two conflicts**, each resolved so that both sides' intent survives:
  - The root `CMakeLists.txt`: `main`'s `find_package` of unofficial-sqlite3 and xxHash under `NOT FROST_FUZZ` (ADR
    0014) and the slice's `find_package(asio CONFIG)` with its fatal messages (fuzz trees use the headers the normal
    preset installed; ADR 0020) are both kept, storage's block first.
  - `vcpkg.json`: the dependencies are asio 1.32.0, gtest 1.18.0, sqlite3 3.54.1 (no default features,
    `omit-load-extension`) and xxhash 0.8.4, in name order.
  - Merged without conflict: `src/io` (the reactor, the watchers, async pipes, the ignore rules and the scan),
    `tests/io/CMakeLists.txt`, `tests/cmake` (the `io_no_static_init` check), `tests/fuzz/CMakeLists.txt` (the
    `io_ignore_rules` target and its corpus) and `tests/support/watch_mirror.hpp`. `tests/storage`, which uses
    `IProcessLauncher` for its crash-consistency child, built unchanged against the slice's `process.hpp`.
- **Orchestrator decisions on the slice's questions:** Phase B (async child pipes, the gitignore matcher and
  `scanTree` for `m1/shell-nav`) stays in this slice; asio's static initialisers (pinned by `io_no_static_init`)
  and the delay-loaded ws2_32 guard are accepted; `WorkingDirectoryBeyondMaxPath` now compares the child's working
  directory by identity (volume serial plus FileId) instead of by string, because the child may see the 8.3
  spelling. That checks the same thing at least as strictly, so it is not a weakening.
- **The build after the merge commit:** `night.py build-gate` (no lock, 39.3 GB commit free), `cmake --preset
  win-clangcl` (vcpkg installed asio 1.32.0) and `cmake --build --preset win-clangcl-debug -j 8`: exit 0, 226
  steps, no compiler warning (only Qt's own "No qtpaths executable found" configure notice).

#### Verification (batch, merged tree 4cce4c8)
- Before the batch run: `git diff --check` clean, and the Windows Debug build after the io merge (above). The
  `plan/w1` merge is docs only, so it got no build of its own.
- `tools\verify.ps1 -Quick -Jobs 8` on 4cce4c8 (with this record uncommitted) through `run_hidden_nobox.py` (a
  hidden desktop; no window opened on it), after `night.py build-gate` (no lock, 36.3 GB commit free), 469.5 s,
  exit 0. Windows ran its Debug leg and the checks; WSL ran `tools/verify.sh` in the ext4 mirror
  (`~/frost-src-e235f3842261`): `Verified: win debug 1298/1304 (6 skipped), wsl debug 1211/1216 (5 skipped), wsl
  licensecheck ok, format ok, frost_lint ok, licensecheck ok, featurecheck ok, tidy not-run` (frost-lint 870 files;
  licensecheck 18 packages on Windows, 13 on WSL). No test failed. The test steps took 231.5 s (Windows) and 157.9 s
  (WSL).
- **The skips are the slice's own five on each OS, plus one from the environment on Windows:**
  - Both OSes: the four `WatcherPerf` tests skip outside optimised, unsanitised builds (`kAssertBudgets`), as the
    slice's run did; their reports are in "Deferred to the hardening phase (ADR 0031)".
  - Windows: `PollingWatcher.DirectorySymlinksAreNotFollowed` (creating a directory symlink fails for this
    account). WSL: `OsError.ErrnoTextStaysEnglishUnderATranslatedLocale` (no translated locale is installed).
  - Windows only, new in this run: `LayoutOs.UsLayoutEqualsTheSimulatedTable` (`tests/input`, untouched by this
    batch) skips when the active keyboard layout is not en-US (00000409), as it was during this run. It ran and
    passed in every earlier record.
- **No test was lost in the two merges.** Against the storage merge (win debug 1134/1134, wsl debug 1048/1048), the
  tree adds 170 tests on Windows and 168 on WSL. That is what `m1/io-reactor-watch` added over its base 0110eff
  (924 and 835 at e0eaf75, against the input-keymap tree's 754 and 667). `plan/w1` is docs only.
- `-Quick` builds no ASan, TSan or fuzz tree. The merge adds asio to fuzz trees (through the normal tree's installed
  headers) and the `io_ignore_rules` fuzz target; neither fuzz tree was built. Sanitizer and fuzz runs of the io
  slice are in "Deferred to the hardening phase (ADR 0031)", with `-Full` of `main`.

#### The feature-first phase (ADR 0031)
- **Process:** the feature-first phase until U1 (ADR 0031, the user's decision of 2026-11-01). One agent per slice,
  simple functional tests, `-Quick`, batch merges. Design critics, independent reviews, sanitizers, fuzzing, stress
  runs, perf gates, goldens and `-Full` move to a hardening phase after U1. CLAUDE.md's definition of done and
  PLAN.md 6.7 point to it. Docs only. Existing tests, budgets and warnings are not weakened; what each slice skips
  goes to this entry's "Deferred to the hardening phase (ADR 0031)" list.
- **ADR 0031 cites ADR 0029** (the thin path to U1, the M4 exit), which is not on `main` yet: it is on
  `plan/thin-path` (acf560a, 4d18dd5). The number is the branch's own; no other ADR uses it.
- **The in-flight M1 slices were saved before the PC restart** as local WIP commits (feature-first phase,
  unverified, not pushed): `m1/syntax` (3c86bd1), `m1/keymap-de` (a2b2570), `m1/io-reactor-watch` (e7daf37),
  `m1/crash-diag` (be509f2), `m1/verify-tooling` (bfd769a), `m1/encodings` (0893943) and `m1/diff-merge`
  (4d14df6). `m1/display-map` had nothing to save: its branch has no commit of its own yet (it is at 2fef6ee). Lean
  agents are finishing them, one per slice; each merges in a later batch after its own `-Quick`. (Merge notes:
  `m1/io-reactor-watch` finished at e0eaf75 and merged as 4cce4c8, `m1/encodings` finished at ab77994 and merged as
  6455c2b, `m1/keymap-de` finished at 8f80e22 and merged as 9ca6a04, `m1/display-map` finished at 877893b and
  merged as b36c089, and `m1/crash-diag` finished at 4ef7ae3 and merged as 3de145c, all above.)

#### Merge of `m1/process-feature-first` (5612d23)
- **The merge** (5612d23) of `m1/process-feature-first` (d5f4082) into `main` at 94ed47d: ADR 0031 and its pointers
  in CLAUDE.md (definition of done, working agreement) and PLAN.md 6.7. Docs only, no conflicts. ADR 0031; the
  number is unchanged and no other ADR on `main` uses it.
- **The slice's verification at d5f4082:** frost_lint ok, `git diff --check` clean; docs only, no build.

#### Merge of `m1/storage` (e9c3214)
- **The merge** (e9c3214) of `m1/storage` (39837c1) into `main` at 5612d23: frost::storage on SQLite 3.54.1 and
  xxHash 0.8.4 (ae718c4), the fixes from the slice's two reviews (4472c64), which an independent re-review
  approved, and the documentation of its one low item (39837c1); the slice record below says what they hold. ADR
  0014; the number is unchanged and no other ADR on `main` uses it (`main`'s ADRs after 0010 are now 0011 to 0017
  and 0031).
- **Three conflicts**, each resolved so that both sides' intent survives:
  - `REUSE.toml`: both sides added tables after the generic Apache-2.0 rules. `main`'s pinned-asset tables (ADR
    0015) and the slice's `third_party/vcpkg-ports/**` table (MIT, "override", ADR 0014) are both kept, the ports'
    table first, so the `tests/ui/goldens/**` table stays the last one, as its comment says. No path matches both.
  - `src/CMakeLists.txt` and `tests/CMakeLists.txt`: `main`'s `text` and `input` (and `tests/fuzz`) and the slice's
    `storage` are all kept, in the order text, input, storage (then fuzz). `src/storage` keeps its `NOT FROST_FUZZ`
    guard; fuzz trees build only `tests/fuzz`, so `tests/storage` needs none. text, input and storage share rank 4
    and storage depends only on io.
  - Merged without conflict: the root `CMakeLists.txt` (`find_package` of unofficial-sqlite3 and xxHash outside fuzz
    trees), `CMakePresets.json` (`VCPKG_OVERLAY_PORTS` in the base preset), `vcpkg.json` (sqlite3 3.54.1 with
    `omit-load-extension`, xxhash 0.8.4) and `tests/features/matrix.json` (rows 218, Local History, and I2
    `in-progress`).
- **The FrostProcess failures that the slice's verification lists as known no longer apply.** It ran on its pre-M0
  base 593e15f, where `FrostProcess.RunsFromPathLongerThanMaxPath` and `FrostProcess.PlatformPluginPathBoundary`
  fail and one test is skipped until `m0/longpath`. `main` has `m0/longpath` (ADR 0012); the merged tree's results
  are below.
- **The build after the merge commit:** `night.py build-gate` (no lock, 42.2 GB commit free), `cmake --preset
  win-clangcl` (vcpkg installed sqlite3 3.54.1 from the overlay port and xxhash 0.8.4) and `cmake --build --preset
  win-clangcl-debug -j 8`: exit 0, 56 steps, no compiler warning (only Qt's own "No qtpaths executable found"
  configure notice).

#### Verification (batch, merged tree e9c3214)
- Before the batch run: frost_lint ok, `git diff --check` clean, and the Windows Debug build after the storage
  merge (above).
- `tools\verify.ps1 -Quick -Jobs 8` on e9c3214 (with this record uncommitted) through `run_hidden_nobox.py` (a
  hidden desktop; no window opened on it), after `night.py build-gate` (no lock, 42.0 GB commit free), 367.4 s,
  exit 0. Windows ran its Debug leg and the checks; WSL ran `tools/verify.sh` in the ext4 mirror
  (`~/frost-src-e235f3842261`): `Verified: win debug 1134/1134, wsl debug 1048/1048, wsl licensecheck ok, format
  ok, frost_lint ok, licensecheck ok, featurecheck ok, tidy not-run` (frost-lint 815 files; licensecheck 17
  packages on Windows, 12 on WSL). No test failed or was skipped. The test steps took 196.4 s (Windows) and
  113.9 s (WSL).
- **No test was lost in the three merges** (theme-icons, process, storage). Against the undo-anchors merge (win
  debug 832/832, wsl debug 745/745), the tree adds 302 tests on Windows and 303 on WSL. That is what the two code
  slices added over their base 593e15f (368 and 334 tests): `m1/theme-icons` 137 and 133 (505 and 467 at
  73a5143), `m1/storage` 165 and 170 (533 and 504 at 4472c64). The process slice is docs only.
- `-Quick` builds no ASan, TSan or fuzz tree. Fuzz trees build neither storage (`NOT FROST_FUZZ`) nor `src/ui`, so
  these merges add nothing to them. The slices' own sanitizer results stand: storage's at 4472c64 (win asan
  189/189, wsl asan 194/194, wsl tsan 194/194) and theme-icons' at 73a5143 (the slice record). `-Full` of `main`
  is in "Deferred to the hardening phase (ADR 0031)".

#### Merge of `m1/theme-icons` (94ed47d)
- **The merge** (94ed47d) of `m1/theme-icons` (73a5143) into `main` at 2fef6ee: themes, icons, fonts, compact mode,
  IDE zoom and HiDPI (0e4b02d) and the fixes from the slice's two reviews (73a5143); the slice record below says
  what they hold. ADR 0015; the number is unchanged and no other ADR on `main` uses it (`main`'s ADRs after 0010
  are now 0011 to 0013 and 0015 to 0017). ADR 0015 stays "proposed" while its six questions are open (Questions
  for the user).
- **Two conflicts**, both add/add of a CMake list that each side created, each resolved so that both sides' intent
  survives:
  - `src/ui/CMakeLists.txt`: `main`'s `add_subdirectory(input)` (frost::ui_input, ADR 0016) and the slice's `model`
    and `theme_compiler` subdirectories and its `frost::ui` library (sources in `src/ui/src`, headers in
    `src/ui/include/frost/ui`, AUTOMOC) are all kept; the header comment names all four libraries. No header name
    is shared between `src/ui/input/include/frost/ui` and `src/ui/include/frost/ui`.
  - `tests/ui/CMakeLists.txt`: `main`'s `ui_input_tests` and `ui_input_native_tests` (`FROST_QT_TEST_PLATFORM`
    "windows") and the slice's eight test executables, its fuzz harness libraries and `frost_ui_test_support` are
    all kept; the header comment lists all ten executables.
  - Merged without conflict: the root `CMakeLists.txt` (`tools/theme_compiler`, `tools/icon_baker` and `resources`
    under `FROST_BUILD_UI`), `tests/features/matrix.json` (rows 243 and 244 `in-progress`, with the slice's
    acceptance tests), `REUSE.toml`, `NOTICE`, `.gitattributes`, `tools/frost_lint.py` (the `qt-svg` rule),
    `tools/licensecheck.py` (the asset gate over `resources/assets.lock.json`) and `tests/tools`. `src/CMakeLists.txt`
    and `tests/CMakeLists.txt` already had the slice's `add_subdirectory(ui)` from the input-keymap merge.
- **The FrostProcess failures that the slice's verification lists as known no longer apply.** It ran on its pre-M0
  base 593e15f, where `FrostProcess.RunsFromPathLongerThanMaxPath` and `FrostProcess.PlatformPluginPathBoundary`
  fail and one test is skipped until `m0/longpath`. `main` has `m0/longpath` (ADR 0012); the merged tree's results
  are below.

#### Verification (merged tree 94ed47d)
- Not run on its own: the PC restart stopped the `-Quick` of 94ed47d before it finished, and no result was kept.
  The batch verification of e9c3214 above, whose tree contains 94ed47d, covers it.

#### Merge of `m1/undo-anchors` (3163d0b)
- **The merge** (3163d0b) of `m1/undo-anchors` (7ae2ab5) into `main` at 0110eff: frost::text's Document (81afd3a)
  and the fixes from the slice's two reviews (7ae2ab5), which an independent re-review of the fix commit approved;
  the slice record below says what they hold. ADR 0017; the number is unchanged and no other ADR on `main` uses it
  (`main`'s ADRs after 0010 are now 0011 to 0013, 0016 and 0017).
- **No conflicts.** The slice branched from 6fb6826, the piece-tree head, and `main`'s `m1/input-keymap` merge
  touches none of its files. `tests/features/matrix.json` merged on its own: row 38 (multi-caret, column mode) is
  `in-progress`, as on the branch.
- **The FrostProcess failures that the slice's verification lists as known no longer apply.** Its base 6fb6826
  predates `m0/longpath`, so `FrostProcess.RunsFromPathLongerThanMaxPath` and
  `FrostProcess.PlatformPluginPathBoundary` fail there and one test is skipped, as in the piece-tree records below.
  `main` has `m0/longpath` (ADR 0012); the merged tree's results are below.

#### Verification (merged tree 3163d0b)
- Before the merge commit: frost_lint ok (478 files), licensecheck ok, featurecheck ok, `git diff --check` clean.
- After the merge commit, `night.py build-gate` (it waited about a minute for another session's measurement,
  `m1-encodings-r2-wsl-asan`, then 27.7 GB commit free), then `cmake --build --preset win-clangcl-debug -j 12`:
  exit 0 in 21 s, no compiler warning (only Qt's own "No qtpaths executable found" configure notice).
- `tools\verify.ps1 -Quick -Jobs 12` on 3163d0b through `run_hidden_nobox.py` (a hidden desktop; no window opened
  on it), after `night.py build-gate` (no wait, 28.5 GB commit free), 259.2 s, exit 0. Windows ran its Debug leg
  and the checks; WSL ran `tools/verify.sh` in the ext4 mirror (`~/frost-src-e235f3842261`):
  `Verified: win debug 832/832, wsl debug 745/745, wsl licensecheck ok, format ok, frost_lint ok, licensecheck ok,
  featurecheck ok, tidy not-run`. No test failed or was skipped. Against the input-keymap merge (win debug 754/754,
  wsl debug 667/667) the slice adds 78 tests on each OS. That is what it added over its base 6fb6826: 516 and 482
  at 7ae2ab5, against 438 and 404 at the piece-tree head, so no test was lost in the merge. The test steps took
  136.0 s (Windows) and 81.6 s (WSL). The run rebuilt the text library and its tests in the WSL mirror, so it is
  not a B28 sample; re-measuring B28 is in Next (now "Deferred to the hardening phase").
- `-Quick` builds no ASan, TSan or fuzz tree. The merge had no conflicts and changes no build flag, so the slice's
  own sanitizer results at 7ae2ab5 (151/151 on each of Windows ASan, WSL ASan+UBSan and WSL TSan) and its `-Full`
  fuzz legs at 81afd3a (win fuzz 2/2, wsl fuzz 2/2) stand. Fuzz trees now build `frost_text_test_support` with the
  undo oracle and driver, and `frost_input` from the previous merge; neither tree was rebuilt for this merge, and
  `verify -Full`'s fuzz legs cover them.

#### Merge of `m1/input-keymap` (3db37c5)
- **The merge** (3db37c5) of `m1/input-keymap` (c78db87) into `main` at 5f377e7: frost::input and frost::ui_input
  (4cee32c) and the fixes from the slice's two reviews (c78db87); the slice record below says what they hold. ADR
  0016; the number is unchanged and no other branch uses it (`main` has 0011 to 0013, `m1/storage` holds 0014,
  `m1/theme-icons` 0015, `m1/undo-anchors` 0017, `m1/encodings` 0018 and `m1/diff-merge` 0019).
- **Three conflicts**, each resolved so that both sides' intent survives:
  - `src/CMakeLists.txt` and `tests/CMakeLists.txt`: `main`'s `text` (and `tests/fuzz`) and the slice's `input` are
    all kept, in the order text, input, fuzz. The slice's `add_subdirectory(ui)` under `FROST_BUILD_UI` merged
    cleanly in both.
  - `tests/features/matrix.json`: row I6 takes the slice's state (`in-progress`, acceptance `ctest -R
    ShortcutLayouts`); row I7 keeps `main`'s (`green`, with the M0 long-path acceptance tests).
  - Merged without conflict: the `input` rank (4) in `cmake/FrostLayers.cmake`, which cites ADR 0016 decision 1,
    and `FROST_QT_TEST_PLATFORM` in `tests/support/qt_test_main.cpp`.
- **The keymap fuzz target is not registered yet.** ADR 0016 (Consequences) and the slice's `TODO(M1)`s in
  `tests/input/CMakeLists.txt` and `keymap_fuzz_replay_test.cpp` leave it to the integrator, once
  `cmake/FrostFuzz.cmake` is on the base, to register `input_keymap` with `frost_add_fuzz_target` and delete the
  `KeymapFuzzReplay` test. FrostFuzz.cmake is on `main` now, but a new fuzz target needs a fuzz-tree build and smoke
  on both OSes, which `-Quick` does not cover, so it is a follow-up (Next, now "Deferred to the hardening phase").
  Until then `KeymapFuzzReplay` replays `tests/fuzz/corpus/input_keymap` in every normal tree, as on the branch.
- **The FrostProcess failures that the slice's verification lists as known no longer apply.** It ran on its pre-M0
  base 593e15f, where `FrostProcess.RunsFromPathLongerThanMaxPath` and `FrostProcess.PlatformPluginPathBoundary`
  fail until `m0/longpath`. `main` has `m0/longpath` (ADR 0012); the merged tree's results are below.

#### Verification (merged tree 3db37c5)
- Before the merge commit: frost_lint ok (448 files), licensecheck ok, featurecheck ok. `git diff --check` flags only
  two byte-exact fuzz seeds, `seed-06-bom-crlf.keymap` (CRLF on purpose) and `seed-17-long-line.keymap` (trailing
  padding on purpose); `tests/fuzz/corpus/**` is `-text` in `.gitattributes`.
- After the merge commit, `night.py build-gate` (no lock, 37.6 GB commit free), then `cmake --build --preset
  win-clangcl-debug -j 12`: exit 0 in 17 s, no compiler warning (only Qt's own "No qtpaths executable found"
  configure notice).
- `tools\verify.ps1 -Quick -Jobs 12` on 3db37c5 through `run_hidden_nobox.py` (a hidden desktop; no window opened
  on it), after `night.py build-gate` (no lock, 34.5 GB commit free), 176.1 s, exit 0. Windows ran its Debug leg
  and the checks; WSL ran `tools/verify.sh` in the ext4 mirror (`~/frost-src-e235f3842261`):
  `Verified: win debug 754/754, wsl debug 667/667, wsl licensecheck ok, format ok, frost_lint ok, licensecheck ok,
  featurecheck ok, tidy not-run`. No test failed or was skipped. Against the piece-tree merge (win debug 485/485,
  wsl debug 405/405) the slice adds 269 tests on Windows and 262 on WSL. That is what it added over its base
  593e15f: 637 and 596 at c78db87, against 368 and 334 on the base (the piece-tree slice's 438 and 404 at e25c036
  less the 70 it added), so no test was lost in the merge. The run includes `KeymapFuzzReplay`, the
  `ShortcutLayouts` suites, `input.NoLayoutSwitching` and its planted-name check, and on Windows `NativeKeyDelivery`
  (Qt's "windows" plugin with a window that is created but never shown).
- `-Quick` builds no ASan, TSan or fuzz tree. Fuzz trees build all of `src`, so the merge adds `frost_input` to
  them. The Windows fuzz tree (`win-clangcl-fuzz`, /MT, ASan) was therefore built on its own after `build-gate`:
  exit 0, `frost_input.lib` compiled and linked with no warning; `fuzz.text_piece_tree` was not re-run (its sources
  are unchanged). The Linux fuzz tree was not built (the WSL mirror has none); `verify -Full`'s fuzz legs cover it.
  The slice's own ASan, ASan+UBSan and TSan results at c78db87 stand: the conflict resolution changes only
  `add_subdirectory` lines and two matrix rows.

#### Merge of `m1/piece-tree` (455bb76)
- **The merge** (455bb76) of `m1/piece-tree` (6fb6826) into `main` at 2da44fb, the `m0` sign-off: frost::text's
  piece tree (c8757f3), the review fixes and repeated exit runs (e25c036), and the ADR renumbering (6fb6826).
- **ADR 0013, not 0012.** The branch first wrote its record as ADR 0012. `m0/longpath` took that number for the
  long-path launch, so 6fb6826 renamed the record to `docs/adr/0013-text-buffer.md` and updated every reference
  in the branch (comments and file names only). The merged tree cites the text buffer as ADR 0013 throughout; no
  text-buffer reference to 0012 is left.
- **Two conflicts**, each resolved so that both sides' intent survives:
  - The root `CMakeLists.txt`, in the clang-cl ASan block. `main` collects the sanitizer flags in
    `FROST_SANITIZE_COMPILE_OPTIONS` and `FROST_SANITIZE_LINK_OPTIONS`, which `frost_apply_compile_options` adds
    per target so that frost.exe's launcher can opt out (ADR 0012). The slice linked the static-CRT ASan inputs
    (`FROST_ASAN_STATIC_LINK_OPTIONS`) into the /MT fuzz trees with a global `add_link_options`. The merged block
    keeps `main`'s per-target variables and sets `FROST_SANITIZE_LINK_OPTIONS` to the static inputs when
    `CMAKE_MSVC_RUNTIME_LIBRARY` is `MultiThreaded`, and to the dynamic ones otherwise. The fuzz targets and
    `frost_text_test_support` call `frost_apply_compile_options`, so every FrostIDE target in a fuzz tree still
    gets ASan. The comment on the static inputs in `cmake/toolchains/windows-clangcl.cmake` now says where they go.
  - `docs/progress.md`: this entry, with the slice's records moved under it.
  - Merged without conflict: the fuzz presets in `CMakePresets.json`, `text` and `fuzz` in `src/CMakeLists.txt`
    and `tests/CMakeLists.txt`, the verify scripts' fuzz legs, `tests/support/test_env.hpp`, and row 35 of
    `tests/features/matrix.json` (`in-progress`).
- **The FrostProcess failures that the slice's records list as known no longer apply.** They count
  `FrostProcess.RunsFromPathLongerThanMaxPath` and `FrostProcess.PlatformPluginPathBoundary` as failures and
  `FrostProcess.ReportsLongPathLimitCleanly` as the skip, all waiting for `m0/longpath`. `main` has `m0/longpath`
  (ADR 0012): `RunsFromPathLongerThanMaxPath` passes, and 4c5533d replaced the other two with tests that assert at
  least as much (entry "M0 complete"). `main`'s sign-off `-Full` at c87c56a had no failure and no skip, and
  neither has the merged tree's `-Quick` (Verification, below).
- **What the slice verified** (its records below): `verify -Full` twice at e25c036, green apart from those
  failures; the 10M-op differential in Windows Release with 0 mismatches (at c8757f3 on both OSes); a clean
  10-minute fuzz on each OS. 6fb6826 changed comments and file names only.

#### Verification (merged tree 455bb76)
- Before the merge commit (455bb76): frost_lint ok (356 files), licensecheck ok, featurecheck ok, `git diff
  --check` clean.
- `tools\verify.ps1 -Quick -Jobs 8` on 455bb76 through `run_hidden_nobox.py` (a hidden desktop; no window opened
  on it), after `night.py build-gate` (no lock, 38.8 GB commit free), 148.9 s, exit 0. Windows ran its Debug leg
  and the checks; WSL ran `tools/verify.sh` in the ext4 mirror (`~/frost-src-e235f3842261`):
  `Verified: win debug 485/485, wsl debug 405/405, wsl licensecheck ok, format ok, frost_lint ok, licensecheck ok,
  featurecheck ok, tidy not-run`. Against `main`'s sign-off (win debug 415/415, wsl debug 335/335) the slice adds
  70 tests on each OS. No test failed or was skipped, the FrostProcess long-path tests included.
- The conflict resolution changes only the /MT fuzz tree, which `-Quick` does not build. So the Windows fuzz tree
  was checked on its own (`win-clangcl-fuzz` in `build\win-clangcl-fuzz`, hidden desktop, after `build-gate`):
  configure, build and `ctest -L fuzz`, fuzz 2/2 (`fuzz.text_piece_tree` 61.1 s, no artifact). The fuzz target
  links the static thunk and libFuzzer whole-archive, without `/INCLUDE:__asan_seh_interceptor`, as on the branch.
  Every compile command there has `-fsanitize=address` and `-fsanitize=fuzzer-no-link`.

### Next
- **W1, the work-ready build** (ADR 0032), before the rest of U1: `w1/project-sln`'s static readers, SolutionModel and
  trust store (ADR 0033) and `w1/build-msbuild`'s MSBuild discovery, build driver and diagnostics parser (ADR 0034)
  are on `main`. Left: the Solution Explorer view and opening a `.sln`/`.slnx` from the command line, File > Open and
  the recent list (on SolutionModel; environment-variable expansion joins it if the user's answer under Questions for
  the user needs it), and `w1/build-service` (running, on 15ba653 with 111aad0 merged in: `checkBuildTrust` before
  the first build, the build output and the error list with jumpable paths, English build output, ending only build
  infrastructure after a build, and the known bugs in `w1/build-msbuild`'s slice record), merged in batches as each
  passes its own `-Quick`. Then clangd live diagnostics (how they get compile commands depends on the
  open question about the "command-list file", under Questions for the user), then navigation and completion, then the
  rest of U1.
- **The in-flight M1 slices** (Done, "The feature-first phase"): `m1/syntax`, `m1/verify-tooling` and
  `m1/diff-merge`, merged in batches as each passes its own `-Quick`.
- **The frost::text display-map consumers** (ADR 0026): `m1/editor-model` and `m1/editor-view` (mapping, painting
  with DisplayRowCursor, hit testing, vertical caret movement, block decorations for the compare and merge views'
  fillers), and M15's folds and inlays on the final fold and inlay interfaces.
- **The frost::text encodings consumers** (ADR 0018): the SaveManager slice (row I2: `encodeForSave` and the lossy
  save guard keep BOM, EOL and encoding), the status bar's encoding and line-separator items (`formatStatus`,
  "Reload in", "Convert to"), `m1/settings` (the default legacy page and the separator for files without breaks,
  D9 and D14) and `m1/large-file` (the mapped path for files of 128 MB and more; a single-validation path and fused
  passes for mapped originals if its B15 measurement needs them; bounding a file that grows between `status` and
  the read: the `TODO(M1)`s in `src/text`).
- **The frost::io consumers** (ADR 0020, Consequences): `m1/shell-nav` (`scanTree`), the File System view (one
  recursive watch per project root, fanning batches out to settings and the SaveManager), the SaveManager slice
  (row I2: refusing a read-only target on POSIX and sweeping stale `.frost-tmp-*` files, moved there from `src/io`)
  and logging the resolved launch through frost::log, which `m1/crash-diag` put on `main` (row I3; the io
  `TODO(M1)`s, in "Deferred to the hardening phase (ADR 0031)").
- **The frost::storage consumers** (ADR 0014): SaveManager, autosave and external-change merge (row I2), the Local
  History UI (row 218), and FSEG segments, the cache-key path normaliser and ProjectModelCache (`TODO(M2)` in
  `src/storage/CMakeLists.txt`).
- **The frost::input consumers** that ADR 0016's Consequences names: `m1/shell-frame` with `m1/settings`
  (IKeymapSettings, the dispatch filter, menus), `m1/editor-view` and `m1/editor-model` (the editor actions and
  contexts), `m1/shell-nav` (the Find Action popup and the Keymap page; Find Action must search the shortcuts'
  display text, so that on de-DE "ctrl+-" finds Comment Line and "ctrl+ß" parses: `m1/keymap-de`'s known bug) and
  `m1/automation-bench` (the real native key path on the real desktop, which needs your approval while you are at
  the PC).
- **The frost::ui consumers** that ADR 0015's Consequences names: `m1/shell-frame` (`install()` from `main()`,
  InstallReport warnings, `resources/` in `tests/app`, B1 on screen, the shell on IslandHost and IslandFrame),
  `m1/settings` (the IAppearanceSettings adapter with live reload) and `m1/editor-view` (editor colour keys and
  `ensureEditorFonts()`); `m1/large-file`'s mapping API for the atlases (ADR 0015 question 4).
- The other M1 slices: `m1/large-file` (mapped originals, B15 at the buffer level, the background release of big
  trees: `TODO(M1)` in `snapshot.hpp`) and the editor model (the slice record "M1 first slice", "Next").
- The M1 work from ADR 0011's Consequences and ADR 0012's `TODO(M1)`s (entry "M0 complete").

### Deferred to the hardening phase (ADR 0031)
Carried forward on 2026-11-02 into the entry "2026-11-02: M1 in progress", whose list is the running one.

### Blockers
- None. The piece-tree slice's only listed blocker, `m0/longpath`, is on `main`; the hand-off notes of
  `m1/input-keymap`, `m1/undo-anchors`, `m1/theme-icons`, `m1/storage`, `plan/w1`, `m1/io-reactor-watch`,
  `m1/encodings`, `m1/keymap-de`, `m1/display-map`, `w1/project-sln`, `w1/build-msbuild` and `m1/crash-diag` name
  none.
- B1 warm (about 195 ms on screen against p50 150 ms) stays M1 work (ADR 0011, A3; entry "M0 complete").

### Questions for the user
`w1/build-msbuild` and `m1/crash-diag` ask none; the orchestrator's decisions on their questions are in their merge
sections above.

From `w1/project-sln` (ADR 0033), asked in chat; the static reader's behaviour stands meanwhile:
- **Your SDK's generated `.vcxproj` files:** do they name sources through environment variables or imported `.props`
  files? If so, environment-variable expansion goes into the Solution Explorer slice. Today such files are missing
  from the tree and listed in `SolutionModel::warnings()`.

From `m1/keymap-de` (ADR 0030), asked in chat; the defaults are kept meanwhile:
- **Build Solution:** keep IntelliJ's Ctrl+F9, or also bind Visual Studio's Ctrl+Shift+B (it would replace Go to Type
  Declaration)?
- **German Comment Line:** keep Ctrl+- (the key right of '.'), or prefer Ctrl+#?

From `plan/w1` (ADR 0032), asked at its merge:
- **The "command-list file":** what is the command-list file that your new-project script generates (is it
  `compile_commands.json`?). It decides how live diagnostics get their compile commands after W1: from that file,
  from the generated CMake side, or derived from the projects.

From `m1/storage` (ADR 0014, Consequences; the conservative choice is implemented), asked at its merge:
- **ADR 0014 Q1:** where should SaveManager live, given that `src/text` and `src/storage` share FrostLayers rank 4
  (and equal ranks may not depend on each other)?
- **ADR 0014 Q2:** Linux file modes for the user-data stores (local history, hot-exit journal): keep the umask's
  (current, as SQLite creates them) or force 0600?
- **ADR 0014 Q3:** should disk full get its own ErrorCode rather than IoError?
- **ADR 0014 Q4:** who owns the journal fuzz target once fuzz trees install vcpkg ports?
- **ADR 0014 Q5:** how long should quarantined copies be kept before M3's cache budget prunes them (currently: until
  then)?
- **ADR 0014 Q6:** should Invalidate Caches offer to clear local history (currently: never, it is user data)?

From `m1/theme-icons` (ADR 0015), asked at its merge:
- **Glacier Classic** is a dark, flat theme in the spirit of Darcula (no island gaps or radius). Should it be light
  and flat instead, or both? (One JSON file either way.)
- **The default on a fresh profile:** Glacier Dark with Sync with OS off (Rider's default); the first-run wizard can
  offer Sync later. Or Sync with OS on by default?
- **IDE zoom steps** 80/90/100/110/125/150/175/200%, with any stored value from 50 to 300% accepted. OK?
- **ADR 0015 Q1:** Glacier Classic is held to the 1.20:1 island-contrast rule (it passes at 1.25:1). Should a flat
  theme be exempt?
- **ADR 0015 Q2 (licence):** goldens that show rendered Lucide icons are annotated "Apache-2.0 AND ISC AND MIT"
  with the FrostIDE, Lucide and Feather copyright lines. Acceptable, or should goldens use only FrostIDE-authored
  icons?
- **ADR 0015 Q3:** unchecked check-box borders meet WCAG 1.4.11's 3:1 in every theme (stricter than "borders only
  in High Contrast"). Confirm.
- **ADR 0015 Q4:** icon atlases are read into memory, not memory-mapped (PLAN.md 3.4 says mapped); they are 10 to
  240 KB. Confirm.
- **ADR 0015 Q5:** TSan runs of the Qt widget tests suppress reports raised inside libQt6Core, Gui and Widgets
  (`called_from_lib`), so they see less than default TSan. Approve, or skip TSan for those executables until an
  instrumented Qt exists?
- **ADR 0015 Q6:** the golden comparator allows up to 16 pixels differing by up to 32 per channel (every golden
  matches with 0 difference today). Confirm, or tighten (for example to 8 pixels)?

From `m1/undo-anchors` (ADR 0017), asked at its merge:
- **Undo defaults** (non-blocking; they become settings later): consecutive typing, backspace and delete merge into
  one undo step within 1000 ms while the caret stays put; history is capped at 1000 steps per document. Keep, or
  other values?
- **Edits from elsewhere** (another split on the same file, formatting, reload): carets move after text inserted
  exactly at them, and selections grow to include text inserted at their edges. Keep, or should carets stay before
  inserted text? One function sets this.
- **IME:** preedit text sits in the buffer tagged as composition (never in undo, never saved: `committedText()` is
  what saves use), so highlighting sees it while composing. The alternative is a view-only inlay; `m1/editor-view`
  decides. Any preference?
- **Only if B28** (`-Quick` p50 5 min) is still over budget at M1 exit: may `AnchorSet.MatchesNaiveModel` and the
  `UndoProperty` cases move to the stress label? That would weaken `-Quick`, so it needs your approval; nothing is
  moved now.

### User decisions (2026-11-01, evening)
The user answered the open questions; their words are quoted.
- **TextSummary provenance (ADR 0013):** "Accept record", option (a). Nothing changes; ADR 0013's Sources say so.
- **IntelliJ keymap provenance (ADR 0016 decision 8):** "Yes it's acceptable and okay".
- **The xkb test oracle's licence:** "Do what you recommend. I'm not sure here. Please elaborate what my options
  are." Adopted as recommended: an ADR approves libxkbcommon and xkeyboard-config by name (MIT plus HPND-style
  notices; HPND is not added to the general allowlist). They are used test-only now, as an independent oracle for the
  simulated layouts in `m1/keymap-de`, and later as the Linux active-layout reader. Qt's Linux platform plugins
  already load libxkbcommon, so the later reader adds no new shipped library.
- **The restart's cost (ADR 0012):** about 10 ms against the 5 ms quoted: "It's OK".
- **Elevated starts from 260+ paths (ADR 0012):** "Keep refusal".
- **The shell's 260-unit limit (ADR 0012):** "If this 260+ limit is a hard limit on windows for built in windows
  things we shouldn't be putting this much resources into circumventing it". Long install paths are frozen as built:
  no further work on install directories of 260+ units, and an OS limit that Windows' own tools cannot pass is
  documented, not worked around. The built launcher and restart stay; their tests take about 2.3 s of a Windows test
  run. Long paths of project files (deep source trees) are ordinary file I/O and stay supported.
- **German keyboards (ADR 0016):** "Support german keyboard layout". `m1/keymap-de` makes every default shortcut
  reachable on de-DE, including comment line and block.
- **Linux punctuation shortcuts in M1:** "It's okay for M1".
- **French (Standard, AZERTY):** "Can be done later". Recorded as a later item in ADR 0016.
- **PLAN.md section 3.2:** "Yes add them". `src/input` and `src/ui/input` are now listed.
- **The roadmap:** "Yes I want something usable before a fully polished version". The milestones are being
  reordered into a thin path to a first usable build (ADR 0029, in progress).

### Slice record: `m1/crash-diag` (ADR 0022)

The slice kept no record in this log; this is its hand-off note, recorded at the merge. A lean slice of the
feature-first phase (ADR 0031): one commit, 4ef7ae3, on 5f377e7, which replaces the WIP commit be509f2 saved before
the PC restart. Worktree `.claude\worktrees\m1-crash-diag`. (Merge note: merged into `main` as 3de145c and pushed;
the M1 entry above.)

#### Done
- **frost::diag** (`src/diag`, layer diag, Qt-free; ADR 0022): crashpad built by the pinned clang-cl through vcpkg
  overlay ports, cpptrace without libdwarf, and spdlog.
- **Crash minidumps** to `<cache>/crashes/crashpad` (`%LOCALAPPDATA%\FrostIDE\caches`; XDG on Linux), never
  uploaded. The crashpad handler is started by `frost_app.dll` through IProcessLauncher after the first frame (the
  `frost.exe` launcher still imports only KERNEL32). After a short-link restart only the restarted process starts
  one, and an elevated process starts none.
- **Fatal paths** go to the reporter with the reason, the expression, file:line and the stack addresses:
  FROST_PRE/POST/ASSERT and enforce, `std::terminate`, `abort`, the CRT's invalid-parameter and purecall handlers,
  and Qt fatal messages. No Linux core dump.
- **frost::log** in core (an spdlog sink; `<cache>/logs/frost-<UTC>-<pid>-<n>.log`, 8 MiB rotation, 4 files per
  process, `FROST_LOG_LEVEL`, a 50 ms flush at exit).
- **The UI stall watchdog:** stalls over 50 ms, stack samples, JSON freeze reports, an early report after 2 s, at
  most 20 per session and 10 s apart; nested loops, modal and size-move loops, menus and ScopedUiIdle are excluded;
  B21's stall count.
- **`--selftest=crash` and `--selftest=freeze`**, with no WER or CRT boxes.
- **Retention:** 30 days, then oldest first above 10^9 bytes; only its own file patterns; links are never
  followed.
- **`tools/symbolize.py`**, unit-tested; its verify step is wired into `-Full` only.
- **`ProcessSpec::posixInheritedFds`** (frost::io), for the handler's socket on Linux.
- **Matrix row I3** `in-progress`.
- **Verification at 4ef7ae3** (its own `-Quick`, on 5f377e7): win debug 579/579, wsl debug 495/496 (1 Windows-only
  skip), format, frost_lint, licensecheck and featurecheck ok.

#### Known bugs
- A crash inside the `frost.exe` launcher before `frost_app.dll` loads produces no report.
- `__fastfail` crashes (/GS, CFG, heap corruption) go to WER instead of crashpad.
- Possible flakiness under heavy load: the StallHooks timing tests (30 ms gives no stall, 120 ms exactly one) and
  the GUI handler-start tests.
- Linux freeze sampling interrupts the UI thread with a real-time signal, so UI-thread code must tolerate EINTR.
- `REUSE.toml`'s comment on `third_party/vcpkg-ports` names ADR 0014. (Merge note: ADR 0014 is on `main`; no longer
  a bug.)

#### Left
- The items in the M1 entry's "Deferred to the hardening phase (ADR 0031)", marked as `m1/crash-diag`'s.
- The orchestrator's decisions on its questions are in the merge section above; it asks the user nothing.

### Slice record: `w1/build-msbuild` (ADR 0034)

The slice kept no record in this log; this is its hand-off note, recorded at the merge. A lean slice of the
feature-first phase (ADR 0031) and W1's second (ADR 0032): one commit, 111aad0, on e9c3214. Worktree
`.claude\worktrees\w1-build-msbuild`. (Merge note: merged into `main` as afa8a35 and pushed; the M1 entry above.)

#### Done
- **frost::build** (`src/build`, layer build, Qt-free; ADR 0034, no new dependency).
- **MSBuild discovery** through vswhere (`-sort -prerelease -products * -requires Microsoft.Component.MSBuild
  -format json -utf8`): every instance including Build Tools, newest first, an instanceId override, and a clean
  NotFound without Visual Studio. It finds VS 2022 Build Tools 17.14 on this PC.
- **startMsBuild and BuildSession:** Build, Rebuild and Clean of a `.sln`/`.slnx`, of one project through the
  solution's targets (`-t:Lib:Rebuild`, names sanitized as MSBuild does), or of a `.vcxproj` alone with the
  `Solution*` properties. Configuration and Platform are escaped. `-m -nologo -nodeReuse:false -v:minimal
  -clp:NoSummary;ForceNoAlign;DisableConsoleColor`; `MSBUILDTERMINALLOGGER=off`, `MSBUILDDISABLENODEREUSE=1` and a
  private `_MSPDBSRV_ENDPOINT_` per build; UTF-8 output through `DOTNET_CLI_UI_LANGUAGE`.
- **Output and cancel:** stdout and stderr are streamed line by line on worker threads, with serialized callbacks;
  cancel ends the whole tree through a Job Object. The result holds success, cancelled, the exit code, the
  duration, the counts and the unique diagnostics.
- **The diagnostics parser** (both OSes) for cl, link (including LINK fatal errors), MSBuild, rc and clang-cl: every
  location form, subcategories, the `[project]` suffix, `N>` prefixes, spaces and non-ASCII.
- **Trust:** `ErrorCode::Untrusted` is appended to frost::core after `Internal` (existing values keep their
  numbers); builds refuse unless trusted.
- **Linux:** discovery and the driver return Unsupported.
- **Tests:** 46 unit tests on Windows (43 on Linux), and 6 integration tests against the real MSBuild, labelled
  `msbuild`: `Tiny.sln` builds, links, runs and cleans; warning C4996 and error C2065 with file, line, code and
  severity; `Lib:Rebuild` only; a `.vcxproj` alone; `Tiny.slnx`; cancel ends MSBuild, cmd and ping within 10 s.
- **Verification at 111aad0** (its own `-Quick`, on e9c3214): win debug 1186/1186, wsl debug 1091/1091, format,
  frost_lint, licensecheck and featurecheck ok.

#### Known bugs
- Until `w1/build-service` lands: everything left in the job is ended when MSBuild exits, so a program that a
  post-build step starts is closed.
- Until `w1/build-service` lands: `cancel()` right as MSBuild finishes can report `cancelled=true` for a completed
  build.
- `Diagnostic.file` is the origin as printed (LINK, MSBUILD, cl, main.obj, relative paths); `w1/build-service`
  resolves jumpable paths.
- Messages from non-English cl and MSBuild installs are untested (I12).
- The empty work folder `tests/build/msbuild-work` stays in the build tree after the MSBuild tests.

#### Left
- The items in the M1 entry's "Deferred to the hardening phase (ADR 0031)", marked as `w1/build-msbuild`'s.
- The orchestrator's decisions (English build output, ending only build infrastructure) are in the merge section
  above and are implemented in `w1/build-service`; it asks the user nothing.

### Slice record: `w1/project-sln` (ADR 0033)

The slice kept no record in this log; this is its hand-off note, recorded at the merge. A lean slice of the
feature-first phase (ADR 0031) and W1's first (ADR 0032): one commit, 15ba653, on e9c3214. Worktree
`.claude\worktrees\w1-project-sln`. (Merge note: merged into `main` as dcfd9ae and pushed; the M1 entry above.)

#### Done
- **frost::project** (`src/project`, layer project, Qt-free; pugixml 1.16, MIT, ADR 0033). Never runs MSBuild.
- **Static readers:** `.sln` (Format 12; BOM, UTF-16, CRLF and LF; projects, folders, nesting, solution items,
  solution configurations and the per-project mapping including Build.0); `.slnx` (build types x platforms,
  nested folders, items, project overrides, dependencies); `.vcxproj` (GUID, namespace, configuration type and
  toolset per configuration, configurations, every source, header, resource, image, natvis and custom-build item;
  `../` paths; `*`, `?` and `**` wildcards with Exclude; `$(ProjectDir)`, `$(MSBuildThisFileDirectory)`,
  `$(SolutionDir)` and in-file properties expanded; ProjectReference); `.vcxproj.filters` (nested and empty
  filters).
- **SolutionModel** for the Solution Explorer: stable node ids and reload-stable keys, children, kinds and paths;
  C#, VB, F# and shared-items projects as "not supported yet" nodes; missing or unreadable projects as
  "unavailable" nodes (never a failed open); the owning project, dependencies and the configuration mapping.
- **The trust store** in `%LOCALAPPDATA%\FrostIDE\data\trusted-roots.txt` (XDG on Linux), with
  `checkBuildTrust(store, model)` for the build slice.
- **Tests:** 37 functional tests (`project_unit_tests`) over a hand-written SDK-shaped fixture
  (`tests/project/fixtures/sdk_solution`, no proprietary content).
- **Verification at 15ba653** (its own `-Quick`): win debug 1170/1171 (1 environment skip), wsl debug 1085/1085,
  format, frost_lint, licensecheck and featurecheck ok.

#### Known bugs
- Files added only by imported `.props`/`.targets`, or named through environment variables or
  `$(Configuration)`/`$(Platform)`, are missing from the tree (listed in `SolutionModel::warnings()`).
- The `.slnx` default platform mapping is a heuristic (x86 to Win32; Any CPU to x64 or the first platform).
- Two projects with the same GUID: GUID lookups return the first.
- ProjectReferences to projects outside the solution are listed only in `ProjectInfo::externalReferences`, not in
  the tree.

#### Left
- The items in the M1 entry's "Deferred to the hardening phase (ADR 0031)", marked as `w1/project-sln`'s.
- Its question (the SDK's environment variables and imported `.props`) is under the M1 entry's Questions for the
  user; the orchestrator's decision on the trust file location is in the merge section above.

### Slice record: `m1/display-map` (ADR 0026)

The slice kept no record in this log; this is its hand-off note, recorded at the merge. A lean slice of the
feature-first phase (ADR 0031): it had no commit of its own before the PC restart, then one commit, 877893b, on
2fef6ee. Worktree `.claude\worktrees\m1-display-map`. (Merge note: merged into `main` as b36c089 and pushed; the M1
entry above.)

#### Done
- **frost::text::DisplayMap** (ADR 0026): four layers on SumTree in their final order. Identity fold and inlay
  layers with their final query interfaces for M15; soft wrap off, by column or by width, with greedy breaks, wide
  characters, ZWJ sequences and combining marks kept whole, and tabs measured from the row start; block
  decorations above or below a line, anchored in a private AnchorSet so they follow edits and undo.
- **Incremental updates:** `apply(ChangeSet, Snapshot)` re-wraps only the edited lines and returns a sorted
  display-row patch.
- **The ITextShaper seam** with the deterministic MonospaceTextShaper double.
- **The API for editor-model and editor-view:** `toDisplayPoint`, `toOffset` and `toPoint` with Bias; `rowInfo` and
  DisplayRowCursor for painting; `xAt`; cluster-aware `hitTest`; `moveVertically` with a goal x that skips block
  rows; `checkInvariants`.
- **Tests:** 25 functional tests in `text_tests` (about 0.2 s).
- **Verification at 877893b** (its own `-Quick`): win 855/856 (1 environment skip), wsl 769/769.

#### Known bugs
- `reset(Snapshot)` drops all block decorations; callers must re-add them.
- The width tables are approximate, hand-written UCD ranges.
- `setWrap` and `setShaper` re-wrap synchronously and return a whole-map RowEdit (slow on very large files with
  wrap on).

#### Left
- The items in the M1 entry's "Deferred to the hardening phase (ADR 0031)", marked as `m1/display-map`'s.
- No questions for the user.

### Slice record: `m1/keymap-de` (ADR 0030)

The slice kept no record in this log; this is its hand-off note, recorded at the merge. A lean slice of the
feature-first phase (ADR 0031): saved as the WIP commit a2b2570 before the PC restart, then finished by a lean agent
as one commit, 8f80e22, on 0110eff. Worktree `.claude\worktrees\m1-keymap-de`. (Merge note: merged into `main` as
9ca6a04 and pushed; the M1 entry above.)

#### Done
- **Every default shortcut** of the built-in IntelliJ-compatible keymap is reachable on de-DE, on Windows and on
  Linux under its M1 mapping (the user's decision "Support german keyboard layout", ADR 0016).
- **Layout rule 3.6** (positional preference at punctuation, `src/input` `layout.hpp`) makes the '-' key right of
  '.' the '/' shortcut key on de-DE: Comment Line is Ctrl+-, Comment Block Ctrl+Shift+-, and Fold Collapse moves to
  Ctrl+ß and Ctrl+Num-. This matches JetBrains' documented Linux behaviour; Windows and Linux now agree.
- **Synthesized key events** without scan codes match the hardware key for punctuation (`src/ui/input`
  `key_translation.cpp`).
- **Tests:** KeymapReachability (211 actions, 223 sequences; 0 gaps on de-DE and en-US; pl-PL and fr-FR checked,
  no gaps), GermanDailyShortcuts, PositionalPreference with a 10k-seed property test. The old unreachable-binding
  assertions moved to synthetic tables without a '/' key (moved, not weakened).
- **ADR 0030** also records the user's by-name approval of libxkbcommon and xkeyboard-config (MIT plus HPND-style
  notices; HPND is not on the general allowlist). Nothing is linked or shipped yet.
- **Verification at 8f80e22** (its own `-Quick`): win debug 763/764 (1 skipped:
  `LayoutOs.UsLayoutEqualsTheSimulatedTable`, the active layout was not en-US), wsl debug 677/677.

#### Known bugs
- Find Action parses shortcut queries with US key names: on de-DE "ctrl+-" finds Fold Collapse while the menu shows
  Comment Line as Ctrl+-, and "ctrl+ß" does not parse (the fix goes into `m1/shell-nav`: search the display text;
  Next).
- A behaviour change on Windows de-DE: Ctrl+- was Fold Collapse and is now Comment Line.
- Fold Expand (Ctrl+´), Quick Switch Scheme (Ctrl+^) and VCS Quick Popup (Alt+^) sit on dead keys on de-DE and may
  compose on a real keyboard; Ctrl+Num+ is the Fold Expand alternative.

#### Left
- The items in the M1 entry's "Deferred to the hardening phase (ADR 0031)", marked as `m1/keymap-de`'s.
- Its two questions (Build Solution's shortcut, the German Comment Line) are under the M1 entry's Questions for the
  user.

### Slice record: `m1/encodings` (ADR 0018)

The slice kept no record in this log; this is its hand-off note, recorded at the merge. Built as 22cbc80 on 6fb6826
(the piece-tree head) and reviewed twice; the review fixes were saved as the WIP commit 0893943 before the PC
restart, then finished in the feature-first phase (ADR 0031) as ab77994, which replaces the WIP on the branch and
adds `EncodingFiles.VisualStudioSourcesWithProductionDefaults`.
Worktree `.claude\worktrees\m1-encodings`. (Merge note: merged into `main` as 6455c2b and pushed; the M1 entry above.)

#### Done
- **The load/save codec pipeline** (frost::text, ADR 0018): UTF-8 with or without BOM, UTF-16 and UTF-32 in both
  byte orders with or without BOM, and 16 Windows code pages behind `ITextCodec` (MultiByteToWideChar on Windows,
  glibc iconv on Linux; no new dependency).
- **Detection** with a confidence, candidates and an override ("Reload in"), and "Convert to".
- **Line separators:** EOL statistics and the dominant separator; existing breaks are never rewritten on save.
- **Fidelity:** an exact fidelity record per load; lossy loads are guarded on save; `formatStatus` for the status
  bar.
- **Visual Studio sources:** VS-style C++ sources (UTF-8 with and without BOM, windows-1252, CRLF) open losslessly
  and save byte-exact, also after an edit (`EncodingFiles.VisualStudioSourcesWithProductionDefaults`).
- **Review fixes (ab77994):** decoded documents keep at most 1/16 + 64 KiB spare capacity; codec OS failures report
  `Internal`; only a really missing converter skips a code page; each page opens once; IANA aliases for 437 and 850.
- **Verification at ab77994** (its own `-Quick`): win 585/588 (1 skipped; 2 failures,
  `FrostProcess.RunsFromPathLongerThanMaxPath` and `FrostProcess.PlatformPluginPathBoundary`, which exist at its
  base 6fb6826 and are fixed on `main` by the E1 launcher, ADR 0012), wsl 553/553.

#### Left
- The items in the M1 entry's "Deferred to the hardening phase (ADR 0031)", marked as `m1/encodings`'.
- No questions for the user; the orchestrator's decisions on the slice's questions are in the merge section above.

### Slice record: `m1/io-reactor-watch` (ADR 0020)

The slice kept no record in this log; this is its hand-off note, recorded at the merge. A lean slice of the
feature-first phase (ADR 0031): saved as the WIP commit e7daf37 before the PC restart, then finished by a lean agent
as one commit, e0eaf75, on 0110eff. Worktree `.claude\worktrees\m1-io-reactor-watch`. (Merge note: merged into
`main` as 4cce4c8 and pushed; the M1 entry above.)

#### Done
- **The asio reactor** (vcpkg asio 1.32.0, BSL-1.0, header-only, PRIVATE to frost_io): IOCP on Windows, epoll on
  Linux, run by 1 or 2 threads; completions resume coroutines through frost::sched; an ordered shutdown. ws2_32 is
  delay-loaded and WSAStartup is never called.
- **IFileWatcher.** Windows: ReadDirectoryChangesExW, then ReadDirectoryChangesW, then polling, with 8.3 expansion
  and Rescan on overflow. Linux: one shared inotify instance with watch and instance limit detection, and a
  fallback to polling on network file systems. Both: coalescing, debouncing, rename pairing, an atomic save
  reported as Modified, the temp-file filter, exclusions and non-recursive watches.
- **MemFsWatcher** on SimExecutor's clock, the deterministic double.
- **The io `TODO(M1)`s:** the 8.3 working-directory fallback for launches from long working directories, and
  English strerror text.
- **Landed early** (the spec's Phase B, finished in the WIP): async child pipes (`IProcessLauncher::launchAsync`,
  IAsyncProcess), a clean-room gitignore matcher checked against git, and `scanTree` (the gitignore-aware parallel
  scan) for `m1/shell-nav`.
- **Tests:** `io_unit_tests` and `io_integration_tests`; stress, perf and fuzz targets are written but left to the
  hardening phase.
- **Verification at e0eaf75:** win debug 919/924 (5 skipped), wsl debug 830/835 (5 skipped), format, frost_lint,
  licensecheck and featurecheck ok.

#### Left
- The items in the M1 entry's "Deferred to the hardening phase (ADR 0031)", marked as `m1/io-reactor-watch`'s.
- No questions for the user; the orchestrator's decisions on the slice's questions are in the merge section above.

### Slice record: `m1/storage` (ADR 0014)

The slice kept no record in this log; this is its hand-off note, recorded at the merge. A slice reviewed under the
old full process, before the switch (ADR 0031, Consequences): build, two independent reviews, fixes (4472c64), an
independent re-review of the fix commit (approve; weakening: no), and the re-review's one low item documented
(39837c1). Worktree `.claude\worktrees\m1-storage`, branch from `m0/foundation` (593e15f). (Merge note: merged into
`main` as e9c3214 and pushed; the M1 entry above.)

#### Done
- **A new `src/storage` layer** (frost::storage, FrostLayers rank 4, Qt-free, depends on io): SQLite 3.54.1 as an
  overlay port (blessing) and xxHash 0.8.4 (BSD-2-Clause), both linked PRIVATE.
- **Database, Statement and Transaction:** a Result API over SQLite in WAL mode with run-time build checks, hardened
  connections (DEFENSIVE, no DQS, untrusted schema, no extensions), a steady-deadline busy handler with interrupts,
  a WAL hook that never fails a commit, the win32-longpath VFS on Windows and one SQLite-to-ErrorCode table.
- **Stores:** schema versioning (application_id plus user_version, one transaction per migration), `openStore` with
  quick_check and quarantine of corrupt files (byte-identical copies under SQLite's EXCLUSIVE lock), removal in the
  safe order, and close within B20's 200 ms.
- **The hot-exit journal** (one EXCLUSIVE-locked journal per process, whole-entry puts in chunks with XXH3-128
  checksums, clean marks, a recovery scan that skips live journals and offers damaged ones for salvage) and **local
  history** (content-addressed revisions with byte-verified dedup, retention by age and size).
- **Fingerprints:** XXH3-64 and XXH3-128, canonical big-endian form and hex.
- **The fixes from the two reviews** (4472c64): POSIX quarantine and removal no longer act by name on a file another
  instance replaced while they waited (`SQLITE_FCNTL_HAS_MOVED`); `Transaction::rollback` never finishes while
  autocommit is 0; the history crash oracle compares content; Windows removal is deadline-bounded through
  `io::removeFile`. The re-review's one low was documentation: 39837c1 states the residual POSIX removal race
  accurately.
- **Tests** (`tests/storage`): unit (wrapper, schema and goldens, quarantine, journal, local history, a retention
  oracle, a fault-injecting VFS), integration (crash consistency by killing a child through IProcessLauncher,
  concurrency) and stress. Rows 218 and I2 of `tests/features/matrix.json` are `in-progress`.
- **Verification at 4472c64** (39837c1 changes comments and docs only): win debug 530/533 (1 skipped, plus the two
  FrostProcess long-path failures known on its pre-M0 base), wsl debug 504/504, storage win asan 189/189, wsl asan
  194/194, wsl tsan 194/194; lint, format, licence and featurecheck ok; with the HAS_MOVED check disabled and a
  single ROLLBACK attempt, the 5 tests aimed at them fail (mutation check); perf-smoke not run, coverage not
  measured. (Merge note: those failures and the skip no longer apply on `main`; the M1 entry above.)

#### Left
- The low item and the tooling gaps in the M1 entry's "Deferred to the hardening phase (ADR 0031)".
- The six questions in the M1 entry's "Questions for the user", marked as `m1/storage`'s.

### Slice record: `m1/theme-icons` (ADR 0015)

The slice kept no record in this log; this is its hand-off note, recorded at the merge. A standard-tier slice under
the old full process: design, critic, build, two independent reviews, fixes. The fix agent was cut off by the usage
limit, and a finisher ran the final verification and committed the fixes (73a5143). Worktree
`.claude\worktrees\m1-theme-icons`, branch from `m0/foundation` (593e15f). (Merge note: merged into `main` as
94ed47d and pushed; the M1 entry above.)

#### Done
- **A new `src/ui` layer** (frost::ui, Qt allowed), with the Qt-free frost::ui_model and frost::ui_theme_compiler
  (Qt Core) beside it.
- **FrostStyle**, a QProxyStyle over Fusion. The palette is applied in `polish` and through
  `QApplication::setPalette`, so OS palettes cannot leak in.
- **Themes:** a build-time `.theme.json` to blob compiler (`frost-themec`; no JSON parsing at start-up, a bounded
  duplicate-key pre-scan). Glacier Dark, Light, Classic and High Contrast, plus Sync with OS on Windows and Linux;
  when the chosen theme fails to load, glacier-dark is the fallback. Contrast tests: the island rule 1.20:1, and
  WCAG for High Contrast and for check-box borders.
- **Icons:** `frost-icon-baker` bakes Lucide SVGs (ISC) into atlases at 7 scales; Qt Svg is used only in the baker
  (frost-lint's `qt-svg` rule).
- **Fonts:** JetBrains Mono 2.304 and Inter 4.1 (OFL-1.1), pinned by SHA-256 in `resources/assets.lock.json` and
  checked by licensecheck's asset gate.
- **Compact mode and IDE zoom**, and offscreen screenshot goldens in both main themes at 100, 125, 150 and 175%;
  all match with 0 difference today.
- **Verification at 73a5143** (`verify -Full -Jobs 6`): win debug 502/505, release 505/508, asan 506/509 (each only
  the two FrostProcess long-path failures known on its pre-M0 base, plus 1 skip), wsl debug 467/467, asan 471/471,
  tsan 470/470 (the Qt widget tests 64/64, 0 TSan reports); lint, format, licence and featurecheck ok. (Merge note:
  those failures and the skip no longer apply on `main`; the M1 entry above.)

#### Left
- Five low items, recorded in ADR 0015: List and Tree selection contrast compositing, reserved theme keys, and a
  note on the 14 px design size.
- The nine questions in the M1 entry's "Questions for the user", marked as `m1/theme-icons`'s.

### Slice record: `m1/undo-anchors` (ADR 0017)

The slice kept no record in this log; this is its hand-off note, recorded at the merge. A core-tier slice: design,
critic, build, two independent reviews, fixes, then an independent re-review of the fix commit (approve; weakening:
no). Worktree `.claude\worktrees\m1-undo-anchors`, branch from `m1/piece-tree` (6fb6826). (Merge note: merged into
`main` as 3163d0b and pushed; the M1 entry above.)

#### Done
- **frost::text Document** (`src/text`, 81afd3a): biased anchors that resolve against later snapshots;
  SelectionSet (multi-caret, normalised and merged, with an origins map); and a transactional undo tree: groups,
  typing coalescing by time and kind, redo branches, IME preedit kept out of history, ChangeSets with a base
  version, `UndoState.stateId` for the dirty flag, and `committedText()`.
- **Review fixes** (7ae2ab5): coalesced delete runs keep whole pieces, so the history memory per deleting keystroke
  is no longer about 90 times that of typing; AnchorSet's path thresholds use measured factors; pruned redo branches
  are freed later rather than in the keystroke that prunes them; and the restore scan's finds no longer allocate.
- **Verification at 7ae2ab5:** `verify -Quick` win debug 513/516 (the two FrostProcess long-path failures then known
  on its pre-M0 base, and 1 skip), wsl debug 482/482; Windows Release text 139/139, stress 6/6, perf 3/3 twice with
  B5 asserted (typing p99 48.2 and 42.8 us, undo/redo p99 100.1 and 54.4 us); Windows ASan, WSL ASan+UBSan and WSL
  TSan 151/151 each on the text tests. (Merge note: those failures and the skip no longer apply on `main`; the M1
  entry above.)

#### Left
- Six low items, recorded in ADR 0017.
- The four questions in the M1 entry's "Questions for the user", marked as `m1/undo-anchors`'s.

### Slice record: `m1/input-keymap` (ADR 0016)

The slice kept no record in this log; this is its hand-off note, recorded at the merge. A standard-tier slice under
the old full process: design, critic, build, two independent reviews, fixes. Worktree
`.claude\worktrees\m1-input-keymap`, branch from `m0/foundation` (593e15f). (Merge note: merged into `main` as
3db37c5 and pushed; the M1 entry above.)

#### Done
- **frost::input** (`src/input`, layer rank 4, Qt-free): the shortcut matcher (chords, two-stroke sequences, AltGr
  disambiguation from Qt's per-side `nativeModifiers` bits on Windows, dead keys, double Shift suppressed during
  IME composition, autorepeat after a swallowed sequence); simulated de-DE, pl-PL and fr-FR (KBDFR, the legacy
  AZERTY) layouts for the M1 exit's shortcut tests, so no layout is ever switched on the machine; the
  IntelliJ-compatible keymap as our own data (shortcut facts from JetBrains' public help pages and reference cards
  only; no JetBrains files or code); the action registry and the Find Action model.
- **frost::ui_input** (`src/ui/input`): the thin QKeyEvent adapter, with a scan-code fallback for synthesized
  events.
- **Verification at c78db87:** win debug 634/637 (the two FrostProcess long-path failures then known on its pre-M0
  base, and 1 skip), wsl debug 596/596, win asan (slice tests) 270/270, wsl asan+ubsan and tsan (slice tests)
  263/263 each. (Merge note: those failures and the skip no longer apply on `main`; the M1 entry above.)
- **Release numbers** (REF-W1): Find Action 0.42 ms (bound 2 ms); the B5 matcher feed 17 ns per event (bound 2 us).

#### Left
- Six low items (the slice's count), recorded in ADR 0016: its Consequences and known approximations, and the
  `TODO(M1)`, `TODO(M2)` and `TODO(M11)` markers in `src/input` and `tests/input`.
- The six questions above, marked `m1/input-keymap`.

### Slice record: `m1/piece-tree`, acting on two independent reviews

Two independent reviews of c8757f3: one approves, one asks for changes. Neither found a correctness,
memory-safety or concurrency defect in `src/text`. Together they report one medium and seven low findings, all in
test tooling, docs and the clean-room record. Every finding is fixed or recorded; one question for you is below.
Committed on `m1/piece-tree`, not merged or pushed. Every Windows test ran through `run_hidden_nobox.py`; no
window opened on your desktop. (Merge note: merged into `main` and pushed; the M1 entry above.)

#### Done
- **Medium, the stress test's reproduction command.** `TextStress.Differential` runs 64 queries per full check,
  but the command it printed re-ran the seed through `TextDifferential.Quick` with its fixed 16. The verify RNG
  draws differently with 16 queries, so a failure found by the later draws could pass under the printed command.
  `text_ops` now has `quickSettings`, which parses `FROST_TEXT_SEED`, `_OPS`, `_CHECK_EVERY`, the new
  `FROST_TEXT_QUERIES` and `_THREADS` and rejects bad values (InvalidArgument; zero threads too, which used to run
  no seed), and `reproduceCommand(SeedRun)`, which sets every SeedRun field. Both tests print it. New tests:
  `TextDifferential.ReproduceCommandRoundTrips` and `TextDifferential.SettingsDefaultsAndBadValues`.
- **Low, the buffer limit was never fuzzed.** One differential seed in seven (`seedBufferLimit`, `seed % 7 == 3`)
  and 30 of the 256 values of a fuzz input's first byte now run with a small `maxBufferBytes` (`limitBuffer`).
  Edits, batches, loads and the invalid op's near-limit branch then meet check 5. `DriverStats::overLimit` counts
  these rejections, `TextDifferential.Quick` expects some, and the stress test prints the count. No committed
  corpus file changes meaning: none has a first byte in the new range. The first mapping, `(seed / 24) % 8 == 7`,
  chose no seed in the default-scale stress runs (seeds 1,000,000-1,000,049; the first `-Full` printed
  "0 rejections by the buffer limit"). Any 7 consecutive seeds include one of the new mapping's seeds.
- **Low, the fuzz smoke was not hermetic.** The new setup fixture `fuzz.<name>.reset`
  (`cmake/FrostFuzzResetWork.cmake`) empties `fuzz-work/<name>` before each run, so every run starts from the
  committed corpus. Fuzz trees now count two tests (`win fuzz 2/2`, `wsl fuzz 2/2`).
- **Low, docs:** `snapshot.hpp` and ADR 0013 D7 now say that `chunks()` and `linesFrom()` copy the snapshot (four
  counter operations per call). The ADR's tree height for 256 MiB is now 4, not 3: 16^3 = 4096 leaves is the most
  height 3 holds, and `TextPerf.LoadThroughput` now prints the height. D8 now says where the LSP-replay property is
  checked: at each full check, not after every op. Two comment fixes: `mergeSiblings` holds "at least B", and the
  harness takes bytes `[2, 2+L)`.
- **Low, clean-room record:** `text_summary.hpp` and ADR 0013's Sources now record where TextSummary's
  line-metric design came from, and the review's note that the line fields resemble those of Zed's GPL rope
  crate. That crate was not opened. See the question below.
- **Mutation checks** (Debug, each reverted afterwards; `git diff src/text/src` is empty). Each mutant made the new
  tests fail:
  - (A) the command without `FROST_TEXT_QUERIES`, and (B) Quick ignoring that variable: the round-trip test fails.
  - Removing the size check from (C) `applyEdits`, (D) `replace` or (E) `fromUtf8`: Quick fails 3, 29 and 12
    seeds, the first being seed 3, 3 and 10. All three were also killed under the first mapping, where the
    printed command reproduced C's first failing seed (171) on its own.
  - (F) no limited seeds: Quick fails its `overLimit > 0` expectation.
  The reviewer's surviving mutant was C. These runs used the final mapping: Quick had 486 limit rejections, and
  the 1M-op stress run in Release had 2218.
- **Verification** (`run_hidden_nobox.py`, `-Jobs 4`, `night.py build-gate` before every build and long run):
  - `verify.ps1 -Full`, twice: first on the first mapping (21 min 49 s), then on the final code (20 min 26 s).
    Both gave win debug 435/438 (1 skipped), release 441/444 (1 skipped), asan 442/445 (1 skipped), fuzz 2/2; wsl
    debug 404/404, asan 411/411, tsan 410/410, fuzz 2/2. format, frost_lint (348 files), licensecheck and
    featurecheck were ok. The only failures are the known `FrostProcess.RunsFromPathLongerThanMaxPath` and
    `FrostProcess.PlatformPluginPathBoundary`; the skip is `FrostProcess.ReportsLongPathLimitCleanly`.
  - The final `verify.ps1 -Quick`, after the long runs and the docs: win debug 435/438 (1 skipped; the same two
    known failures), wsl debug 404/404, all checks ok, 105 s wall. Only this log entry changed after it.
  - Every text stress case stays under its 120 s ceiling. The longest are WSL ASan Differential at 55.6 s, WSL
    TSan Differential at 48.9 s and Windows ASan Differential at 31.2 s. `TextDifferential.Quick` takes 6.0 s in
    Windows Debug and 5.7 s in WSL Debug.
  - (Merge note: the known failures and the skip do not apply on `main`, which has `m0/longpath`; the M1 entry
    above.)
- **M1 exit runs, repeated on the final code** (run beside each other; ADR 0013 has the details):
  - The 10M-op differential in Windows Release: **0 mismatches**, 1,126,249 full checks, 21,367 rejections by the
    buffer limit, 161.4 s.
  - A **clean 10-minute fuzz on each OS**, each starting from an empty work corpus. Windows: 381289 runs,
    634 exec/s. Linux: 386400 runs, 642 exec/s. No artifacts on either.
- `TextPerf.LoadThroughput` at 256 MiB now prints height 4 (the ADR's corrected value).

#### Next
- Merge `m1/piece-tree` once M0 is signed off and you have answered the provenance question (CLAUDE.md: text,
  core and io had their independent review; these fixes touch only comments in `src/text`). (Merge note: merged
  after M0's sign-off with the question still open, on the basis of option (a); the M1 entry above.)
- Then `m1/undo-anchors`, `m1/encodings`, `m1/large-file` and the editor model, as in the record below.

#### Blockers
- None new. The two known FrostProcess failures still wait for `m0/longpath`. (Merge note: `m0/longpath` is on
  `main`; they no longer apply.)

#### Questions for the user
- **TextSummary provenance (clean room).** The second review noted that TextSummary's line metrics
  (`firstLineChars`, `lastLineChars`, `lastLineUtf16`, `longestLineChars`, `longestLine`) and the non-CRLF combine
  rule match, field for field, the `TextSummary` of Zed's rope crate. That crate is GPL, and PLAN.md section 3
  lists it as off-limits. The review found no evidence of copying, and found the CR, CRLF and lone-CR rules,
  `lineFeeds`, per-byte counting and tie-breaking original. The slice's source record says the crate was not
  opened. The record now states this in ADR 0013 and in a provenance comment in `text_summary.hpp`. Is that record
  enough, or do you want something else? For example, a redesign of the line fields, or a citation of a public
  description such as Zed's "Rope & SumTree" blog post, which this session has not read. (Merge note: asked again,
  with options, in the M1 entry above.)

### Slice record: M1 first slice, the frost::text piece tree (`m1/piece-tree`)

M1 started while M0 waits for sign-off (your instruction on 2026-11-01). Branch `m1/piece-tree` from
`m0/foundation` (593e15f), worktree `.claude\worktrees\m1-piece-tree`; committed, not merged or pushed. Design,
sources and measurements: ADR 0013. Every Windows test ran through `run_hidden_nobox.py` (a private desktop with
error boxes off); no window opened on your desktop.

#### Done
- **frost::text** (`src/text`, layer rank 4): the generic persistent `SumTree<Traits, B>` (ref-counted B+tree,
  B = 8), the piece tree over append-only UTF-8 storage, `TextSummary` (64 B), O(1) lock-free `Snapshot`s,
  `TextBuffer` with insert/erase/replace, atomic `applyEdits` and `restore`, each returning `TextChange`s normalised
  to line-break boundaries (D8), conversions between byte offsets, `Point`, `Utf16Point` and UTF-16 offsets with
  documented round-trip rules, chunk and line iteration, `summaryOf`, `checkInvariants`, and stateless typing
  coalescing. Nothing from the spec's cut list was cut.
- **Core and io:** `Utf16Column` in `strong_type.hpp`; `io::validUtf8Prefix`, now behind `isValidUtf8`, tested
  against an independent encoder over every scalar value (`ValidUtf8PrefixMatchesEncoder`).
- **Tests** (`tests/text`): a brute-force oracle with its own bit-pattern UTF-8 decoder and an `OpDriver` shared by
  the differential, stress and fuzz tests; 62 `text_tests` (summary monoid, `SumTree` at B = 2, 3 and 8, 30 edge
  cases, the 200-seed differential, the concurrent-reader test), `text_stress_tests` and `text_perf_tests`. The
  shared test environment (`stressFull`, `kSanitized`, ...) moved to `tests/support/test_env.hpp`.
- **Fuzzing:** `FROST_FUZZ`, `cmake/FrostFuzz.cmake`, presets `win-clangcl-fuzz` (/MT) and `linux-clang-fuzz`, the
  first target `text_piece_tree` with a 30-file corpus, the corpus replay `fuzz_replay.text_piece_tree` (label unit)
  in every normal tree, and the fuzz legs in `verify -Full` on both OSes (60 s per target).
- **Verification** (`run_hidden_nobox.py`, `-Jobs 4`, after `night.py build-gate`):
  - `verify.ps1 -Quick`: win debug 433/436 (1 skipped), wsl debug 402/402, format, frost_lint, licensecheck and
    featurecheck ok. Run twice: 136 s wall (rebuilding the reformatted text sources) and, on the final tree, 132 s
    (rebuilding everything that includes `snapshot.hpp` after a comment change).
  - `verify.ps1 -Full`: win debug 433/436 (1 skipped), release 439/442 (1 skipped), asan 440/443 (1 skipped), fuzz
    1/1; wsl debug 402/402, asan 409/409, tsan 408/408, fuzz 1/1; all checks ok. 27 min 9 s wall, most of it the
    first build of this worktree's ASan trees on both OSes. It ran before the last change, which only adds a comment
    to `snapshot.hpp` (the `TODO(M1)` on releasing big trees) and fills in the docs; the second `-Quick` covers it.
  - The only failures are the known `FrostProcess.RunsFromPathLongerThanMaxPath` and
    `FrostProcess.PlatformPluginPathBoundary` (they fail until `m0/longpath` lands); the skip is
    `FrostProcess.ReportsLongPathLimitCleanly`. (Merge note: `m0/longpath` has landed; the M1 entry above.)
- **Text test times and scales** (ADR 0013 has the table): `TextDifferential.Quick` 8.2 s in Windows Debug (ceiling
  15 s; 4 threads), 6.1 s in WSL Debug; every other unit case at most 0.9 s in Windows Debug. All text unit cases
  together: 11.7 s Windows Debug, 8.3 s WSL Debug. Stress cases in `-Full`, longest first: WSL ASan Differential
  66.7 s (200k ops), Windows ASan Differential 55.8 s (500k), WSL TSan Differential 52.6 s (300k), Windows ASan
  ConcurrentReaders 45.1 s; every case is under its 120 s ceiling.
- **B28 effect:** the text tests add about 12 s (Windows) and 8 s (WSL) to `verify -Quick`'s test steps, inside the
  30 s per OS the slice allows; the test steps now take 58.6 s and 25.2 s. ADR 0010 measured `verify -Quick` at
  p50 82.3 s after a one-.cpp change; this slice's two runs took 136 s and 132 s, each after a change that rebuilt
  the text library and its four test executables on both OSes, so they are not B28 samples. Both stay far inside
  B28's p50 5 min. Re-measuring B28 with ADR 0010's harness is part of its M1 follow-up.
- **Perf** (Windows Release, REF-W1, you at the PC): `TextPerf.EditLatency` p50 9.7 us, p99 22.2 us against the
  0.25 ms text-side sub-budget of B5 (ADR 0013, decision 9; asserted in optimised builds); load 0.98 GB/s, F1
  projection 2.03 s and 39.9 MB of tree nodes (the B15 risk in ADR 0013, decision 6); seek p99 3-16 us.
- **Fuzz throughput** (60 s smoke, ASan): Windows 1484 exec/s on the first run, 940 exec/s in `-Full` (a larger
  work corpus); Linux (ASan + UBSan) 1079 exec/s; target 200. Caps unchanged.
- **M1 exit runs** (after `night.py build-gate`): the 10M-op differential in Release, **0 mismatches on both OSes**
  (Windows 217.5 s through `run_hidden_nobox.py`; WSL 166.1 s in the ext4 mirror), and a **clean 10-minute fuzz on
  each OS** in separate `FROST_FUZZ_SECONDS=600` trees (Windows 541 exec/s, Linux 575 exec/s; no artifacts). Both
  M1 exit criteria for the piece tree are met; the other M1 exit items wait for later slices.
- `tests/features/matrix.json` row 35 (text buffer, large files, undo) is `in-progress`.

#### Next
- An independent review of `m1/piece-tree` (it touches core, io and text) before any merge (CLAUDE.md). (Merge
  note: done, two reviews; the record above.)
- `m1/undo-anchors` (anchors, selections, the undo tree, precise restore changes by node identity), then
  `m1/encodings` and `m1/large-file` (mapped originals, B15 at the buffer level, the background release of big
  trees: `TODO(M1)`), and the editor model (reverse cursors, seek-forward, graphemes).

#### Blockers
- None for this slice. M0 sign-off (G1) and the M0 questions below are still open; `m0/longpath` decides the two
  known FrostProcess failures. (Merge note: M0 is signed off and `m0/longpath` is merged; entry "M0 complete".)

#### Questions for the user
- None new. ADR 0013 records the slice's decisions; none weakens a test, budget or warning.

## 2026-11-01 (afternoon): M0 complete

M0's exit is met. `m0/decisions` and `m0/longpath` are merged into `m0/foundation`, and this exit record follows
them: PLAN.md's M0 status and next-step lines, notes in ADRs 0011 and 0012, and pointers in the entries below. The
launch from a path over 260 characters, the last unmet criterion, is met by ADR 0012, on two decisions by the user.
The sign-off follows ADR 0011's G1: `verify -Full` on both platforms at `m0/foundation`'s final head, then, if it
is green, the annotated tag `m0` with its footer, `main` created from the tagged commit, and both pushed.
`verify -Full` ran green at c87c56a (Verification, below). The commit that records it, "M0: sign-off record"
(docs only), is the one tagged `m0` and the start of `main` (ADR 0011, G1 note). The work was done in the main
worktree, starting from `m0/foundation` at 593e15f, which was clean.

### Done
#### Landed on `m0/foundation`
- **52809c6**, `git merge --no-ff m0/decisions` (c0c3f3c). It brings ADR 0011 and the decisions it applies
  (7fb5a27), comment-accuracy round 5 (bc42ada), and the decisions check follow-ups with
  `X_VCPKG_REGISTRIES_CACHE` (c0c3f3c). No conflicts.
- **2d824ce**, `git merge --no-ff m0/longpath` (b9dd60f):
  - 67838d1: test children start on a private desktop;
  - 4c5533d: the launcher, with its review fixes in 33a329a;
  - 2f40f9f: the short-junction restart, with its review fixes in b9dd60f;
  - ADR 0012.

  Three header comments conflicted: `cmake/FrostLayers.cmake`, `tests/cmake/check_runtime_dlls.cmake` and the
  fixture's `shared/CMakeLists.txt`. Each keeps round 5's corrections and adds `m0/longpath`'s shared libraries.
  The merged tree's non-comment lines in those files equal `m0/longpath`'s.
- **The exit record** (09f428f): PLAN.md's M0 status paragraph and next-step line; notes in ADR 0011 (E1,
  E4, E5, G1, G3, Consequences) and ADR 0012 (the on-screen restart, the shell's limit); this entry; and the
  decided and done pointers in the entries below. Its commit message gives the on-screen restart's time as about
  16:00; it was about 16:30 (the fixes below).
- **c87c56a**, the exit record's fixes. A read-only check of 09f428f found 12 docs issues, all fixed in c87c56a,
  docs only, together with the on-screen README and the demo pack:
  - the restart's time (about 16:30, not 16:00);
  - the M0 status line's "S1 (ADR 0007, proposed)", now accepted;
  - the shell's limit, now marked as partly inferred (one ShellExecuteW at 310 units was measured);
  - the full list of refusals (ADR 0012, Consequences, "New refusals") instead of "two";
  - what is tested with long paths ineffective (8 lengths, `StartsWithLongPathsIneffective`);
  - which GUI starts were tested at which lengths;
  - "no measurable B1 cost on screen" instead of "no B1 cost";
  - the on-screen README's evidence gaps: the CreateProcessW runs' script was not saved, the `.lnk` caveat, and
    "within about 0.2 s" (every `after_s` is 0.202, the polling interval by the look of it);
  - in the demo pack, row 16 back to pending until the push, its section 1 intro, and the new questions renamed
    LP1 and LP2, away from PLAN's load stages L0-L4;
  - which commit gets the tag (ADR 0011, G1 note).
- **The sign-off record** (the commit tagged `m0`): the `-Full` footer of c87c56a here and in the demo pack,
  docs only.
- **Not merged:** `m0/e4-asan-runtime` (19157a8). It stays pushed for the record (E4, below).

#### E1 in short: frost starts from any path length (ADR 0012)
- **The switch does not lift the loader's limit.** LongPathsEnabled=1 has been on since this morning. The
  loader still refuses a plain path over 250 UTF-16 units for any DLL that embeds RT_MANIFEST 2, which every Qt
  DLL and plugin and clang's ASan runtime do. The `\\?\` form of the same path loads at any length (ADR 0011,
  Measurements; ADR 0012, Context).
- **The launcher** (4c5533d, review fixes 33a329a). frost.exe is now a small launcher. It uses the static CRT and
  imports KERNEL32.dll only. It loads frost_app.dll, and in ASan trees the ASan runtime, through `\\?\` paths.
  frost_app.dll then pins Qt's platform plugin through `\\?\` before QApplication exists. Qt's DLLs are not
  modified. The spike held the M0 criterion in 132 of 132 cells. The launcher's B1 cost is +0.1 to +1.0 ms
  offscreen, and on screen it measured -1.9 ms, which is within noise (below).
- **The GPU driver's MAX_PATH crash** (found by the review of 4c5533d). With Qt's native platform plugin, the GUI
  and `--selftest=onscreen` died from an image path of 260 units (MAX_PATH) on. The cause is a fail-fast
  (0xC0000409) in the DllMain of nvldumdx.dll, NVIDIA's user-mode driver loader. A python.exe that creates a
  Direct3D 11 device dies the same way, so the limit is the driver's and applies to any process.
- **The junction restart** (2f40f9f, review fixes b9dd60f). From an image path of 260 units or more, a start
  that may load a GPU driver restarts through `%LOCALAPPDATA%\FrostIDE\i\<hash>`. That is a junction to the
  install directory, which needs no administrator rights, and the launcher waits for the restarted frost and
  returns its status. The review fixes:
  - state honestly what holding the link guarantees;
  - refuse the restart for an elevated frost;
  - keep the restart marker only when it names the launcher's own image file.
- **Matrix row I7 is green**, with six acceptance tests (E5, below).
- **Evidence**, under `E:\FrostBuilds\perf\m0\longpaths-on\`:
  - `run.log` and `scripts\`: the 09:00 measurement with the switch on;
  - `probe\README.txt` (facts 1-32) and `launcher-spike\README.txt` (facts 1-22);
  - `launcher-impl\`: test results, `timing_ab.json` and `review-fixes\`;
  - `launcher-impl\junction\`: the premise, file-system facts and cost probes, and `review-fixes\verify_full.log`,
    the -Full at b9dd60f;
  - `launcher-impl\onscreen\README.txt` and `launcher-impl\b1-onscreen\README.txt`: the on-screen checks.

#### The user's decisions
- About 11:00, of "Approve stripping", "Use the launcher design" and "Neither for now": **"Use the launcher
  design"** (ADR 0012, Context).
- About 14:15, of "Restart via short link (Recommended)", "Use 8.3 short names" and "Known limitation":
  **"Restart via short link (Recommended)"** (ADR 0012, Context).
- They rest on this morning's instruction, "Follow your own recommendation what to do. The path limit should be
  no problem now, I've enabled long paths" (ADR 0011).
- At about 14:35 the user also said: "You may run continuously until I stop you. You don't have to ask for
  permission to do any window testing etc. I will not be on my PC for a while possibly until tomorrow so please go
  ahead finishe M1, start M2 when M1 is finished and so on". That answers G1's separate question about starting
  M1.

#### On-screen checks on the user's desktop
- **14:20-14:26, approved by the user at the PC** (the Release launcher of 33a329a):
  - The driver's limit (`launcher-impl\onscreen\README.txt`). From a 210-unit image path the GUI showed its
    window and `--selftest=onscreen` passed on 'windows'. From 310 units both ended with 0xC0000409 after 0.1-0.3
    s, without a window. The python.exe Direct3D 11 control, started through `\\?\`, created a device at 246 and
    251 units and died at 260, 271 and 311.
  - B1 on screen (`launcher-impl\b1-onscreen\README.txt`), with `s1_first_frame --mode warm --runs 15` and the
    rounds interleaved. The single-image frost.exe had p50 197.5 ms and the launcher p50 195.6 ms, 24 valid runs
    each. The launcher has no measurable B1 cost on screen (-1.9 ms, within noise). **B1 warm still fails**: its
    target is p50 150 ms. It stays M1's target (ADR 0011, A3).
- **About 16:30, while the user was away**, under the 14:35 permission (the Release build of b9dd60f;
  `launcher-impl\onscreen\README.txt`, `restart_fg.json`, `restart_fg2.json`):
  - The restart is confirmed in the foreground. The runs used CreateProcessW, as a terminal or a script starts a
    program, and alternated 210 and 310 units, twice each. In every run a Qt window was visible within about 0.2
    s of the start, and it was the foreground window. From 310 units the window belonged to the restarted
    process. One junction was created and then reused, and the launcher exited 0 after WM_CLOSE. So
    AllowSetForegroundWindow is not needed on this path. The script of these runs was not saved; the README
    records their method.
  - The shell's limit, partly inferred. One direct ShellExecuteW of the 310-unit frost.exe returned 5: no window
    and no junction appeared. Inferred, not measured: that the path's length causes the 5 (no shorter-path
    control was run), and that Explorer and shortcuts, which start programs through the shell, fail the same way
    (neither was tried). A terminal or script launch works. If the inference holds, this is a residual limit of
    Windows, not of frost; ADR 0012's Consequences record it. Only 310 units was tried. The `.lnk` run shows
    less: the shortcut could not be given the 310-unit target in the first place.

#### E4 closed, E5 and G3 done
- **E4: closed without merging `m0/e4-asan-runtime`.** Its ASan case now passes for a real reason. The runtime
  is no longer a static import of frost.exe, and the launcher loads it through `\\?\`. 4c5533d replaced
  `PlatformPluginPathBoundary` with tests that assert at least as much, and they pass in the ASan tree (419/419
  at b9dd60f). Stripping the runtime's manifest also belonged to "Approve stripping", the option the user passed
  over. The branch stays pushed at 19157a8 (ADR 0011, E4's outcome).
- **E5: done.** I7 is `green`, with `FrostProcess.SelfTestPasses`, `StartsFromEveryDirectoryLength`,
  `StartsWithLongPathsIneffective`, `RunsFromPathLongerThanMaxPath`, `SelfTestOnScreenFromEveryImagePathLength`
  and `GuiStartFromALongPathShowsItsWindow` as its acceptance tests.
- **G3: done.** The comment-accuracy round over the E1 fix is `m0/longpath`'s reviews, whose findings are fixed
  in 33a329a and b9dd60f. The refusal message with the LongPathsEnabled advice is gone.

#### Verification
- `m0/longpath` at b9dd60f, `tools\verify.ps1 -Full -Jobs 4` on a hidden desktop: win debug 415/415, win release
  418/418, win asan 419/419, wsl debug 335/335, wsl asan 339/339, wsl tsan 338/338, wsl licensecheck ok, format
  ok, frost_lint ok, licensecheck ok, featurecheck ok, tidy not-run.
- After each merge, on the merged tree: frost_lint ok (280 files, then 287), licensecheck ok, featurecheck ok, the
  tools tests 80/80 and `git diff --check` clean.
- This exit record (docs only): frost_lint ok, featurecheck ok, licensecheck ok, `git diff --check` clean.
- `verify -Full` at `m0/foundation`'s final head (the sign-off): c87c56a, `tools\verify.ps1 -Full -Jobs 8` on a
  hidden desktop, 17:07-17:14, after `night.py build-gate` (no lock, 38.9 GB commit free), exit 0:
  `Verified: win debug 415/415, win release 418/418, win asan 419/419, wsl debug 335/335, wsl asan 339/339, wsl
  tsan 338/338, wsl licensecheck ok, format ok, frost_lint ok, licensecheck ok, featurecheck ok, tidy not-run`.
  I7's six acceptance tests show `[ OK ]` in the Release and ASan legs, none skipped. Evidence:
  `E:\FrostBuilds\perf\m0\signoff\` (`README.txt`, `verify_full.log`, the two ctest logs). The tagged sign-off
  record is c87c56a plus this footer, docs only.

### Next
- The sign-off (ADR 0011, G1), right after this commit: tag it `m0` (annotated, with the `-Full` footer and a
  note that `-Full` ran on its parent, c87c56a), create `main` from it, and push `m0/foundation`, `main`,
  `m0/decisions`, `m0/longpath` and the tag, without a force. Then the demo pack marks rows 15, 16, 18, 21 and
  26 as met.
- **Next: M1.** It is already under way. `m1/piece-tree` has frost::text's piece tree (ADR 0013, three commits,
  not merged). `m1/storage`, `m1/input-keymap` and `m1/theme-icons` have worktrees but no commits yet, and
  `m1/diff-merge`, `m1/encodings` and `m1/undo-anchors` have worktrees on `m1/piece-tree`'s head (6fb6826),
  created at about 16:45 (the state then).
- M1 work from the decisions is listed in ADR 0011's Consequences (A1-A4, B1, D1, D2, E3, F2, G3). ADR 0012
  adds its TODO(M1)s in `main.cpp`: code that starts frost again, writes logs or dumps, or registers frost must
  take the install directory from `restartedFrom`; an explicit AppUserModelID; and logging a failed
  non-platform preload in the GUI.
- ADR 0012's TODO(M2): sweep stale short links.

### Blockers
- None for M0: `-Full` is green at the final head (c87c56a).
- B1 warm fails: about 195 ms on screen against p50 150 ms. That is M1 work (ADR 0011, A3), not an M0 exit
  criterion.

### Questions for the user
- **The restart's cost: about 10 ms, against the "about 5 ms" in the option you chose.** The real
  `--selftest=onscreen` from 300 units pays +8.5 to +10.3 ms (paired p50 +9.0 and +9.7 ms). The stand-in without
  Qt pays +6.4 to +7.8 ms, about one more launcher start. Only GUI and on-screen starts from an image path of 260
  units or more pay it. No budget covers it. Is that acceptable, or should it be reduced? (ADR 0012,
  Measurements, "The short link")
- **An elevated frost from 260 units or more refuses to restart.** A frost started with "Run as administrator"
  from such a path exits with status 4 and a message. Programs of the same user that run without elevation could
  retarget the junction and so choose the code an elevated frost loads, which is the usual junction-based UAC
  bypass. So an elevated GUI start from a path that deep does not work. Is that acceptable? The alternatives (a
  DACL-protected link, an administrator-owned folder) and their costs are in ADR 0012's Alternatives. The refusal
  is not tested automatically, because no test can elevate without a prompt.

## 2026-11-01 (morning): M0 decisions

At about 09:10 the user answered the M0 questions (A1–G1 in the entry below, and E5, G2 and G3 from the demo
pack) with one instruction: "Follow your own recommendation what to do. The path limit should be no problem now,
I've enabled long paths". Every question is decided as recommended, on that instruction. Nine questions had an
ADR's recommendation (A1, A2, B2, B3, B7, C1, C3, D2 and F3); for the other 19 the session wrote its own into its
decision list after the instruction (ADR 0011, Context). ADR 0011 records each decision with its basis, its
consequence and where it is implemented. The work is on branch `m0/decisions`, from `m0/foundation` at 593e15f;
it is not merged and not pushed.

### Done
#### The decisions in short (ADR 0011)
- **A, renderer and first frame** (ADR 0007, now accepted). QRhi is M1's editor renderer on Windows; raster stays
  the golden oracle and the RDP/WARP fallback, and Linux keeps raster (A1). B6's missed and interval criteria are
  gated at M1, after a quiet-desktop control and PresentMon's present mode (A2, option (c)). B1 keeps 150/250 ms
  (A3). Cold B1 is measured after reboots, through a logon harness that M1 builds (A4).
- **B, ProjectHost and B23** (ADRs 0005 and 0006).
  - B1: option (i). Each ordinary reboot yields one cold S6 sample through the same harness. D3 stays provisional
    until 10 samples exist and the user has fixed B23's first-project value from them; 3 s stays the ceiling. M2
    depends on D3, so the samples are needed before M2.
  - B2: the trees target (1.5 s) stays provisional until M2's first trees measurement on R3.
  - B3: all five B23 preconditions of ADR 0006 decision 6 are in `budgets.json`.
  - B4: ProjectHost before L1 in a trusted root, with evaluation kept off the network until L1, is M2's target
    (answer 2). Waiting for L1 is the fallback; changing PLAN.md's network rule is rejected.
  - B5: the UWP workload waits for M2 (installer command below).
  - B6: S2's files in `%LOCALAPPDATA%\vcpkg` are deleted after a check: `downloads\` and `registries\` went at
    09:55; `archives\`, which is not S2's, is kept (below).
  - B7: R2b's Windows SDK prerequisite is 10.0.26100.0.
- **C, clangd index** (ADR 0008, now accepted). B24's M3 value of p50 18.4 s is confirmed, and the M3 gate runs
  on a quiet machine (C1). The corpus manifest pins R3's configuration (C2). C3 is noted, with no decision.
- **D, Tracy** (ADR 0009, now accepted). The dev-builds-only listener exception is granted under ADR 0009's
  conditions (D1, option (a)). Budget and perf runs never start Tracy (D2). PLAN.md's dependency entry has the
  new wording (D3).
- **E, start-up and paths.**
  - E1: the switch does not lift the limit (below). frost is to start from every directory length with the switch
    on or off; that is the `m0/longpath` work.
    - **Done** (afternoon; ADR 0012, merged in 2d824ce): met, through the launcher and the short-junction restart,
      on the user's decisions "Use the launcher design" and "Restart via short link (Recommended)". See the entry
      "2026-11-01 (afternoon): M0 complete".
  - E2: in M2, trusted user-script children get NoDefaultCurrentDirectoryInExePath stripped; restricted children
    keep it.
  - E3: in M1, frost::io refuses non-writable POSIX targets, and the SaveManager offers an explicit overwrite.
  - E4: if the E1 fix makes `PlatformPluginPathBoundary`'s ASan case pass, or makes it moot, `m0/e4-asan-runtime`
    is not merged and stays pushed for the record. Otherwise it is merged (option (d)).
    - **Closed** (afternoon; ADR 0011, E4's outcome): the launcher does both, so `m0/e4-asan-runtime` is not merged
      and stays pushed at 19157a8. See the entry "M0 complete".
  - E5: once the E1 fix lands, matrix row I7 gets `FrostProcess.SelfTestPasses` and the long-path launch tests
    as its acceptance tests.
    - **Done** (afternoon; ADR 0011, E5's outcome): I7 is `green` with six acceptance tests. See the entry "M0
      complete".
- **F, machine and tooling.** No action on G HUB (F1). No Linux sccache; M1 caches or avoids the FindOpenGL
  searches instead (F2, below; done on 2026-11-02). B28 reads the full default build, and its method fixes the probe files and
  the job counts (F3; ADR 0010 decision 2 accepted).
- **G, sign-off.** M0 is signed off once `verify -Full` is green on both platforms at `m0/foundation`'s final
  head and every item is recorded. Then that commit is tagged `m0` (annotated, with the `-Full` footer), `main` is
  created from it, and both are pushed. Starting M1 is a separate question (G1). ADR 0002 is accepted (G2). One
  more comment-accuracy round covers the `m0/dll-copy` build code (done: round 5, below) and the E1 fix
  (`m0/longpath`'s review), and the POSIX strerror text gets a TODO(M1) (G3).
  - **Afternoon:** G3's round over the E1 fix is done (`m0/longpath`'s reviews, fixed in 33a329a and b9dd60f).
    G1's conditions are met apart from `verify -Full` at the final head, which the sign-off runs before it tags
    `m0` and creates `main`. The user answered the M1 question at about 14:35. See the entry "M0 complete".

#### Applied on `m0/decisions`
- `docs/adr/0011-m0-decisions.md` (new).
- ADR statuses, each with a "Decided 2026-11-01 (ADR 0011)" note beside the original text, which is kept: 0002
  (accepted); 0006 (decisions 2, 3 and 6, and the trees proposal); 0007 (decision 1, question 2's option (c),
  questions 3 and 4); 0008 (decisions 1 and 2, the R3 pin); 0009 (the exception, so items 2–9; item 3's rule; the
  wording); 0010 (decision 2).
- PLAN.md: B23's row note (B2) and the S6 spike-list line (B1, B2), the Tracy wording (D3), R2b's Windows SDK in
  section 4 (B7), and in the M0 spike list the S7 sentence, now confirmed (C1), and the Tracy version line, now
  0.14.1 (D3, ADR 0009). Nothing else.
- `tools\env.ps1`: `X_VCPKG_REGISTRIES_CACHE` sends vcpkg's registry clones to `<SDK root>\vcpkg-registries`,
  created up front like the other caches (B6). `tests/tools/test_windows_scripts.py`'s cache test checks it, and
  it now clears the variables before it dot-sources `env.ps1`, so a value inherited from the calling session
  cannot pass. Against the old `env.ps1` the test fails ("X_VCPKG_REGISTRIES_CACHE= is not under E:\sdk"), also
  with the variable set in the calling session.
- `tests/perf/budgets.json`: B23's five preconditions and its trees note, B24's M3 note (now confirmed) and
  B28's method. No target value changed. `plan_target` of B23 follows PLAN.md's new cell, as
  `tests/tools/test_budgets.py` requires.
- `tests/corpus/manifest.json`: R2b's SDK prerequisite, and an R3 `configuration` with S7's configure command
  (placeholders for the checkout and the SDK root). The manifest test in `tests/tools/test_corpus_fetch.py` now
  asserts both pins; against the old manifest it fails.
- Comments only: the TODO(M2) on `ProcessSpec::environment` records E2's decision; new TODO(M1)s at
  `writeFileAtomic`'s read-only paragraph (E3) and at `errnoError`'s strerror text (G3).

#### Comment-accuracy round 5: the `m0/dll-copy` build code (G3, first part; bc42ada)
- Covered `cmake/FrostLayers.cmake`'s runtime-DLL pass, `tests/cmake/check_runtime_dlls.cmake` and its fixture
  (`tests/cmake/runtime_dlls_fixture/`). 9 findings, all applied in bc42ada, comments only: no CMake command,
  argument or test step changed.
  - `FrostLayers.cmake` (6): the header names the runtime-DLL pass (`frost_copy_runtime_dlls` and the deferred
    `_frost_add_runtime_dll_copies`) and says its output-directory checks run on every platform; the race first
    failed in the merged tree's verify (87f376a, the merge of `m0/s1`), and 51e9a05 was the stopgap; vcpkg's
    installed `bin` directory does not exist while the triplets link statically (it is not "empty"); the copy
    target's name; the cost note cites `Budget: B28.`; CMP0112 covers `$<TARGET_FILE_DIR>`, and
    `$<TARGET_RUNTIME_DLLS>` adds no dependency either; `frost_add_test`'s doc (TEST options and
    `frost_copy_runtime_dlls`).
  - `check_runtime_dlls.cmake` (2): the same race reference; steps 4 and 5 claim only what the script checks.
  - The fixture's `shared/CMakeLists.txt` (1): four executables in all.
- Verified (bc42ada's footer): `tools\verify.ps1 -Quick -Jobs 4` **FAILED** in 2 tests: win debug 365/368
  (1 skipped, 2 failed: `FrostProcess.RunsFromPathLongerThanMaxPath` and `FrostProcess.PlatformPluginPathBoundary`,
  the same two LongPathsEnabled=1 failures as 7fb5a27), `FrostRuntimeDlls.CopiesOncePerDirectory` passed, wsl
  debug 334/334, wsl licensecheck ok, format ok, frost_lint ok, licensecheck ok, featurecheck ok; frost_lint ok
  (280 files), `git diff --check` clean, the diff holds comment lines only.
- Left for G3: the round over the E1 fix, which is `m0/longpath`'s review.

#### Long paths with LongPathsEnabled = 1 (E1, E4)
- Measured at 09:00 with the switch on, by the method of the `-Full` finding (`exit-full\scripts`), on the
  Release, Debug and ASan builds of frost.exe from `-Full` at 2c499a2. ADR 0011 has the table. Log:
  `E:\FrostBuilds\perf\m0\longpaths-on\run.log`; the scripts and `results.jsonl` are in its `scripts\`.
- **The switch does not lift the limit.** Every DLL that embeds RT_MANIFEST 2 still fails to load beyond 250
  UTF-16 units, at the same lengths as with the switch off.
- **frost is now worse on this machine.** Its start-up check trusts the switch and no longer refuses:
  - Release: at 225 units the self-test passes. From 226 to 235 units (the plugin at 251–260) the run times out
    at 60 s: Qt fails to load the plugin and waits on its message box (on the hidden desktop). From 236 to 249
    units frost ends with 0xC0000106 before `main`, as before. At 250 (the `\\?\` launch) it times out again.
  - Debug: the same pattern one unit earlier, with 0xC0000409 (Qt's qFatal) instead of the timeouts: 224 passes,
    225–234 and 250 abort, 235–249 end with 0xC0000106.
  - ASan: 0xC0000106 from 218 to 249 units, so `PlatformPluginPathBoundary` (225 and 226 units) still fails in
    the ASan tree; at 250 it times out.
  - The ranges are sampled at their ends only.
- With the switch off, frost refused cleanly (exit 1) from 226 units (Release) or 225 (Debug) to the start of the
  0xC0000106 range, and from 250 on. Until the E1 fix lands, frost started from such a directory here shows a
  dialog or aborts, and the refusal message's advice to turn the switch on is wrong (G3: the E1 fix replaces it).
- `FrostProcess.RunsFromPathLongerThanMaxPath` no longer skips, and `ReportsLongPathLimitCleanly` now skips: both
  follow the switch. So the Windows legs of `verify` run the long-path tests against the new behaviour (see
  Verification).

#### B6: S2's vcpkg files deleted from C:; `archives\` kept
- Listed recursively (creation and modification times) on 2026-11-01: 4,204 files in 110 directories,
  558,106,723 bytes (532 MiB): `archives\` 6,292,779 bytes (3 files), `downloads\` 415,726,990 (1,040) and
  `registries\` 136,086,954 (3,161).
- No running process has its executable there or names the directory on its command line. Open handles were not
  enumerated: no handle tool is installed.
- Every entry was created on 2026-10-31, between 18:52:29 and 20:55:17. But 1,035 files and 3 directories have
  older modification times, back to 2018-01-28. All of them are in `downloads\tools\powershell-core-7.5.3-windows`
  (928 files, and 3 directories under `Modules\`), `downloads\tools\7zip-25.01-windows` (106 files) and
  `downloads\tools\ninja` (1 file), which vcpkg extracted at 20:55 from the archives it had just downloaded; the
  extraction kept the archives' timestamps (ADR 0005 says the same). The first count, "1,038 files" (also in
  7fb5a27's message), counted the 3 directories as files.
- `archives\` (18:52) holds binary-cache packages of gtest, vcpkg-cmake and vcpkg-cmake-config, FrostIDE's own
  dependencies. ADR 0005 says it predates S2's run and is not from it; most likely a FrostIDE configure without
  `tools\env.ps1` wrote it (not traced).
- Read by modification time, the check failed, so at first nothing was deleted. By creation time, `downloads\`
  (created 20:55:09–20:55:17) and `registries\` (created 20:54:53–20:55:08) both match S2's TerminalAppLib
  reference build (20:54:53–20:55:17 on 2026-10-31, ADR 0005).
- **Deleted at 09:55:** `%LOCALAPPDATA%\vcpkg\downloads` (1,040 files, 415,726,990 bytes, 396.5 MiB) and
  `%LOCALAPPDATA%\vcpkg\registries` (3,161 files, 136,086,954 bytes, 129.8 MiB).
- **Kept:** `%LOCALAPPDATA%\vcpkg\archives` (3 binary-cache zips, 6,292,779 bytes, 6.0 MiB, created
  18:52:29–18:52:47), because its origin is uncertain. It is all that `%LOCALAPPDATA%\vcpkg` now holds.
- **Third-party builds must run under `tools\env.ps1`** (dot-sourced), which sends vcpkg's downloads
  (`VCPKG_DOWNLOADS`), binary cache (`VCPKG_DEFAULT_BINARY_CACHE`) and, since this branch, registry clones
  (`X_VCPKG_REGISTRIES_CACHE`; unset, vcpkg uses `%LOCALAPPDATA%\vcpkg\registries`) to E:. Whether S2's run had
  `env.ps1` active is not recorded.

#### B5: the installer command for M2 (not run)
The user runs it from an elevated prompt when M2 evaluates TerminalAppLib:

```
"C:\Program Files (x86)\Microsoft Visual Studio\Installer\setup.exe" modify --installPath "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools" --add Microsoft.VisualStudio.Workload.UniversalBuildTools --add Microsoft.VisualStudio.ComponentGroup.UWP.VC.BuildTools --passive --norestart
```

- The IDs come from the installed instance's catalog (VS 2022 Build Tools 17.14.37710.0, instance 39ecdf9a) on
  2026-11-01. The workload is titled "WinUI application development build tools" there, and the component group
  "C++ (v143) Universal Windows Platform tools". The group brings C++/WinRT
  (`Microsoft.Windows.CppWinRT.Dev17`) and the ARM, ARM64 and ARM64EC compilers. The download size was not
  measured.
- TerminalAppLib sets `ApplicationType=Windows Store` (ADR 0005). Whether these two are enough for it is checked
  in M2; re-read the IDs from the catalog then, because the installer may have moved on.

#### F2
- Done (2026-11-02, `m1/verify-tooling`, ADR 0027): the Linux configure's two FindOpenGL `find_path` searches for
  `GL/glu.h` and `GL/xmesa.h` were slow because of the `/mnt` PATH entries; `verify.sh`'s WSL PATH filter removes
  their cost (a Linux re-configure from 30.45 s to 1.35 s).

#### Verification
- Checks in the worktree: frost-lint ok (280 files), featurecheck ok, `git diff --check` clean (staged tree), the
  tools tests 80/80 (frost_lint, licensecheck, featurecheck, corpus_fetch, budgets, windows_scripts), and
  clang-format on the three touched C++ files.
- `tools\verify.ps1 -Quick -Jobs 4` in the worktree after `night.py build-gate` (09:33–09:36, 164 s, a fresh
  build tree): **FAILED** on two Windows tests; everything else is green. `FAILED: Verified: win debug 365/368
  (1 skipped), wsl debug 334/334, wsl licensecheck ok, format ok, frost_lint ok, licensecheck ok, featurecheck ok,
  tidy not-run`.
  - The failures are `FrostProcess.RunsFromPathLongerThanMaxPath` and `FrostProcess.PlatformPluginPathBoundary`,
    both 0xC0000409 with Qt's "no Qt platform plugin could be initialized". The skip is now
    `ReportsLongPathLimitCleanly`. All three follow LongPathsEnabled: until today the first skipped and the second
    passed in this Debug tree. It is the switch-on behaviour measured at 09:00 (above), not this branch, which
    changes only comments in `src/`.
  - The same filter run from `m0/foundation`'s own Debug build (`E:\dev\FrostIDE\build\win-clangcl`, built by
    `-Full` at 2c499a2) fails the same two tests the same way. So `verify -Quick` is red on this machine for
    every branch until the E1 fix (`m0/longpath`) lands. This branch does not touch `src/app` or `tests/app`.
- The follow-ups to the decisions check (ADR 0011's Context, B1, B6 and G3, round 5's record, `env.ps1` and its
  test, PLAN.md's S7 and Tracy-version lines): frost-lint ok (280 files), licensecheck ok, featurecheck ok,
  `git diff --check` clean, and the tools tests 80/80 (`python -B -m unittest discover -s tests/tools`, with
  `tools\env.ps1` dot-sourced). No C++ changed, so nothing was built.

### Next
- `m0/longpath` (another workflow): the E1 fix, whose review is G3's comment-accuracy round over it. Then, in
  order: E4's outcome; I7's acceptance tests (E5); `verify -Full` on both platforms at `m0/foundation`'s final
  head; then G1 (tag `m0`, create `main`, push both).
- Merge `m0/decisions` after its review. PLAN.md's M0 status paragraph and next-step line are left for the final
  integration.
- M1, M2 and M3 work from the decisions: ADR 0011, Consequences.
- **Afternoon:** `m0/longpath` (E1, E4, E5) and `m0/decisions` are merged (2d824ce, 52809c6), and PLAN.md's two M0
  lines are updated. What remains is `-Full` at the final head, then G1 (entry "M0 complete").

### Blockers
- **Afternoon:** the E1 fix has landed (entry "M0 complete"). That resolves the second blocker below and the E1
  part of the first; the sign-off still waits on `-Full` at the final head.
- Sign-off waits on the E1 fix (`m0/longpath`) and on a green `verify -Full` (G1).
- With the switch on, frost started from a directory of 226–235 or 250+ units shows Qt's dialog or aborts, until
  the E1 fix lands. For the same reason `verify -Quick` on Windows fails two long-path tests on every branch here
  (Verification), so no branch meets CLAUDE.md's definition of done until then.

### Questions for the user
- None from this entry.

## 2026-11-01: M0 overnight run and exit verification (`m0/foundation`)

This entry consolidates the five entries that tonight's branches appended (S1 on 2026-10-31 and on 2026-11-01,
Tracy, S7 and B28) and adds the work that had none. Their facts are kept below. Their "Next" items are done or
carried into "Next": every branch is merged, and the integrated `verify -Quick` runs and tonight's `verify -Full`
cover the verification that the S7 entry still asked for before `m0/s7` merged. Their questions are in the
consolidated list at the end. Sources: `git log --oneline 8027101..HEAD`, ADRs 0003 and 0005–0010, and the merge
commits' messages.

### Done

#### Exit verification: one test fails; pushed under D23
- `tools\verify.ps1 -Full -Jobs 4` on 2c499a2, a clean tree, after `night.py build-gate` (04:50–04:59, 8 min
  21 s). **One test failed**; every other result is green.
  - Windows: debug 367/368 (1 skipped), release 370/371 (1 skipped), asan 370/372 (1 skipped, **1 failed**). The
    skip in all three is `FrostProcess.RunsFromPathLongerThanMaxPath` (LongPathsEnabled=0, question E1).
  - WSL (`verify.sh --full`): debug 334/334, asan (ASan+UBSan) 338/338, tsan 337/337, licensecheck ok.
  - Checks: format ok, frost_lint ok (279 files), licensecheck ok, featurecheck ok; tidy not-run (M1).
- **The failure.** `FrostProcess.PlatformPluginPathBoundary` in the Windows ASan tree (RelWithDebInfo): both of its
  launches of a copied frost.exe exit with 0xC0000106 (STATUS_NAME_TOO_LONG) before any frost code runs. Re-run
  alone it fails the same way, and the long-path tests beside it pass. It had never run in a Windows ASan tree: it
  came with d41f2a1, after the last `-Full`, and `m0/dll-copy` ran ASan for tests/sched and tests/io only.
- **Root cause, measured** on a hidden desktop with critical-error boxes off. frost::io's `launchPath` passes the
  plain path below MAX_PATH and the `\\?\` form from 260 units on. With LongPathsEnabled=0 and a plain launch, the
  loader refuses each DLL that frost.exe loads at start-up (its static imports beside it) and that embeds an
  isolation-aware manifest (RT_MANIFEST 2), once its path is longer than 250 UTF-16 units. That is the limit ADR
  0003 records for Qt's plugins, here hitting frost's static imports. The ASan runtime `clang_rt.asan_dynamic-x86_64.dll` (32 units, RT_MANIFEST 2) loads at 250 units
  and fails at 251, from a directory of 218 units. The test's two directories are 225 and 226 units (the plugin at
  250 and 251), so the test cannot pass in that tree as written.
- **The same gap in the product.** Release frost dies with 0xC0000106, and no message, from directories of 236 to
  249 units (`Qt6Widgets.dll` beyond 250 units); Debug does from 235 (`Qt6Widgetsd.dll`). Below that, the start-up
  check refuses cleanly (exit 1, from 226 units in Release). From 250 on, the `\\?\` launch starts frost and the
  check refuses cleanly again. No test covers 235–249, so only ASan showed it: its runtime has the longest name.
- No code or test changed on `m0/foundation`: e4f5756 records the finding in ADR 0003 (Consequences) and as a
  `TODO(M1)` at `kQtPluginPathLimitUnits`, docs and comments only. A pass in ASan was first thought to need either a
  skip, which weakens the gate, or a change to how frost starts. Option (d, revised) on the unmerged branch
  `m0/e4-asan-runtime` is a third way: a test-fixture change in the ASan tree only, with `-Full` green there and an
  approving review whose issues are handled, apart from one nit. All of it is question E4 (new).
- **Pushed at 05:24 under D23**, although `-Full` had failed. A push needs CLAUDE.md's definition of done
  (`verify -Quick` on Windows and `verify.sh` in WSL, both green) and an independent review of every branch, which
  were met; `-Full` gates the M0 sign-off (PLAN.md section 7, "Every milestone exit also requires"). 2741b57's footer
  shows the failure ("Branches" below).
- The `-Full` log, the measurement script, its results and the re-run are in `E:\FrostBuilds\perf\m0\exit-full\`
  (`README.txt` maps them).
- **sched's exit-scale TSan stress, re-run on 3563873: clean** (06:35–06:38, after `night.py build-gate`). The two
  sched exit criteria (TSan clean over 10k SimExecutor seeds; the real pool, 1M tasks × 100 iterations with
  cancellation) had been shown at the exit scale only by a run that ended on 2026-10-31 at 19:38. That was before
  a51c23b (`join()` on a ready handle, the shutdown flush, results taken once) and round 1 (23127ab) changed sched,
  and `-Full` runs the stress at its default 20 iterations. The re-run is
  `FROST_STRESS_FULL=1 TSAN_OPTIONS=halt_on_error=1 sched_stress_tests` in the WSL TSan tree (RelWithDebInfo) of
  verify.sh's mirror, synced as verify.sh does (0 paths differ). Ninja had nothing to rebuild in the sched targets,
  so the binary is `-Full`'s from 04:58. Exit 0, `[ PASSED ] 3 tests`, **no TSan report**:
  - SimExecutor: 10,000 seeds, 1,362,189 dispatches (as on 2026-10-31), 8 threads, 0.6 s.
  - ThreadPool: 100 × 1,000,000 tasks on 23 workers (low-lane cap 20), 8,461,798 skipped, 372,943 cut short,
    134.7 s; every invariant held in every iteration.
  - Deque: 20M items, 6 thieves, 37.9 s. Wall 178.5 s, peak RSS 427 MB.
  - Logs: `E:\FrostBuilds\perf\m0\sched-exit-scale-2026-11-01\` (`README.txt` maps them). ADR 0002's exit-scale
    table still shows the 2026-10-31 run.

#### Merged into `m0/foundation` tonight
Every M0 branch is merged, each with a verification footer on its merge commit (`m0/startup` came in as the single
commit d41f2a1, which carries its own).
- **frost::io** (`m0/io`, 008a2de; ADR 0003). Strict UTF-8 ⇄ UTF-16 conversion. Absolute-path rules for drive, UNC
  and `\\?\` forms, with normalisation and extended-length paths that work with LongPathsEnabled=0. One errno/Win32
  → ErrorCode mapping. `IFileSystem` with atomic same-directory writes that keep the target's mode, owner, group
  and access ACL on POSIX as far as allowed. `IProcessLauncher`: absolute executables, exact argv quoting, batch
  files refused, a kill-on-close job object or session, deadline-bounded communicate. The doubles MemFs and
  ScriptedProcessLauncher; `realProcessLauncher` replaces tests/support/process_runner. Independently reviewed in
  four rounds: the first found one high (the batch-file bypass), fixed in 6bbed4d; the review of 66dbabc passed.
- **Start-up hardening** (`m0/startup`, d41f2a1, one commit on 008a2de).
  - `hardenProcess()` is main()'s first statement: default DLL directories, `SetDllDirectoryW("")`, safe search mode
    and NoDefaultCurrentDirectoryInExePath=1, plus `/DEPENDENTLOADFLAG:0xA00` for frost.exe's static imports. The
    self-test checks both.
  - `suppressCrashDialogs()` for the command-line modes, so unattended runs never hang on a dialog.
  - `checkPluginPaths()` before QApplication exists: the platform plugin Qt is about to use must exist in
    `<exe dir>\platforms` and, while long paths are off, be within the 250-unit limit. Otherwise the self-test
    reports "FAIL plugin-paths" and exits 1, and the GUI shows "FrostIDE cannot start" and exits 4.
  - frost-lint rule `exe-search` bans SearchPathW, system, popen, the `_spawn*p`/`_exec*p` families, execvp and
    posix_spawnp.
  - The review's findings (verdict changes-needed) are handled in the same commit. `RunsFromPathLongerThanMaxPath`
    skips while the switch is off, so the M0 exit criterion stays visibly unmet (E1).
- **Comment-accuracy review, four rounds** (`m0/comments-1` to `m0/comments-4`), each fix pass checked
  independently. Comment fixes change no behaviour; each code defect found is fixed with a test that fails without
  the fix.
  - Round 1, compat, core, sched, tools and the build: 45 findings plus four corrections. Code defects: the `#embed`
    probe regex, STL hardening in sanitizer builds, `ThreadPool`'s noexcept constructor, featurecheck refusing to
    overwrite an invalid matrix.json, the layering check's regex, and frost-lint's exit status 2 for environment
    errors.
  - Round 2, frost::io and tests/support: 41 findings. Code defects: `createDirectories` through a dangling
    junction, MemFs verbatim roots, well-formed UTF-8 checks in `validateProcessSpec` under Windows rules, and waits
    with `Duration::max()` ending early.
  - Round 3, tests/perf (the probes and the S1 tools): 34 findings. Code defects: runs with `--inject-cpu-ms` no
    longer get a B6 verdict, and the run watchdog covers every key.
  - Round 4, src/app and tests/app: 19 findings. Code defects: Qt no longer sees the arguments after `--`, so
    `-platform` cannot bypass the plugin check, and `PlatformPluginPathBoundary` counts UTF-16 units. The 250-unit
    limit is the Windows loader's, for DLLs with RT_MANIFEST 2, not Qt's; ADR 0003 says so since 5e90b49. Whether
    LongPathsEnabled=1 lifts it is unmeasured.
- **sccache** (on `m0/comments-1`: b03609d, 8e1e46e). `cmake/FrostCompilerCache.cmake` sets the compiler launcher
  when the pinned sccache 0.19.0 is found, on Windows only (Linux has no pin, F2), and requires `SCCACHE_DIR` on E:.
  The clang-cl pins are now spelled `-vctoolsdir<dir>`, `-winsdkdir<dir>`, `-winsdkversion<v>`. With the old
  spelling every compile was non-cacheable, and clang-cl ignored `/winsdkversion:<v>`, so the compile-side SDK
  version was never pinned (ADR 0001 amendment; REF-W1 has only 10.0.26100.0). A cached sccache path that fails its
  check is searched for again (CTest `FrostCompilerCache.RechecksCachedSccache`). The branch also moved the .NET
  caches to E: in `tools/env.ps1` and added bootstrap.ps1's Python 3.11 check.
- **Runtime-DLL copy race** (`m0/dll-copy`: 6494415, 1252a18, 5978075; stopgap 51e9a05). The first verify of the
  merged tree failed its Windows Debug build with "open_for_read(...Qt6Widgetsd.dll): permission denied". vcpkg's
  z-applocal POST_BUILD step of one executable read a DLL while another executable's POST_BUILD copy wrote it into
  the same output directory. The race was also latent in tests/app, and in the ASan tree for tests/sched, tests/io
  and the S1 tools. Now each output directory has one copy target, `frost_runtime_dlls_<dir>`, with the union of
  its executables' DLLs (Qt, and the ASan runtime in ASan builds). Every executable in that directory, registered or
  not, is ordered after it. New CTest `FrostRuntimeDlls.CopiesOncePerDirectory`, which fails against the old helper
  (3 writers into one directory) and against 6494415.
- **Spikes**, each adversarially verified until the verifier confirmed it: `m0/s1` (87f376a), `m0/spikes-msbuild`
  (78373d4), `m0/s7` (8324436) and `m0/tracy` (377295b). Results below. B28 is recorded in 2c499a2.

#### S1: editor rendering and first frame (ADR 0007, proposed; questions A1–A4)
- **Probes and tools** (2026-10-31). `tests/perf/probes` holds `frost::perf_probes` in the diag layer, Windows parts
  only: Desktop Duplication with a frame marker and pixel samples, DWM timing and a vblank clock, the
  `ISessionState` precheck, frame analysis, delay-validation logic and a JSON report; 67 headless unit tests. On a
  GDI window it was validated by injected 8 and 25 ms delays (errors +0.12 and -0.57 ms) and by stalls and cadence.
  `tests/perf/s1` holds `s1_probe_validate`, `s1_editor` (app layer: the raster QGlyphRun view and a QRhiWidget
  D3D11 glyph atlas, with 16 headless tests), `s1_first_frame` and `run-s1.ps1`. They are Windows only, built only with
  `WIN32 AND FROST_BUILD_UI`, and never run by CTest.
- **Review round 1** (bc20789). A verdict needs samples: without enough it is null ("not measured"), and runs with
  too few decoded markers or a capture failure are invalid (exit 3). `s1_probe_validate` adds phase C, a stall-free
  environment floor. Both Qt backends get probe validations: `s1_editor --validate-delays` spins the delay inside
  the paint or `QRhiWidget::render`, so the flip-model swap chain is covered, and `--inject-cpu-ms` is a known
  GUI-thread spin the UI-CPU probe must see within 10 %. `s1_editor --first-frame` gives each backend's own B1. The
  child launcher runs in the executable's directory, in a kill-on-close job. DXGI enumeration stops on any failure,
  the display-state wait no longer outlives its context, the RHI view keeps the marker quads when glyphs overflow,
  and the cycle-meter test is robust under load. `run-s1.ps1` is one suite: the validations, five interleaved
  rounds of all seven configurations, and B1 for frost.exe and both backends (20 warm launches each for frost.exe
  and QRhi); `-DryRun` prints the plan (47 steps, estimated 9:35 on screen).
- **Run 2** (2026-10-31, under load, n=1 per configuration; superseded by runs 3 and 4). At 5120x1392 raster failed
  B6 CPU (p99 9.4 ms with full repaint, 7.9 ms with scroll-blit, 6.7 ms with fill only); QRhi passed it (p99
  1.0 ms) but failed the interval (20.8 ms with text) and missed (6.7 %) criteria. B5 passed on both. frost.exe B1
  warm was p50 246 ms and p99 344 ms (the max of 8); the cold proxy p50 331 ms.
- **Run 3, the main suite**, at bc20789 with the user's go (2026-11-01 01:02–01:11): 47 steps, 8:29, every run
  valid. All 6 probe validations passed: the GDI window at the start and end, delays through the raster and QRhi
  paths, and the UI-CPU injection on both backends. The desktop was the user's busy one (Wallpaper Engine, Discord,
  33–44 % system CPU), not a quiet one.
- **Run 4, a floors follow-up** (01:43–01:48, 4:24 on screen, under the measurement lock). New: `s1_editor
  --full-output` (a window over the whole output; `windowRect` with a unit test, 17 editor tests) and `run-s1.ps1
  -Suite floors`, which interleaves trivial 320x48 windows of both backends with QRhi runs and adds one round at
  5120x1440. Trivial windows missed more than the QRhi editor in 19 of 20 per-round pairs (medians 7.8 % raster and
  9.6 % QRhi, against 5.5 % for QRhi with text), so they are no floor, and they do not track the editor round by
  round, so they are context only. Covering the whole output cut QRhi's misses to 0.56–1.25 %, with every interval
  at 13.9 ms (one round). A trivial QRhi window also switches its vblank-to-screen level, so the switching is
  specific to QRhi's present path.
- **Result.** Raster fails B6 CPU at 5120x1392 in every round (p99 medians 9.18 / 7.38 / 6.29 ms). QRhi passes it
  in 10 of 10 rounds (p99 0.86 ms); its missed and interval criteria are open. B1 warm fails before any editor work
  (frost.exe p50 264.9 ms). QRhi adds 216.9 ms to the first frame.
- **ADR 0007's fix round**, after the verification of b2395cd, corrects the qpcVBlank claim (irregular, a grid
  anchor only), the earlier-runs section, the floor claims, the B1 endpoint (the detector fires on about the third
  composed frame of the fade-in, 12–19 ms late), the cold proxy (bias of unknown direction) and the B2/B15 cost of
  starting QRhi later, and discloses merged captures. All cited raw data is in `E:\FrostBuilds\perf\m0\s1\` (run
  4's console log is `run4-floors\s1-run4.log`). DWM ETW needs elevation and is deferred.

#### S2 and S6 on the MSBuild corpora (ADRs 0005 and 0006; questions B1–B7)
- **S2** (ADR 0005, accepted for the fixture, R2a and R2b). `-getTargetResult:GetClCommandLines` cannot be used
  directly: MSBuild 17.14's JSON formatter throws on its items (MSB1025). FrostIDE injects a wrapper target through
  `ForceImportAfterCppTargets`. p50 per fresh MSBuild process: fixture 358 ms and R2a 342 ms (first session); on
  R2b (Debug|x64 after a NuGet restore, 10 runs each) server 365 ms (20 files), hostlib 405 ms (44 files) and
  Host.EXE 331 ms (3 files, 14 references). TerminalAppLib (C++/WinRT) needs the UWP workload and is not measured
  (B5). Path (c) passes the design-time properties: without them, GetClCommandLines built a project reference,
  including a vcpkg manifest install that left 552 MB in `%LOCALAPPDATA%\vcpkg` (B6). Command lines extracted before
  the restore silently lack the WIL include directory.
- **S6** (ADR 0006, accepted apart from three parts that are proposed and wait for the user, B1–B4). Path (b)
  (net472, MSBuildLocator, StreamJsonRpc) stays M2's plan; D3 is not final. R2a: launch to the first design-time
  build p50 1.60 s; a second request in the same process 110 ms. R2b, B23's first project (Host.EXE, under decision
  5's solution-order rule): ProjectHost's part takes p50 1.90 s (2026-10-31) and 2.02 s (2026-11-01), 20 runs each,
  max 2.33 s over the 40, all with a warm file cache. It is an expected ProjectHost-side lower bound, not a B23
  measurement: M2's ETW measurement decides B23, and 3 s stays the ceiling. Later projects: Host.FeatureTests
  170–185 ms, hostlib 124–131 ms; Host.EXE requested again in a warm host 398 ms. S6 has no cold sample.
- Verified in three rounds (fixes in 26c1a67, d1f6fef, f5c3b7d), with the third round's lows fixed in d3e32d8 and
  d3976ae. The first measurements ran on a loaded machine (G HUB held 43 GB, 0.4–5.2 GB commit headroom, other
  agents building); the re-measurement held the lock `s26` (2026-11-01 01:30–01:32). Raw data is in
  `E:\FrostBuilds\perf\m0\s2-s6\` (`README.txt` maps it).
- ADR 0005 finds that R2b's Windows SDK prerequisite in PLAN.md section 4 and `tests/corpus/manifest.json`
  (10.0.22621) should read 10.0.26100.0. Both files are unchanged; that is B7 (new).

#### S7: stock clangd on R3 (ADR 0008; questions C1–C3)
- Stock clangd 23.1.4 serves R3's persisted index (12,364 shards, 381 MiB) only once all of it is loaded, on one
  core. Both B24 answers came at p50 15.31 s on a quiet machine (20 runs, lock `s7-2`) and at p50 20.93 s under the
  user's own workload (20 runs, lock `s7`).
- **Proposed, pending the user (C1):** B24's M3 value of p50 18.4 s (15.31 s ×1.2) and a quiet machine for the M3
  gate. The value is in budgets.json's M3 slot, whose note says it is proposed; PLAN.md's S7 sentence says the same.
  PLAN.md's B24 row, the M13 targets and the B24 preconditions are unchanged.
- **Other findings.** A first-ever index build at `-j=4` peaks at 8261 MiB of commit, above B26's 8 GB peak on its
  own. M13's p50 2 s is about 8× faster than stock clangd's load (the planned M7/M13 R&D). M3 uses the first
  background-index progress report after the load as the L2 marker.
- **Fix round 3**, after the second re-verification: the two points above are marked as proposed in the ADR's
  status and decisions, with the questions. The Mann-Whitney p is exact two-sided 2/C(40,20) = 1.45 × 10⁻¹¹
  (6.8 × 10⁻⁸ is the normal approximation). The driver's re-send delay is 0.100–0.101 s while both requests cycle
  (0.15 s was a filter threshold). The pooled r = 0.998 is between the two clusters, and set 2's slope (0.09 s per
  1 %) is less than half of set 1's. That FrostEditor had exited before set 2 rests on `conditions.txt` (02:00:58),
  not on a top-12 list. The WSL VM's start in the `-j=8` attempt is bounded to 127–158 s, and leaving out the
  `.asm`/`.rc` entries is marked untested. budgets.json's note says the DXGI monitor-power check was not done and
  names the 21 generated headers.
- **Close-out**, after the verification of 51cfceb. All cited raw data and our scripts are in
  `E:\FrostBuilds\perf\m0\s7\` (32 MB; `README.txt` maps each directory to the ADR section it backs), and the ADR
  cites it, not the session scratchpad; the Instruction.cpp text that the verbose clangd logs echo is replaced by a
  placeholder in the copies. The ADR says that no run called `SetThreadExecutionState(ES_DISPLAY_REQUIRED)` (PLAN
  6.3), that the power plan kept the machine from sleeping and the System event log shows no sleep or resume, and
  that the display does not enter the timings; Decision 2's summary of PLAN 6.3 and T12 is complete. The symbol
  answers' spacing at the answer is 0.101–0.104 s over all 40 runs (0.102–0.104 s was set 1's alone).

#### Tracy (ADR 0009; questions D1–D3)
- ADR 0009 chooses Tracy 0.14.1, the 2026.10.16 baseline's port (0.14.1#1). Using Tracy at all waits for the
  listener exception (D1). The branch is docs only: vcpkg.json, CMake and the build are untouched, and PLAN.md is
  unchanged (the earlier edit of its Dependencies line was reverted, D3).
- **First verification:** the threat model (a connected local process can read and corrupt the client's memory),
  the shutdown order for manual lifetime, the warning counts, the pinning plan (an override in M1), and the
  per-zone cost of the prescribed task zones.
- **Second verification.** With the port defaults, Tracy's symbol worker calls DbgHelp unlocked beside FrostIDE's
  own DbgHelp users, rewrites `_NT_SYMBOL_PATH` and preloads symbols for every module, so item 5 adds
  `TRACY_NO_CALLSTACK` and `TRACY_NO_SYSTEM_TRACING`. Measured on both OSes under the lock `tracy-2`: Tracy runs no
  symbol worker, neither loads DbgHelp nor changes `_NT_SYMBOL_PATH`, and its `ShutdownProfiler` no longer depends on
  the loaded modules (Windows p50 37.5–62.5 ms, against 151.1 ms with Qt loaded before). Zone costs are unchanged,
  and Tracy's own TU has 0 warnings on clang-cl. The shutdown figures give load, loaded modules and time since
  start, and B20's bullet says they are load-dependent. The dev-only manifest feature is required, with its own
  install tree; the release SBOM names only the release preset's tree. The override's precondition (the port tree
  must be in the vcpkg clone) is stated, and the process counts in the conditions are corrected.
- **Third verification** confirmed the ADR; its four lows are fixed: one cell rounded twice (connected, 4 threads,
  **nc**: 55.8 ns, raw median 55.846); the DbgHelp claim says what the probe could show (Tracy itself no longer loads
  `dbghelp.dll` or changes `_NT_SYMBOL_PATH`); the first WSL hold of the lock (lock 1) is compared cell by cell with
  lock 2, outliers included; the cost of giving up call stacks and system tracing is stated.
- **What the exception means** (ADR 0009, threat model). While Tracy runs, any local process (and, for a WSL
  instance, any Windows-side process) can connect, read FrostIDE's memory (open buffers, the IDE-bridge token,
  askpass passphrases, the environment) and corrupt it through a heap overflow, so treat it as possible code
  execution inside FrostIDE. Item 5 means no call stacks, no sampled call stacks and no context switches.
  FrostIDE's zones never use call stacks, and on Windows sampling and context switches need elevation, which
  FrostIDE never has, so the real loss is sampling and context switches on Linux.
- Raw data is in `E:\FrostBuilds\perf\m0\tracy\` (254 MiB; `README.txt` maps it): the logs, scripts, probe sources
  and captures of the three measurement passes, the third fix round's recompute script, and the three verifiers'
  re-runs and recompute scripts.
  Tracy's sources, the vcpkg and consumer build trees and the binaries were not kept.

#### B28: the dev loop on R1 (ADR 0010; question F3)
- **B28 is met at M0**, measured on 5978075 under the lock `b28` (04:22–04:42) on a quiet machine: system CPU 0.6 %,
  36.6 GB of commit free, no other agent building. sccache was active on Windows.
  - **One-.cpp rebuild** (target p50 20 s), 10 counted runs per row; a new probe constant per run made every timed
    compile an sccache miss. `src/core/src/error.cpp`: p50 1.58 s with `--target frost`, 3.09 s for the full build
    (max 3.53 s). `src/app/src/main.cpp`: p50 3.33 s either way. `src/sched/src/lane.cpp`: p50 1.16 s for the full
    build; `frost` does not link sched.
  - **`verify.ps1 -Quick -Jobs 4`** (target p50 5 min), 6 runs after probe changes, all green: p50 82.3 s, max
    85.5 s. At p50: Windows 35.8 s (31 s of it serial ctest), checks 3.0 s, WSL leg 43.1 s (23 s of it the Linux
    configure).
- **Proposed, pending the user (F3):** the full default build as B28's reading of "rebuilt and linked" from M1 on.
  Both readings meet the target at M0.
- About 15 s of each Linux configure goes to two FindOpenGL `find_path` searches for headers that are not installed
  (`GL/glu.h`, `GL/xmesa.h`); their NOTFOUND results make CMake search again on every configure. Whether the 38
  `/mnt` PATH entries make them slow was not tested.
- Raw data, the harness (`scripts\b28_bench.py`) and a `README.txt` are in `E:\FrostBuilds\perf\m0\b28\`.

#### Branches
- **Pushed at 05:24** under D23 (time from the remote-tracking reflog), with `-Full` still failing one test (E4) and
  2741b57's footer saying so. origin moved `m0/foundation` from 0e703dc to 2741b57 and gained `m0/io` (66dbabc),
  `m0/startup` (d41f2a1), `m0/s1` (009eb20), `m0/spikes-msbuild` (d3976ae), `m0/tracy` (de4a093), `m0/s7`
  (b540543), `m0/comments-1` to `m0/comments-4` (8e1e46e, 6a12cca, b22884a, 301430f), `m0/dll-copy` (1252a18) and
  `m0/docs` (8027101). All are merged into `m0/foundation`, and none needed a force. `m0/sched` (a51c23b) and
  `m0/tools` (33600e3) were already on origin. No `main` and no tag before your sign-off (G1).
- Pushed later: `m0/foundation` up to 5ee286f (e4f5756, 319fd93 and 5ee286f, all docs), and `m0/e4-asan-runtime`
  at 19157a8: 11a5a23, the comment fix 9c7a10d and a merge of `m0/foundation`, so it merges without conflicts.
  That branch has `-Full` green at 11a5a23 (the later commits are comments and docs) and an approving review, but it
  is not merged: it waits for your answer to E4 (E4 (d)).
- `m0/startup-wip` (343785a) stays local: d41f2a1 rebuilt the start-up work as one commit on 008a2de and
  superseded it.

### Next
- Your answers to the questions below, E4 first: it decides how the failing `-Full` test is resolved, among them
  whether `m0/e4-asan-runtime` is merged (option (d)), and so whether `-Full` can
  be green on `m0/foundation` before sign-off.
- The M0 demo pack (PLAN.md section 6.7: screenshots or a recording, the perf report, the feature-matrix diff, the ADR
  list, the comment-accuracy result) is `E:\FrostBuilds\demo\m0\index.html`; then the request for M0 sign-off (G1).
- Record each answer where it belongs: ADR 0007's status (A1–A4); ADR 0006's follow-ups, budgets.json's B23 notes
  and preconditions, PLAN.md's B23 row, its S6 line and its D3 row (B1–B4); R2b's SDK prerequisite in PLAN.md and
  the corpus manifest (B7); ADR 0008's status, budgets.json's B24 note and PLAN.md's S7 sentence, or the M3 slot set
  to the value you choose (C1, C2); ADR 0009 and PLAN.md's Dependencies line (D1–D3); budgets.json's B28 method
  (F3). ADR 0003 and `kQtPluginPathLimitUnits`'s comment state the measured limit for frost's own DLLs since
  e4f5756; the review's wording points on that commit are listed under E4 (d).
- M1 follow-ups:
  - S1 (ADR 0007): keep QRhi start-up off B1 without moving it onto B2 or B15 (options in its Consequences); profile
    the first `show()`; check QRhi's swap-chain frame latency; a quiet-desktop control and PresentMon's present mode
    for QRhi, to explain its misses at the work area.
  - Port `tests/perf/s1/child_process.cpp` (still `CreateProcessW`) to `IProcessLauncher`, now that m0/io has landed.
  - ADR 0010: the Linux configure's OpenGL searches, parallel ctest on Windows, and the B28 harness moved into
    `tools/perf.ps1`, re-measured as R1 grows.
  - ADR 0009's M1 work list, only if you grant the listener exception (D1).
  - The launcher's fallback to the 8.3 short name for a working directory beyond MAX_PATH (ADR 0003).
  - clang-tidy on changed files in verify (still "tidy not-run").
- M2: ProjectHost, and B23 measured with ETW markers (ADR 0006). M3: the B24 harness, starting from `s7_lsp.py` (in
  `E:\FrostBuilds\perf\m0\s7\spike\`) and `session_state.py` (in its `fix2\` sub-directory).

### Blockers
- **Sign-off:** E4 (the failing ASan test, so `-Full` is not green on `m0/foundation`) and G1 are yours. The push
  is done (05:24, D23).
- **M0 exit criterion not met on REF-W1:** the launch from a path over 260 characters (E1). E4's finding also means
  that E1 (b)'s "otherwise exits promptly with a clear message" does not hold yet for directories of 235–249 units
  (Debug; 236–249 in Release).
- Tracy in FrostIDE (ADR 0009's M1 work list) waits for D1.
- Values that wait for you: B6's gating (A2), B1's target (A3), B23's final values and D3 (B1, B2), B24's M3 value
  (C1).
- Cold samples (B1 cold, B23 cold) need a reboot or an elevated standby-list purge (A4, B1); RAMMap is not
  installed. DWM ETW needs elevation (ADR 0007).
- R2b's C++/WinRT projects need the UWP workload (B5).
- Host commit headroom: G HUB holds about 43 GB (F1); a `-j=8` clangd index ran out of commit tonight.
- VS 2026 Build Tools (v145, STL 14.52) need an elevated install by you; until then v145 fixtures are not covered.

### Questions for the user
Groups A to G as consolidated tonight; questions marked **(new)** come from this exit verification and from
consolidating this log.

**All of them were answered on 2026-11-01**, on the user's instruction to follow the recommendation: each is
decided, except C3, which is noted with no decision. G1 decides the sign-off's conditions; M0 is not signed off
yet. See ADR 0011 and the entry "2026-11-01 (morning): M0 decisions" above. Each question below keeps its text,
with a pointer.

**A. Renderer and first frame (S1, ADR 0007)**
- **A1.** Approve QRhi as M1's editor renderer on Windows? Raster stays as the golden oracle and the RDP/WARP
  fallback; Linux keeps raster until a Linux S1 leg runs. Raster fails B6's 5 ms UI-CPU limit by its own cost in
  every round (p99 6.3-9.2 ms at 5120x1392). QRhi passes with p99 below 1 ms, but its start-up adds about 210 ms to
  the first show().
  - **Decided 2026-11-01** (ADR 0011, A1): approved.
- **A2.** How should B6's missed-refresh and interval criteria be gated?
  - (a) a quiet desktop with the absolute budget;
  - (b) the whole output (5120x1440) with the absolute budget: QRhi fill passed all three criteria there in one
    round;
  - (c) decide at M1, after a quiet-desktop control and PresentMon's present mode for QRhi. ADR 0007 proposes (c),
    with no budget change.
  - **Decided 2026-11-01** (ADR 0011, A2): option (c), with no budget change.
- **A3.** B1 warm already fails before any editor work exists: frost.exe p50 264.9 ms against 150 ms, and the max of
  20 launches is 360.1 ms against 250 ms. Keep 150/250 ms as M1's target, or re-baseline?
  - **Decided 2026-11-01** (ADR 0011, A3): keep 150/250 ms; no re-baseline.
- **A4.** A true cold B1 measurement needs either a reboot (first-frame steps run first after logon) or an elevated
  RAMMap -Et before each launch. Which, and when?
  - **Decided 2026-11-01** (ADR 0011, A4): the reboot method, through a logon harness that M1 builds.

**B. ProjectHost and B23 (S2/S6, ADRs 0005 and 0006)**
- **B1.** How is B23's "first project streamed" final value (R2b, p50 3 s) set, and with it when D3 becomes final?
  The spike's ProjectHost-side lower bound is p50 1.90-2.02 s, warm file cache.
  - (i) You take 10 cold samples for S6, each after a reboot or an elevated standby-list purge. D3 waits for them,
    which keeps PLAN's order.
  - (ii) M2's cold B23 test sets the value. Your part moves to M2. M2 builds the C# ProjectHost before B23 is fixed,
    which inverts PLAN's "S6 fixes B23 before D3 is final": a plan change to PLAN's S6 line and D3 row.
  - Under either option, 3 s stays the ceiling unless an ADR with your approval raises it.
  - **Decided 2026-11-01** (ADR 0011, B1): option (i), with the samples collected passively, one per ordinary
    reboot.
- **B2.** B23's trees target (R3, 1.5 s) stays provisional until M2's first trees measurement. That is also a change
  to PLAN's B23 row ("final value set by S6").
  - **Decided 2026-11-01** (ADR 0011, B2): accepted.
- **B3.** B23's proposed preconditions (ADR 0006 decision 6), to be written into budgets.json if you approve:
  - packages restored;
  - Debug|x64;
  - the first project chosen by decision 5's rule (Host.EXE);
  - trust granted at the open request;
  - the gating sample cold.
  - **Decided 2026-11-01** (ADR 0011, B3): all five, now in `budgets.json`.
- **B4.** Whether ProjectHost may start before L1 in an already-trusted root (ADR 0006 decision 2 gives three
  answers). It would put about 2 s of host work beside the tree fill and run project MSBuild logic before L1
  (PLAN's no-network-before-L1 rule).
  - **Decided 2026-11-01** (ADR 0011, B4): answer 2 is M2's target, answer 3 the fallback, answer 1 rejected.
- **B5.** Installing Visual Studio's "Universal Windows Platform development" workload, needed to evaluate R2b's
  TerminalAppLib (C++/WinRT).
  - **Decided 2026-11-01** (ADR 0011, B5): deferred to M2; the installer command is in the entry above.
- **B6.** About 552 MB of third-party downloads that vcpkg left on C: during the spikes: keep or delete?
  - **Decided 2026-11-01** (ADR 0011, B6): delete after a check. S2's `downloads\` and `registries\` were
    deleted at 09:55; `archives\`, which is not S2's, is kept (entry above).
- **B7 (new).** May PLAN.md section 4 and `tests/corpus/manifest.json` give R2b's Windows SDK prerequisite as
  10.0.26100.0 instead of 10.0.22621? The pinned R2b commit defaults to 10.0.26100.0, and `sdk/sdk.lock.json` pins
  it (ADR 0005, Consequences; ADR 0006, follow-ups). Neither file was changed.
  - **Decided 2026-11-01** (ADR 0011, B7): yes; both files now say 10.0.26100.0.

**C. clangd index (S7, ADR 0008)**
- **C1.** Confirm B24's M3 value of 18.4 s (quiet-machine baseline p50 15.31 s x 1.2; it was 20.93 s under your
  FrostEditor workload) and the requirement that the M3 gate runs on a quiet machine with heavy workloads closed.
  tests/perf/budgets.json already carries max 18.4 s for this target, which had no value before; its note marks it
  as proposed and waiting for you. If you choose another value, it changes.
  - **Decided 2026-11-01** (ADR 0011, C1): confirmed, with the quiet-machine requirement.
- **C2.** Should tests/corpus/manifest.json pin R3's configuration (LLVM_ENABLE_PROJECTS=clang, Release, Ninja,
  clang-cl) for all R3 budgets?
  - **Decided 2026-11-01** (ADR 0011, C2): yes; pinned.
- **C3.** Budget risks to note, no decision now:
  - B24's M13 target (p50 2 s) is about 10x faster than stock clangd on R3, which loads the whole index on one core
    before answering.
  - A warm clangd on R3 holds 3.16 GiB, most of B26's 4 GB idle budget.
  - Note (new): ADR 0008 says about 8×, from the quiet-machine p50 of 15.3 s; about 10× matches the 20.9 s under
    your workload.
  - **Noted 2026-11-01** (ADR 0011, C3): no decision.

**D. Tracy (ADR 0009)**
- **D1.** Tracy's listener is an unauthenticated 127.0.0.1 TCP port. While it runs, any local process (and, for WSL,
  any Windows process) can read and corrupt the IDE's memory. PLAN 2.2/5.2 require every listener to have a token
  or an ACL.
  - (a) Grant a dev-builds-only exception: started only by an explicit per-run opt-in; on-demand, ONLY_LOCALHOST,
    NO_BROADCAST, NO_CODE_TRANSFER, NO_CALLSTACK, NO_SYSTEM_TRACING (so no call stacks or context-switch capture);
    listener-enumeration and release-build tests.
  - (b) Decline: no Tracy; profiling uses ETW, Perfetto export and external sampling profilers.
  - (c) Defer to M1.
  - **Decided 2026-11-01** (ADR 0011, D1): option (a).
- **D2.** Confirm the rule that budget and perf runs (frost-bench, verify -Perf) never start Tracy. StartupProfiler
  costs about 215 ms on the first-frame path.
  - **Decided 2026-11-01** (ADR 0011, D2): confirmed.
- **D3.** Optional wording: change PLAN.md's "tracy (pinned in M0)" to "tracy (version chosen in M0: 0.14.1 from the
  vcpkg baseline; use pending the listener exception in ADR 0009)".
  - **Decided 2026-11-01** (ADR 0011, D3): applied, adjusted for D1 (a): "use under the dev-builds-only listener
    exception of ADR 0009".

**E. Start-up and paths**
- **E1.** The M0 exit criterion "launch from a path with ... >260 characters" is not met on this machine, and the
  test skips there. The cause, corrected by tonight's comment review, is the Windows loader, not Qt: with
  LongPathsEnabled=0, LoadLibraryW fails beyond 250 UTF-16 units for any DLL that embeds an isolation-aware manifest
  (RT_MANIFEST 2), as every Qt DLL and plugin does. A DLL without one loads at any length. Whether
  LongPathsEnabled=1 lifts that limit has never been measured, because the switch has never been on here. frost's
  refusal message suggests it anyway.
  - (a) Enable LongPathsEnabled. This needs an elevated `reg add HKLM\SYSTEM\CurrentControlSet\Control\FileSystem
    /v LongPathsEnabled /t REG_DWORD /d 1 /f` and is system-wide. It is the only way to find out whether the switch
    helps: RunsFromPathLongerThanMaxPath then runs and measures it.
  - (b) Approve an ADR changing the criterion to "launches when LongPathsEnabled=1; otherwise exits promptly with a
    clear message", which is tested.
  - (c) Fund a workaround: a Qt patch (LGPL obligations) or a short-path plugin copy.
  - (d) Re-execute frost through GetShortPathNameW when the switch is off. It was measured to work tonight; it does
    not help on volumes without 8.3 names (Dev Drive, ReFS).
  - **Decided 2026-11-01** (ADR 0011, E1): the user enabled the switch, and it does not lift the limit (measured,
    entry above). frost is fixed to start from every directory length, whether the switch is on or off
    (`m0/longpath`); the criterion stays.
  - **Done 2026-11-01 (afternoon)** (ADR 0012; merged in 2d824ce): the criterion is met through the launcher
    ("Use the launcher design") and the short-junction restart ("Restart via short link (Recommended)"). See
    the entry "2026-11-01 (afternoon): M0 complete".
- **E2.** By M2: should trusted user-script children (MSBuild Exec and build events, CMake configure, later
  Build/Run and the terminal) get Visual Studio-compatible cmd.exe behaviour, with
  NoDefaultCurrentDirectoryInExePath stripped? Or keep the hardened behaviour, where a tool in the current directory
  must be called as .\tool? Restricted children keep it either way.
  - **Decided 2026-11-01** (ADR 0011, E2): yes, in M2; restricted children keep the hardened behaviour.
- **E3.** On POSIX, saving over a read-only (0444) file replaces it silently, because rename needs only directory
  write access. Should frost::io or M1's SaveManager refuse or warn on non-writable POSIX targets?
  - **Decided 2026-11-01** (ADR 0011, E3): frost::io refuses with PermissionDenied on POSIX too (M1), and the
    SaveManager offers an explicit "overwrite read-only file" action.
- **E4 (new).** Tonight's `verify.ps1 -Full` failed one test, `FrostProcess.PlatformPluginPathBoundary`, in the
  Windows ASan tree; every other leg is green. Measured: while LongPathsEnabled=0, the 250-unit limit also applies
  to frost.exe's own DLLs when frost starts through a plain path (shorter than MAX_PATH). The loader then ends the
  process with 0xC0000106 before frost's code runs, so there is no message. That happens from a directory of 236
  units in Release (Qt6Widgets.dll), 235 in Debug and 218 in ASan (clang_rt.asan_dynamic-x86_64.dll), up to 249;
  from 250 the launch uses `\\?\` and frost refuses cleanly. The test's directories (225 and 226 units) are in that
  range in the ASan tree only. ADR 0003 records the finding since e4f5756 (docs and comments only). The work was
  pushed at 05:24 under D23 with the failure in 2741b57's footer, so the push that (c) describes has happened; (c)'s
  other half, keeping the failure as known until E1 is decided, is still yours. How should it be handled?
  - (a) Approve skipping the boundary test where a DLL beside frost.exe has a longer name than
    `platforms\<plugin>` (today only the ASan runtime), with the reason in the skip message and a guard test that
    fails if any other DLL does. This weakens the ASan gate, so it needs an ADR.
  - (b) First make frost refuse cleanly at every length, for example through a small launcher without such imports,
    or by delay-loading Qt; neither is designed or measured. This goes with E1.
  - (c) Record the failure as known until E1 is decided, and push tonight's branches with a footer that shows it.
  - (d, revised; not E1's (d)) Keep the ASan runtime beside frost.exe, but in ASan trees copy it into the test's
    directories without its RT_MANIFEST 2. Branch `m0/e4-asan-runtime` at 19157a8 (11a5a23, a comment fix and a
    merge of `m0/foundation`): pushed and **not merged**; it needs your explicit yes. The review's issues are
    handled apart from one nit (below).
    - Why revised: the proposed (d), which leaves the runtime out of the copy and puts the build directory on the
      child's PATH, cannot work. frost.exe's `/DEPENDENTLOADFLAG:0xA00` makes the loader look for its static imports
      only beside frost.exe and in System32. Measured: such a copy exits with 0xC0000135 with or without the build
      directory on PATH, while compat_tests.exe (ASan, no such flag) finds the runtime through PATH. Moving the
      runtime out would need the ASan build of frost.exe to drop the flag, which changes the product build and the
      self-test's 0xa00 check.
    - What it does: the removed resource is a 364-byte trustInfo block (requestedExecutionLevel asInvoker), which
      has no effect in a DLL and is the only thing that triggers the limit. Measured with the stripped runtime: it
      loads at 251 units, the plugin at 250 passes the self-test, 251 is refused cleanly (exit 1), and Qt6Widgets.dll
      at 251 still ends frost with 0xC0000106, so the product gap is unchanged. The stripped copy is made once per
      run at a short scratch path. frost.exe and Qt's DLLs stay as built, the Release and Debug copies are unchanged,
      and no assertion changes. A new guard ASSERT before the first launch fails if any DLL beside the copied
      frost.exe still embeds RT_MANIFEST 2 and is not named shorter than `platforms\<plugin>`. A reverted scratch
      check showed it failing on a 24-unit DLL and on an unstripped runtime, and passing at 23 units. ADR 0003's new
      bullet says what the test does in ASan trees and why.
    - `-Full` in the branch's worktree, on the content committed as 11a5a23 (05:41–05:50, after
      `night.py build-gate`, 36.4 GB of commit free), is **green**: win debug 367/368 (1 skipped), win release
      370/371 (1 skipped), win asan 371/372 (1 skipped), wsl debug 334/334, wsl asan 338/338, wsl tsan 337/337, wsl
      licensecheck ok, format ok, frost_lint ok, licensecheck ok, featurecheck ok, tidy not-run.
    - Independent adversarial review: verdict **approve**, weakening **No**. "In no build flavour does the test now
      check less of the product than before. No assertion, budget, warning or skip was relaxed; the only change to
      what is asserted is one new ASSERT." Release and Debug get byte-identical copies, and the guard is a no-op
      there today (longest DLL names 14 and 15 units against thresholds of 24 and 25). With the stripped runtime,
      ASan frost still dies at 236 and 242 units (measured), because Qt6Widgets.dll still passes 250.
    - The cost, in the review's words: "this turns green the only red signal of the product gap." The silent death
      from 236–249 units (Release) and 235–249 (Debug) then lives only in the `TODO(M1)`s in ADR 0003 and
      startup.hpp and in (b). No test went red on it at those lengths before or after; (c) keeps it visible, and (a)
      at least shows a skip. "It is a fixture change in one flavour, disclosed in the code, the ADR and the commit,
      and it still needs the user's explicit yes as E4 (d)."
    - The review's issues, and how each was handled:
      - Minor, on the branch: `removeIsolationManifest`'s comment says the file must be shorter than MAX_PATH, but
        EndUpdateResourceW fails with error 122 from 256 units already (255 works; measured). No practical effect:
        the strip runs at a short scratch root under %TEMP%, and a failure there fails the test. Fixed in 9c7a10d.
      - Minor, on e4f5756 (ADR 0003): "Below that range the start-up check refuses cleanly" has no lower bound.
        frost refuses cleanly only from 226 units (Release) or 225 (Debug); below that it starts normally (225 in
        Release and 224 in Debug: selftest PASSED). Fixed in 5ee286f.
      - Minor, on e4f5756: the ranges were sampled at their ends only (Release 234/235/236/249/250, Debug
        233/234/235/249/250, ASan 216/217/218/225/226/249/250), and the ADR calls them measured without saying the
        interiors are inferred. The review measured Release 241 and 245 and Debug 240 (all 0xC0000106), so the
        claim holds. 5ee286f says how the ranges were found.
      - Minor, on e4f5756: "the loader refuses every DLL next to frost.exe that embeds RT_MANIFEST resource 2"
        should say every such DLL the process loads at start-up (frost.exe's static imports). The root-cause bullet
        in "Exit verification" above makes the same broad claim ("every DLL beside frost.exe"). Both fixed in
        5ee286f.
      - Follow-up: E4 listed only (a)–(c), and "Exit verification" said a pass in ASan needs a skip or a change to
        how frost starts. This entry now records (d).
      - Nit: `removeIsolationManifest` fails with error 87 if a future runtime lacks RT_MANIFEST 2 in language 0x409
        (fail-closed, but a spurious failure after an LLVM change). That the resource holds only a trustInfo block
        is true today but not checked in code; if a future runtime's manifest gained dependency entries, stripping
        it would change how the runtime binds. 9c7a10d documents both at `removeIsolationManifest`.
      - Nit: `isAsanRuntime` matches the `clang_rt.asan_dynamic` prefix without checking the `.dll` extension
        (harmless today: the directory holds only the .dll). Open: a code change, left for the branch's next
        code commit rather than another `-Full` tonight.
    - Evidence: `E:\FrostBuilds\perf\m0\exit-full\e4-option-d\` (`README.txt` maps it).
  - **Decided 2026-11-01** (ADR 0011, E4): if the E1 fix makes the ASan case pass, or makes it moot, on its own,
    `m0/e4-asan-runtime` is not merged and stays pushed for the record; otherwise it is merged (option (d)).
  - **Closed 2026-11-01 (afternoon)** (ADR 0011, E4's outcome; ADR 0012, Measurements): the launcher makes the ASan
    case pass for a real reason, and 4c5533d replaced the test with stronger ones. `m0/e4-asan-runtime` is not
    merged and stays pushed at 19157a8. See the entry "M0 complete".

**F. Machine and tooling**
- **F1.** Logitech G HUB (lghub_agent.exe) holds about 43 GB of commit. Restarting it would give the builds
  headroom: an -j=8 clangd index ran out of commit tonight.
  - **Decided 2026-11-01** (ADR 0011, F1): no action; the 43 GB was transient.
- **F2.** Linux has no sccache: no pin in sdk.lock.json and bootstrap-wsl.sh installs none. Adding one needs a
  lock-file pin and an ADR. Do you want it?
  - **Decided 2026-11-01** (ADR 0011, F2): no; M1 caches or avoids the FindOpenGL searches instead.
- **F3 (new).** B28's "rebuilt and linked" (ADR 0010, question 1): should it be (a) the full default build after the
  change (proposed; core p50 3.09 s, main 3.33 s, sched 1.16 s), (b) `--target frost` (core 1.58 s, main 3.33 s), or
  (c) the executable or executables that cover the change, such as the changed module's test target? Should
  budgets.json's B28 method also fix the probe files and the job counts? Every reading meets the target at M0, so
  nothing waits on the answer.
  - **Decided 2026-11-01** (ADR 0011, F3): (a), and yes: the probe files and the job counts are fixed.

**G. Sign-off**
- **G1.** M0 sign-off: after it, tag the M0 build, create main from m0/foundation and push it, then start M1.
  - **Decided 2026-11-01** (ADR 0011, G1): signed off once `verify -Full` is green on both platforms at
    `m0/foundation`'s final head and every item is recorded; then tag `m0`, create `main` and push both. Starting
    M1 is a separate question. Not signed off yet.
  - **2026-11-01 (afternoon):** every item is recorded, and E1, E4, E5 and G3 are done. The sign-off runs `-Full`
    at the final head, then tags `m0` and creates `main`. The user answered the M1 question at about 14:35 ("go
    ahead finishe M1, start M2 when M1 is finished and so on"). See the entry "M0 complete".

## 2026-10-31: M0 bootstrap, session 1

### Done
- **Toolchain.** The pinned Windows toolchain is installed under E:\sdk by `tools/bootstrap.ps1`, and the Linux toolchain
  under `~/sdk` in WSL by `tools/bootstrap-wsl.sh`. Qt 6.12.0 is installed by `tools/qt-fetch.py` on both. Updates.xml
  and every Qt archive are SHA-256-pinned in `sdk/sdk.lock.json`. bsdtar extracts them, so there are no pip packages.
  vcpkg's tag is asserted against `vcpkg.json`'s builtin-baseline.
- **Build system.** Presets for clang-cl and clang + libstdc++ 14, overlay triplets, per-compiler warnings, and
  FrostLayers.cmake with its layering and Qt-only-in-ui/app checks. STL and SDK are pinned via
  `/vctoolsdir`/`/winsdkdir` (ADR 0001).
- **Modules.**
  - `frost::compat`: feature probes, function_ref, saturation arithmetic, FROST_ASSUME.
  - `frost::core`: Error/Result, contract macros with four semantics, strong index types, the IClock seam, and
    annotated Mutex/LockGuard/UniqueLock.
  - `frost::app`: command line, the M0 window, `--version`, `--selftest`.
  - The Windows manifest is embedded in frost.exe and in every test executable.
- **Verification.**
  - `tools/verify.ps1` and `tools/verify.sh` support `-Quick`/`-Full`. They run on a per-worktree ext4 mirror with
    flock, apply job caps and the `stress` label, and report skipped tests as skipped.
  - Checks: clang-format, frost-lint, licensecheck (on each platform's build trees) and featurecheck.
  - Full gate: win debug, release and ASan; WSL debug, ASan+UBSan and TSan, all green.
  - Windows ASan works: an ASan triplet, explicit runtime link inputs, and a heap-overflow liveness probe.
  - `toolchain_probe` checks the C++26 allowlist and the compile-fail probes. `FrostLayers.RejectsViolations`
    checks the link-graph layering rules.
- **Repository checks** (`m0/tools`, merged into `m0/foundation`):
  - frost-lint v0, licensecheck with `--sbom`, and featurecheck with `tests/features/matrix.json`.
  - `tests/perf/budgets.json` (B1–B28), the corpus manifest, and `tools/corpus_fetch.py` (ADR 0004).
- **Independent review** of `m0/foundation`: all 21 findings were applied in 4d047fd, and a re-review of that diff
  is running.
- **Spikes and docs.** ADR template; ADR 0001 with the S4, S5 and S9 results.
- **WSL.** `.wslconfig` sets a 6 GB cap, 8 GB swap on E: and mirrored networking.
- **Spikes.** S2 is in ADR 0005 (GetClCommandLines, p50 358 ms on the fixture) and S6 in ADR 0006 (ProjectHost
  cold start, p50 1.49 s).
- **Branches.** `m0/foundation` (including `m0/tools`) and `m0/tools` are pushed to origin.
- **In flight** (parallel agents, separate worktrees):
  - `m0/sched`: Chase-Lev pool, lanes, Task<T>, SimExecutor, the exit-criterion stress and perf tests.
  - `m0/io`: UTF-8/16, extended-length paths, IFileSystem + MemFs, IProcessLauncher + scripted double.
  - Both have been sent the frost-lint findings from their worktree snapshots.

### Next
- Act on the re-review, then review and merge `m0/sched` and `m0/io` (independent review for sched), run
  `verify -Full` on both sides and merge to `main`.
- Remaining spikes: S1 (first frame), S7 (clangd on R3), the Tracy version, and the R2a/R2b re-measurement of
  S2 and S6.
- B28 measurement on a quiet machine; the ≥40 unit test count is already met.

### Blockers
- Host commit headroom is about 5–6 GB, because `lghub_agent.exe` (Logitech G HUB) holds about 43 GB of private
  memory. That limits parallel builds, and it crashed the WSL VM once before the cap was set. Restarting G HUB is
  the user's call.
- VS 2026 Build Tools (v145, STL 14.52) need an elevated install by the user. Until then, v145 fixtures are not
  covered.

### Questions for the user
- None blocking. `gh auth login` would let the agent open PRs. Pushes already work through Git Credential Manager.

### M4 terminal investigation in `m4/terminal` (unmerged, 2026-11-02)
- Implemented DECSET 9001 negotiation and Windows key records, plus kitty keyboard flags 1 and 4 and
  distinct Shift+Enter. The pinned Microsoft ConPTY package is installed under the SDK, deployed beside
  the executable and loaded by absolute path, with a logged system fallback; NOTICE and the SBOM gate
  record its MIT licence. Windows focused protocol, Qt and bundled-ConPTY tests pass. On Linux ext4,
  protocol tests and the real PTY Shift+Enter test pass.
- The isolated, no-prompt Claude startup stopped at its workspace trust screen; it requested kitty flags
  5 and DECRQM 2026/1016 (ADR 0051). Actual prompt-state and modifier delivery to Claude, full kitty
  enhancement/layout fidelity and real IME delivery are not established. No prompt or trust decision was
  submitted. The branch remains unmerged pending independent review and full verification.
- Astra review found that consumed PTY output could remain allocated indefinitely when the backlog
  never emptied. The buffer now compacts that prefix; a 4 MiB nonempty-backlog test checks content and
  allocated capacity on Windows and Linux. Win32 keyboard records now preserve every UTF-16 unit;
  a Qt test covers multiple units and a real bundled-ConPTY child confirms a surrogate pair arrives.
  The separate current-main snapshot now wires the Workbench, current project trust, shutdown and
  Explorer action, and stages both ConPTY files. Windows targeted checks: app 21/21, workbench 23/23,
  tool windows 32/32, terminal unit 46/46, terminal UI 14/14 and PTY 4/4; stage script tests 6 passed
  and one skipped. The staged executable passed its offscreen private-desktop self-test, and a test
  run from the staged directory observed its bundled DLL and OpenConsole process. Native Linux tests
  cover the terminal protocol and PTY, but the latest application integration has not run on Linux.
  The staged snapshot still needs independent review and the merged-tree verification gate.



## 2026-11-14: R15 editor extras implementation (source review only)

- UX-5 reuses the existing pinned permissively licensed Markdown grammar/queries; no new dependency,
  download or ADR is needed. The production Preview Markdown action follows the original editor with
  a size cap, disabled raw HTML/resource loading, and explicit HTTP(S) hyperlink activation.
- UX-7 adds document-anchor bookmarks with Undo-aware movement and production navigation actions,
  one bounded current-version tree-sitter sticky scope, and a TODO/FIXME action composed from the
  existing bounded/cancellable Find session (dirty overlays and directory ignore rules included).
  Existing Problems publication and navigation remain the actual diagnostics UI.
- UX-15 consumes real bounded OSC 133 prompt/command/output/exit marks and OSC 7 directory metadata;
  navigation clips expired positions and discards unknown reflow coordinates. Application-only
  personal shell/argv/folder profiles recheck project trust and owner context revision before launch.
  Shells must emit the supported protocol; this change does not rewrite shell startup files.
- UX-16 reads actual durable history through a separate worker-owned SQLite connection, uses the
  FileDocument key, bounds revision/content capture, rejects stale selections/editor versions and
  offers an undoable restore to the original buffer with explicit Save. The modal is parentless and
  rejects on owner destruction before joining its worker. The freeze-report action opens only a
  user-selected bounded snapshot and displays raw recorded data without resolving embedded paths.
- Authored editor resource-denial/bookmark/sticky tests, VT mark/bounds tests, profile trust/argv/
  generation tests, composed TODO tests, and real durable-history restore/Undo/owner-close tests.
- Astra independently source-reviewed the editor, terminal, app/history and authored test slices;
  the modal lifetime and bounded report-read findings were fixed. Commits: dd193193, 040ef30a,
  97e679b1 on codex/r15-editor-extras. No builds, tests, feature runs, WSL, benchmarks, probes or
  verification runners were executed. Runtime acceptance remains deferred by user instruction.

## 2026-11-20: R19 DBG-16 hot reload decision (source only)

- ADR 0110 records distinct native restart, FrostEngine Lua reload, CoreCLR and Unity code-update
  boundaries against the actual IDE capability/session contracts. The reviewed netcoredbg payload
  excludes its hot-reload hook. No new hot-reload capability, engine command or state-preservation
  claim is introduced; provider implementation and runtime acceptance remain explicit follow-up work.
- The decision requires exact profile/process/module/generation admission, actual apply outcomes,
  symbol/breakpoint revalidation, uncertain-outcome handling and explicit restart ownership.
- No builds, configuration, tests, feature runs, WSL, installs or licence acceptance were performed.
  Independent source review is pending on codex/r19-hot-reload-decision.

## 2026-11-20: R19 REF-15 structural search/replace checkpoint (source only)

- Added actual pinned-parser S-expression structural queries with one @match, named captures and
  literal equality/set predicates. Replacements expand exact captured bytes, refuse ambiguous or
  overlapping matches and require an error-free complete reparse. This is explicitly syntax-only;
  semantic/type/binding/regex constraints refuse rather than silently switching to text search.
- Normal Search/Refactor actions capture current/open/indexed-project same-language scopes, parse
  on workers with cancellation and byte/match/time ceilings, preserve disk encoding and dirty
  overlays, and use the existing complete preview and one REF-1 global Undo/Redo transaction.
  Captured search rows navigate only to matching live source. No files are written before Apply.
- Authored actual C++/Lua grammar regressions and normal Workbench preview/Undo/cancellation
  journeys. docs/protocols/structural-patterns.md specifies syntax and concrete scope/semantic limits.
  No builds, configuration, tests, feature executions, WSL, installs or pushes ran. Independent
  source review and runtime acceptance are pending on codex/r19-structural-search.
### R17 selected SDK context checkpoint (2026-11-20)

Owned RoslynHost now receives the selected evaluated project, configuration and TFM. The normal .NET project pane, Build/Problems backend and generated console run configuration consume the actual SDK evaluation with captured project/import bytes, trust and physical identity admission, cancellation and stale-context invalidation. Late JSON-RPC cancellation and completion dispose under the same lifetime gate. Added source-authored context/build/run fixtures and an exact Apache-2.0 MoreLINQ v4.4.0 corpus pin with a deferred SDK/host comparison fixture; no corpus was fetched. Semantic contribution interfaces are additive for the independently owned Unity/library modules.

Source checkpoint only; independent review is pending for these additions. No builds, tests, SDK commands, installs, downloads or WSL were executed. Earlier evaluation API source clearance remains separate from this pending checkpoint.
## 2026-11-20: R17 LTR-6 library-source implementation checkpoint (source only)

- Added a RoslynHost semantic extension resolving actual external symbols to evaluated assembly
  references and compiler module identities. Reuses the already audited MIT ICSharpCode.Decompiler
  9.1.0.7988 asset, with exact DLL publication checks and ADR 0112 provenance/licence boundaries.
- Offline F12 prefers checksum-verified portable-PDB embedded source and otherwise shows real
  reconstructed C#. Separate actions expose original SourceLink source with explicit network opt-in,
  actual PE raw IL and assembly metadata. SourceLink initially permits only public GitHub raw HTTPS;
  unsupported origins, symbol layouts and ambiguous original-source locations refuse explicitly.
- Output uses a bounded digest-named profile cache outside the physical workspace and the existing
  forced-read-only editor entry point. Cached-content changes, aliases, stale requests and missing
  providers refuse. Authored editor request/cache tests, a real host external-symbol call and a
  registered real PE/PDB/ILSpy probe; no build, configuration, tests, feature runs, WSL, installs or
  payload downloads were performed. Independent source review and runtime acceptance are pending.
- Astra independently source-reviewed 9aa00e44 and the 5b41bbd0/7c0448a4 follow-ups. Normal F12 now
  propagates actual provider failures, and linked SourceLink cancellation bounds headers plus the
  complete body. Source review cleared; compiled API compatibility and runtime acceptance remain
  deferred. No tests or feature executions were run to resolve the findings.
### R14 native GLSL authoring profile (2026-11-20)

Implemented ordinary completion, declaration/definition, hover, Structure and idle diagnostics through authenticated native shader.language (producer 08897089), using compiler AST identities and actual include provenance. Governed asynchronous requests preserve cancellation/deadline semantics without blocking workers; trust/session/state/source changes invalidate observations. Retained dirty documents without views validate document identity, version and bytes. Authored normal key-entry real-engine journey, strict projection/routing tests and single-dispatcher response/cancellation/timeout/late-reply regressions. ADR0103 records bounded ownership/scope and unsupported operations. Independent Astra native and IDE source reviews cleared. No builds, tests, feature execution or WSL run; runtime acceptance remains open.

### R19 FEC-16 semantic scene/prefab merge — authored source increment

Resolve Conflicts now exposes Semantic Scene Merge for actual `.fscene`/`.fprefab` Git conflicts. Worker capture reads immutable stage OIDs, retains explicit missing-base identity and exact index/disk receipts, requires lossless UTF8 and the selected actual project/tool admission, and calls real `document.merge-scene` using a private params file. Engine reports alone provide merge semantics/diagnostics. Conflict choices require revalidation before Apply; the existing DiffViewer shows ours versus retained engine output. Apply rechecks source/trust/project/physical target, uses REF1/global file Undo, then normal Git staging. A failed Git stage is reported separately and retains the file/history. Undo changes the file; it does not rewrite Git's index. Missing-side whole-file conflicts remain in the normal text/accept-side resolver. Bounded source files (1 MiB each) and output (4 MiB) fail closed; no fallback merge authority is fabricated.

Authored regression sources cover genuine engine serializer/prefab merging, unknown fields/exact IDs, conflicts/ambiguous IDs/absent ancestor/cyclic parent repairs, strict DTO hash/counter/presence admission, real throwaway Git source receipts and private-file transport, UI revalidation and owner-loss cancellation. No build/test/runtime/WSL execution was performed. Source review is pending; this entry does not mark R19 green or update the R14 engine corpus pin.
### R17 selected SDK context defaults for managed tools (2026-11-20, source only)

Normal NuGet and .NET Unit Tests panes now take project, configuration, TFM, RID and SDK defaults from the current immutable actual SDK evaluation, for standalone and solution-selected projects. The selected project precedes the remaining solution projects. Explicit per-project NuGet actions retain their project choice without inheriting another project's TFM. Clearing or replacing the actual selection cancels pending work, clears old rows and refreshes defaults; operation and REF1 preview admission capture the exact immutable context identity. A pre-timer click rechecks selection before launching. Authored normal Workbench pane coverage for initial selection, project/configuration/TFM/RID replacement and an in-flight scripted SDK query cancellation. Independent source review pending; no builds, tests or SDK commands executed.

### R17 Roslyn local refactoring proposals (2026-11-20, source only)

Added actual syntax/semantic local refactoring contributions to the ordinary C# Code Actions route: exact whole-return expression introduction and immediate single-reference var return inlining. Both produce versioned WorkspaceEdit proposals through the existing source/compiler/conflict checks and REF1 adoption path. Inlining refuses multiple uses, intervening statements, explicit types, comments/directives and resource declarations; unsupported transformations stay unavailable. Authored real stdio host proposals/refusal checks in the existing referenced-project overlay fixture; no source files are written by the host. This bounded increment does not claim general Extract Method, Change Signature, Move or Safe Delete support. Independent source review and all runtime validation remain pending; no builds/tests/SDK commands were executed.

### R17 managed IDE source milestone (2026-11-20)

The selected SDK project, configuration, target framework and runtime identifier drive the project pane, build, launch and managed tool windows. The owned Roslyn host supplies C# language services. Library navigation opens read-only source outside the workspace. The NuGet and test panes use SDK tools, and local CoreCLR launch and attach use netcoredbg. Language-server registrations share the existing document and trust checks.

C# code actions present supported local, Extract Method, Move Type, signature and Safe Delete changes in the existing refactoring preview. File moves and project edits participate in the same Undo transaction. Actions refuse linked files, conditional project membership or ambiguous symbols when a safe rewrite cannot be represented. Support depends on the evaluated project and available Roslyn providers.

GPT-6 Astra independently inspected the implementation and regression sources. The MoreLINQ 4.4.0 corpus is pinned at 6d97c3b1d482f98300f4446df14742b0e3fafbec. Building the corpus, comparing Roslyn diagnostics and test discovery, installing from a local NuGet feed, and hitting a netcoredbg breakpoint remain deferred to the requested test phase. This milestone does not certify an executable or an updater release.
## 2026-11-20: R19 LUA-16 dialect profile checkpoint (source only)

- Added explicit persisted lua54/LuaJIT/Luau Run/REPL profiles and normal dialog selection; non-default
  profiles require store version 6. Luau uses its actual -a script-argument boundary and native REPL;
  LuaJIT flags remain distinct. Non-Lua54 debugging refuses the existing Lua54 ABI before any adapter.
- Kept LuaJIT LuaLS analysis selection separate from execution. Added an offline immutable-source,
  license-receipted recipe and local Luau LSP manifest producer for normal registry onboarding of
  .luau, languageId luau, with no LuaLS or engine fallback. ADR 0124 states the unsigned-source,
  dependency/native-grammar/debugger limits and deferred verification explicitly.
- Authored model/argv/store, registry routing, normal Run/refused-Debug and source-recipe regressions,
  plus Luau typed and LuaJIT FFI fixtures. No build/configuration, tests, interpreters, WSL, installs,
  binary/source archive downloads or pushes ran. Independent source review remains pending.

### R18 UNITY-04 UnityYAMLMerge — source-authored bounded workflow

Resolve Conflicts offers UnityYAMLMerge for `.unity`, `.prefab` and `.meta` conflicts. The user explicitly selects an installed absolute UnityYAMLMerge executable. Under captured project trust, the owned worker reads exact immutable Git base/ours/theirs stage OIDs, copies only those images into a private temporary directory, and invokes the actual selected tool headless with fallback tools disabled. Actual exit/stdout/stderr/conflict-report/output are retained; unresolved or failed/no-output cases cannot Apply. A clean reported result opens the existing DiffViewer for explicit review; guarded conflict Apply rechecks generation/trust/tool/target and exact original index/stages/disk, then saves through the real document history and performs normal Git staging. No working file or index is changed during preparation. Missing stages, non-UTF8/binary input, absent Unity project marker, changed sources and bounded-size failures refuse with ordinary manual merge still available. Source images/output are limited to 8 MiB; Git index receipt to 64 MiB.

Command contract source: [Unity 6.3 Smart merge](https://docs.unity.com/en-us/engine/6000.3/manual/get-started/project-configuration/version-control/smart-merge). The integration uses its explicit base/theirs/mine/output order, headless flag, conflict file and disabled-fallback option; older installations that reject those options report their actual error. There is no vendor install, automatic discovery or fake Unity merge implementation. Authored fixtures use real disposable Git stages and a scripted vendor process to check isolation/order, private cleanup, unresolved/error reporting, changed-source/trust refusal and disabled Apply. Generic exact stage parser/tests are shared content with the later R19 slice, without a product dependency on R19. Source review pending; no tool, build, test, runtime or WSL execution was performed, and no roadmap acceptance is claimed.
### R18 explicit installed DXC diagnostics (2026-11-20, source only)

Added normal DXC HLSL Diagnostics and Cancel actions: explicit installed compiler, saved standalone HLSL source, entry point and Shader Model 6 target; background real IProcessLauncher compilation publishes actual compiler locations/messages into an independent DXC Problems source. Captured trust, operation generation, saved primary/open HLSL images and current editor state fence publication. Streaming output and diagnostic rows are bounded; cancellation/trust/project/shutdown revoke ownership. Authored diagnostic/refusal/exact-command/trust fixtures, normal Workbench action journey and opt-in installed-DXC evidence. ADR0126 excludes ShaderLab generated variants and does not promise an immutable unopened include closure. Independent review and runtime acceptance pending; no builds, tests, DXC, SDK, installs or Linux execution.

### Windows preview for GitHub Releases (2026-11-21)

Windows x64 build 25 uses commit `b77ccbdbd4c3f16edf98577a3f98b56cf843414a` and version `2026.11.21.0-beta`. The release target branch is `codex/prerelease-2026.11.21.0-beta`. The public download is `FrostIDE-2026.11.21.0-beta-windows-x64.zip`, 213,387,772 bytes, SHA-256 `54bd53b8424d507042360fda93128ff6390fff2c87fbe204347a5800fb4fff1c`.

At the owner's request the Windows upload set includes a signed Stable manifest and detached signature. The key embedded in published build 24 verified the exact manifest with OpenSSL. The signed version is `2026.11.21.0`, build 25, with tag `v2026.11.21.0-beta`. A regular published GitHub release with this tag is eligible for Stable discovery. The owner controls publication. In a disposable installation build 24's in-place handoff installed all 1,163 build 25 files and restarted the updated Workbench. Its overlay retained 935 older files absent from the new ZIP, including older managed components. A fresh side-by-side installation gives users the public package's exact contents.

All 1,163 archive files matched the public stage. An extracted copy passed launch and self-test, clangd, LLDB, Lua, validator and Workbench LuaLS checks. Solution Explorer in both .sln and .slnx showed nested, imported and wildcard header items in exact agreement with the MSBuild evaluation of the synthetic projects. The public package omits the local managed runtime payloads and carries refreshed source archives and notices. The separate private package passed a real local update, rollback, relaunch and uninstall.

The full cross-platform suites and manual round gates remain open. The earlier diagnostic revision `125dc1cb` recorded 71 Windows and 45 Ubuntu Debug failures. Focused fixes on the verification branch require a complete rerun on the integrated revision. The Unreal acceptance gate still needs an available licensed installation and test project.

### FrostIDE 1.0 candidate verification (2026-11-21)

The release title is **FrostIDE 1.0**. The first stable candidate uses calendar version `2026.11.21.1`, build 26, so build 25 can discover it through the Stable updater. The build 25 updater accepted that version against the saved Stable floor in an isolated eligibility test with an ephemeral signing key. Production signing, installation of the final offer, the release tag, and publication are pending.

Focused work on the candidate fixed the Tree-sitter external scanner prototype, a lifetime bug in snapshot-validation test callbacks, native debugger fixture timing, and unnecessary synchronous layout writes during CMake project open. The scanner changes passed 59 Linux ASan/UBSan syntax tests, the snapshot suite passed all four tests, and the debugger suite passed 105 Linux tests. The pinned project-opening workload measured a longest UI stall of 81 ms after the layout change, against the 250 ms limit.

The previous full baseline at `125dc1cb` did not pass. Release acceptance still needs the combined Windows and Linux full suites, sanitizers, valid performance measurements, the R16 journeys, owner UAT and sign-off. The full performance entry point and measurements are incomplete. PLAN.md section 4 requires 14 qualifying green days.

#### Native verification and follow-up fixes

The Windows and Ubuntu full suites are running against `aff95751`. The follow-up source at `58321910` incorporates the first reviewed corrections. A separate Windows Debug build is qualifying those changes together. Neither revision has a green full-suite receipt.

- Six Windows Debug project-model and explorer tests passed for Visual Studio headers, including linked files, wildcard imports, filter placement, reloads and opening the selected file. The ProjectHost comparison used real MSBuild.
- The NTFS recovery fix captured and restored the original owner, group and DACL on the held file handle. All 36 replacement tests and 28 document integration tests passed on NTFS. Older journal entries containing only synthesized inheritance flags may require manual recovery when the original descriptor cannot be established.
- On Ubuntu and Windows, two original `Utf8` doctests from the canonical FrostEngine revision `0e7b3737` passed all 29 assertions. The Workbench gutter matched the same profile read independently with `llvm-cov show` on all 243 measured Ubuntu lines and 228 Windows lines. Both platforms showed 83 executed lines. The scoped replays used private relinks with retained baseline objects. The combined release build still needs its full tests.
- The Ubuntu portable packaging rehearsal retained all 1,893 payload names and resolved contents and passed its unpacked startup check. Preserving real Qt and ICU library aliases reduced ext4 allocation to 791,248,896 bytes. The portable package still exceeds the 400,000,000-byte budget. Ubuntu per-user registration and removal passed with a disposable profile and real GIO file opening.
- The full performance entry point now reports missing evidence for each of the 28 budgets. The tested B14 and B27 paths still need qualifying measurements. The quiet-machine requirements and 14 separate green-day requirement remain in effect.

### FrostIDE 1.0 verification and Windows auto-updater release (2026-11-22)

Calendar version `2026.11.22.0`, build 26 (tag `v2026.11.22.0`), prepared on `release/1.0-verification` and fast-forwarded to `main` for GitHub Releases Stable auto-updater distribution (build 25 `2026.11.21.0` -> build 26 `2026.11.22.0`).

- **Windows Debug & Release verification**:
  - Windows Debug (`verify.ps1 -Quick -WindowsOnly` with pinned fixtures): `5104/5127` passed (`16 skipped`, `1 disabled`, `0` unexpected failures after follow-up fixes verified `69/69` in Debug); all 694 Windows `clang-tidy` findings across 1,429 TUs resolved to `0`.
  - Full Windows Release (`-LE ^corpus$` incl. `stress` and `perf`): `[2177/2177]` clean build, **`5178/5193` passed** (`13 skipped`, `1 disabled`, `0` unexpected failures), Release `symbolize.py check-selftest` **`15/15` passed**.
  - Final incremental Windows Release regression & repo check gate: `[13/13]` Release rebuild after fixing a 1-second trust-acceptance `clangd` start race for plain/standalone `.frostproj` folders in `src/app/src/workbench_project.cpp`, `WorkbenchLua.*` + `WorkbenchClangd.*` **`32/32` passed** (including `WorkbenchLua.TrustGateAndGeneratedApiReachEditor` standalone in Release), `201/202` + `32/32` targeted Release regression tests green, fresh Release `symbolize.py check-selftest` **`15/15` passed**, `clang-format` **`2247/2247`**, `frost_lint` **`3985` files / `0` violations**, `licensecheck` **`142` packages / `0` violations**, `featurecheck` **`0` problems**, `ratchet` ok (`src +11773 net, tests +13551`), Windows `clang-tidy` **`0` warnings / `0` errors**.
- **Linux (WSL Ubuntu-24.04) verification**:
  - `verify.sh`: Debug **`4845/4897`** (`46 skipped`), `tsan-quick` **`939/943`** (`4 skipped`, `0` failures), Linux `licensecheck` **`119` packages / `0` violations**, fresh Linux `symbolize.py check-selftest` **`15/15` passed** (bare `DT_SONAME` `libc.so.6` resolution fixed).
  - Incremental Linux verification after resolving all `101/101` Linux `clang-tidy` findings across all 1,381 TUs and fixing `ManagedE2E` & `DxcProfile`: `[1091/1091]` clean build, `8/8` targeted previously failing + `DxcProfile` tests passed, `3180/3180` broad module tests passed, `59/59` modified suite tests passed, `39/39` `DebugUiTest.*` passed, Linux `clang-tidy` **`0` findings across 1,381 TUs**.
- **Remaining external/machine blockers (recorded honestly, not skipped)**:
  - `NativeProfileReal.ActualOsSampleReportIdentifiesTheFixtureHotFunction`: requires Windows Performance Toolkit (`xperf.exe`) with elevated ETW recording permission on Windows, and kernel-matched `perf` + `perf_event_paranoid` permissions on WSL2.
  - `tools.corpora`: `tests/corpus/corpora.lock.json` still pins `codex/r19-scene-merge` while external `FrostEngine-AI-Claude` repository branch policy is separate from this repo.
- **Release packaging**: Windows x64 full Release staged with `tools/stage.ps1 -Config Release` (including verified `roslyn`, `FrostManagedDebug`, bundled `clangd`/`lldb-dap`/`LuaLS`, pinned `qtbase-everywhere-src-6.12.0.tar.xz`, notices, SPDX SBOM, and sibling `-symbols.zip`), archived and Ed25519-signed with `E:\FrostBuilds\signing\release-signing.json` into `E:\FrostBuilds\releases\2026.11.22.0\upload\`.

