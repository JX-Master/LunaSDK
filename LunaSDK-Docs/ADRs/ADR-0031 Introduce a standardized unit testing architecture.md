## Status
Approved.

## Last updated
2026/12/24

## Background
The `Tests/` directory currently mixes approximately 44 targets with four different purposes:

1. Roughly 26 headless automated unit and integration tests (such as `RuntimeTest`, `VariantUtilsTest`, `ECSTest`, `ZipTest`, `PakTest`, `AssetTest`, `HTTPTest`, `HTTPSTest`, `TLSTest`, `FrontendTest`, `MCPTest`, `GUIRedrawTest`, `EditorGUIRedrawTest`, `TouchInputTest`, `GameGUITest`, `GameGUIEditorServiceTest`, `GameGUIEditorTest`, `SDFTest`, `WindowEventTest`, and `WindowAppDirTest`).
2. Roughly 15 interactive visual demos (`RHITests/`, `WindowTest`, `AHITest`, `VGTest`, `VGCurveTest`, `FontArrangeTest`, `GUITest`, `EditorGUITest`, and `ImGuiTest`) that open a window and run an event loop until closed manually.
3. Helper server and packaging smoke targets (`MCPTestServer` and `IOSPackageSmoke`).
4. Unmigrated or incomplete directories (`HashBenchmark` without a `.Target.cs` file and empty `WindowKeyInputTest`).

This layout causes several practical problems:

- **Fragmented assertions and error checks**: Tests define incompatible macros (`#define lutest luassert_always`, `#define check`, `#define CHECK`), duplicate `must(R<T>)` and `expect_error(R<T>, ResultCode)` helpers in eight or more files, or return raw integer error codes.
- **Poor diagnostics and blocking failures**: `luassert_always` and `lupanic_if_failed` invoke `_wassert` in Windows Debug builds, displaying modal dialogs that block automation and abort immediately without printing expected/actual values, `ResultCode` metadata, or continuing to remaining tests.
- **No unified discovery, filtering, reporting, or runner**: Test functions are invoked from handwritten lists. There is no shared `--list`, `--filter`, tag filtering, timing, JSON/JUnit output, or `lunabuild test` command. `BuildTargetCategory.Tests` conflates automated tests, helper libraries (`RHITestBed`), and interactive demos. CI workflows currently build `Engine` targets only and do not build or execute tests.

Any testing architecture for LunaSDK must satisfy its core constraints:

- No C++ exceptions (`-fno-exceptions`) and no RTTI (`dynamic_cast`, `typeid`).
- Strict `Luna::init()` / `Luna::close()` heap lifetimes: objects alive before `Luna::init()` or after `Luna::close()` must not perform Luna heap allocations.
- Non-unloadable `Module` instances: initialized modules close only during `Luna::close()`, and some tests explicitly exercise repeated `init()`/`close()` cycles or pre-initialization configuration.
- Cross-platform entry points: CLI targets use `main()`, whereas `Window` targets use `Window/AppMain.hpp` (`luna_main(argc, argv)`).
- Existing Python interoperability drivers (`Tests/ZipTest/Interop.py`, `Tests/TLSTest/Interop.py`) and subprocess self-tests (`WindowAppDirTest`).

## Decision
Adopt a self-hosted, three-layer unit testing architecture consisting of: (1) foundational SDK, `Window`, and `LunaBuild` enhancements; (2) a dedicated `Test` module paired with a `lunabuild test` orchestrator; and (3) migration of automated tests, relocation of interactive demos to `Examples/`, and CI integration.

### Layer 1: LunaSDK Foundation
Extend `Runtime`, `Window`, and `LunaBuild` with the minimal reusable primitives required by automated testing:

1. **Customizable assertion handler and non-interactive dialog control (`Runtime/Assert.hpp`)**
   - Add `assert_handler_t`, `default_assert_fail`, `set_assert_handler`, and `get_assert_handler`, backed by a zero-initialized `SpinLock` so handlers can be installed, queried, and invoked before `Luna::init()` and after `Luna::close()` without heap allocation. The lock is released before invoking the handler.
   - Add `set_assert_dialog_enabled` and `is_assert_dialog_enabled`. When dialogs are disabled, `default_assert_fail` writes formatted diagnostics to `stderr`, flushes, and aborts without blocking on UI dialogs; on Windows MSVC builds this also disables CRT abort/error/assert modal dialogs.
   - Avoid `Luna::memalloc`/`Luna::memfree` inside `Platform::assert_fail` (use `Platform::memalloc`/`Platform::memfree`) so assertion reporting never re-enters user memory profiling or crashes outside Runtime lifetime.

2. **Debugger detection and backtrace hardening (`Runtime/Debug.hpp`)**
   - Add `is_debugger_present()` (`IsDebuggerPresent()` on Windows, `sysctl` `P_TRACED` on Apple platforms, `/proc/self/status` `TracerPid` on Linux/Android).
   - Change Windows `stack_backtrace_symbols` and `free_backtrace_symbols` to allocate via `Platform::memalloc`/`Platform::memfree` so capturing backtraces does not emit user memory profiler events, and guard symbol lookup against calls outside `Platform::debug_init()` / `Platform::debug_close()`.

3. **Memory profiler deallocation size fix and lifecycle cleanup (`Runtime/Profiler.hpp`, `Runtime/Source/Memory.cpp`)**
   - Add `usize size` to `ProfilerEventData::MemoryDeallocate` and add a defaulted `usize size = 0` parameter to `memory_profiler_deallocate(void* ptr, usize size = 0)`.
   - Pass `Platform::memsize(ptr, alignment)` from `memfree` before freeing so over-aligned allocations (`alignment > MAX_ALIGN`) are accounted accurately without invoking `_msize` / unaligned size queries on aligned pointers.
   - Pass `get_size()` from RHI D3D12/Vulkan `DeviceMemory` deallocation sites.
   - Free the calling thread's `ProfilerThreadContext` during `profiler_close()`.

4. **Standard stream TTY detection and opt-in VT mode (`Runtime/StdIO.hpp`)**
   - Add `enum class StandardStream : u8 { input, output, error }`, read-only `is_standard_stream_tty(StandardStream)`, and opt-in `enable_standard_stream_virtual_terminal(StandardStream)` without changing ADR-0006's default raw-byte, no-console-mutation semantics.

5. **Temporary directory and recursive directory operations (`Runtime/File.hpp`)**
   - Add query-only `const c8* get_temp_dir()` and `void release_temp_dir(const c8* path)` returning a `memalloc`-allocated, null-terminated normalized absolute UTF-8 path string (`GetTempPathW` + `GetFullPathNameW` on Windows; `TMPDIR` / `P_tmpdir` / `"/tmp"` resolved to absolute on POSIX), matching `get_process_path()` / `release_process_path()`.
   - Add `RV create_dir_recursive(const c8* path)` (idempotent for existing directories, returns `E_NOT_DIRECTORY` when a file blocks creation).
   - Add `RV delete_file_recursive(const c8* path)` (does not follow symlinks or Windows reparse points/junctions, and closes directory iterators before deleting children or parent directories).

6. **Log lifecycle reset (`Runtime/Source/Log.cpp`)**
   - Initialize `FileLog::enabled = false` explicitly and reset `g_platform_log` and `g_filelog` cleanly across `log_init()` / `log_close()` cycles.

7. **Environment variable API (`Runtime/Environment.hpp`)**
   - Add `const c8* get_environment_variable(const c8* name)`, `void release_environment_variable_string(const c8* value)`, `RV set_environment_variable(const c8* name, const c8* value)`, and `RV remove_environment_variable(const c8* name)` with UTF-8/UTF-16 conversion on Windows. `get_environment_variable` returns `nullptr` when unset, invalid, or on platform error, and a non-null `""` when set to empty; returned snapshots are backed by `Platform::memalloc`/`Platform::memfree` so queries are safe outside Runtime lifetime.

8. **Subprocess API (`Runtime/Process.hpp`)**
   - Add `IProcess`, `ProcessDesc`, `ProcessPipeMode`, `ProcessEnvEntry`, `ProcessExitStatus`, `ProcessOutput`, `new_process`, deadlock-free `run_process`, and `get_current_process_id()`.
   - On Windows, use `CreateProcessW` with CRT-compatible argument quoting, UTF-16 sorted environment blocks, `NUL` redirection, and `STARTUPINFOEXW` with `PROC_THREAD_ATTRIBUTE_HANDLE_LIST` to avoid leaking unrelated handles.
   - On POSIX (excluding iOS, where `new_process` returns `E_NOT_SUPPORTED`), use `fork` + `execve`/`execvp` with a `FD_CLOEXEC` exec-error pipe and `SIGPIPE`-safe pipe writes. Pre-resolve `executable` against `PATH` in the parent when replacing the environment.
   - `run_process` drains `stdout`/`stderr` and writes `stdin` on worker threads to prevent pipe deadlocks and terminates the child on `E_TIMEOUT`.

9. **Console entry point option for Window executables (`Window/Windows/AppMainWindows.inl`)**
   - Support an opt-in `LUNA_WINDOW_CONSOLE_MAIN` macro so console `Executable` test targets using `AppMain.hpp` compile with `int main()` (retaining UTF-8 `argv` conversion via `win32_get_argv`) and link `/SUBSYSTEM:CONSOLE`, while GUI targets continue defaulting to `WinMain`.

10. **LunaBuild `Examples` category and target tags (`Tools/LunaBuild`)**
    - Add `BuildTargetCategory.Examples` (default disabled, selectable via `--category Examples`).
    - Add generic `TargetRules.Tags(params string[] tags)` normalized, deduplicated, and reset across `ToDefinition` evaluations, exposed on `BuildTargetDefinition`, `inspect`, and `target.inspect` graph nodes.

### Layer 2: Dedicated `Test` Module and `lunabuild test`
- Add `Modules/Luna/Test` (`Category = BuildTargetCategory.Tests`, depends only on `Runtime`, not registered as a `Luna::Module`). All internal framework containers (`TestString`, `TestVector<T>`), failure records, leak tracker entries, formatter buffers, and reporter buffers use `SystemAllocator` (`malloc`/`free`) rather than `Luna::memalloc`, and timing uses OS monotonic timers (`QueryPerformanceCounter` / `mach_absolute_time` / `clock_gettime(CLOCK_MONOTONIC)`) to avoid `<chrono>` exception-handler warnings under `-fno-exceptions`, so the framework works before `Luna::init()` and after `Luna::close()` without polluting memory leak checks:
  - Zero-allocation static test registration via an intrusive linked list (`LUNA_TEST`, `LUNA_TEST_F`, `LUNA_TEST_EX`, `LUNA_TEST_F_EX`, `LUNA_TEST_ENVIRONMENT`) sorted deterministically before execution.
  - Exception-free assertions: non-fatal `luexpect_*` and RAII-safe fatal `lurequire_*` (early `return`), including `luexpect`/`luexpect_true`/`luexpect_false`, comparison macros (`eq`/`ne`/`lt`/`le`/`gt`/`ge` with mixed signed/unsigned support), `luexpect_near`, `luexpect_streq`/`strne`, `luexpect_bytes_eq`, Luna `R<T>`/`RV`/`ResultCode` assertions (`luexpect_ok`, `lurequire_ok`, `lurequire_unwrap`, `luexpect_failed`, `luexpect_err`, `luexpect_status`), `luadd_failure`, `lufail`, `luskip`, `luscoped_trace`, `lurequire_no_fatal_failure`, and extensible `ValueFormatter<T>` without `<iostream>`.
  - Thread-safe failure recording (`SpinLock`-protected active context and thread-local scoped trace stack), `TestEnvironment` hooks, `RuntimePolicy::auto_init` / `RuntimePolicy::manual` switching, `ScopedTempDir`, `ScopedMemoryLeakCheck` (tracking only allocations created inside the scope via `Profiler`), Death Tests (`luexpect_death`, `lurequire_death`, `luexpect_death_exit`, `lurequire_death_exit`, `run_self_subprocess`) built on `Runtime/Process.hpp`, and `LUNA_TEST_MAIN()` / `LUNA_WINDOW_TEST_MAIN()`.
  - Unified CLI (`--help`/`-h`, `--list`, `--list-json`, `--filter`, `--tag`, `--exclude-tag`, `--run-disabled`, `--repeat`, `--shuffle`, `--seed`, `--fail-fast`, `--break-on-fail`, `--check-leaks`, `--color auto|always|never`, `--reporter text|json|junit`, `--report-file`).
- Add `Tests/TestSelfTest` (`Category = BuildTargetCategory.Tests`, `Tags("unit", "test-framework")`) exercising assertions, formatters, fixtures, global environments, `RuntimePolicy::manual`, `ScopedTempDir`, `ScopedMemoryLeakCheck`, multithreaded assertions, death tests, and CLI/report behavior.
- Add project-agnostic `lunabuild test` to `Tools/LunaBuild` (`CppTargetGraphGenerator.GenerateTargets`, `TestTargetSelector`, `TestExitClassifier`, `JUnitReportMerger`) to build matching test targets in a single graph and run them with `--target` (repeatable/comma-separated or positional), `--tag`, `--exclude-tag`, `--filter`, `--jobs`/`-j`, `--timeout`, `--list`, `--no-build`, `--fail-fast`, `--junit`/`--output`, `--verbose`, crash/timeout detection, and merged JUnit XML reporting.

### Layer 3: Test Migration, `Examples/` Separation, and CI
- Migrate the 28 automated tests in `Tests/` to the `Test` module (29 desktop executable tests in total including `TestSelfTest`, with `IOSPackageSmoke` retained in `Tests/` as an iOS-only packaging smoke target), preserving custom CLI dispatch modes needed by `Interop.py` scripts (`ZipTest`, `PakTest`, `TLSTest`, `HTTPSTest`) and subprocess tests (`RuntimeTest`, `WindowAppDirTest`).
- Move the 15 interactive visual demo and helper targets (`RHITests/` including `RHITestBed`, `WindowTest`, `AHITest`, `VGTest`, `VGCurveTest`, `FontArrangeTest`, `GUITest`, `EditorGUITest`, `ImGuiTest`, and `MCPTestServer`, along with `Shared/InteractiveGUIDemo.hpp`) into a dedicated top-level `Examples/` directory with `Category = BuildTargetCategory.Examples`, and add `"Examples"` to `LunaSDK.Project.cs` `TargetDirectories(...)`.
- Clean up legacy directories (`WindowKeyInputTest`, `HashBenchmark`).
- Integrate `LunaBuild.Core.Tests` and `lunabuild test --exclude-tag gpu,window` (with JUnit XML report artifact upload via `if: always()`) into `.github/workflows/ci-windows-main.yml` and `.github/workflows/ci-macos-main.yml`.

## Impact
- **Positive**: Removes modal assertion hangs and over-aligned memory profiler accounting bugs; provides portable environment, temp directory, recursive directory, TTY, debugger, and subprocess primitives reusable by both tests and applications; cleanly separates automated tests from interactive demos in `LunaBuild` and repository layout.
- **Compatibility**: Existing `Runtime`, `Window`, and `LunaBuild` callers remain source-compatible (`memory_profiler_deallocate` defaults `size = 0`; `LUNA_WINDOW_CONSOLE_MAIN` is opt-in; `BuildTargetCategory.Examples` is additive).
- **Trade-offs**: Maintaining a small self-hosted test module requires internal ownership of assertion/reporter code, offset by zero external dependencies and native integration with LunaSDK types and lifecycle rules.

## Alternatives considered
### Adopt GoogleTest, Catch2, or doctest
Catch2 and doctest rely heavily on exceptions and `<iostream>`/`<sstream>`, which conflict with `-fno-exceptions -fno-rtti`. GoogleTest adds substantial third-party maintenance overhead and has no native awareness of `ResultCode`, `R<T>`, `explain()`, `Luna::init()`/`close()`, `Profiler`, or `Window/AppMain.hpp`.

### Merge all tests into a single monolithic test executable
A single executable would force `Runtime` tests to link `RHI`, `Window`, `GUI`, `mbedtls`, and `libzip`, lose process-level crash and global-state isolation, complicate `AppMain.hpp` and `MetaHeaders` integration, and prevent skipping `gpu`/`window` suites in headless environments. Per-module executables orchestrated by `lunabuild test` preserve isolation and incremental build speed.

### Implement fatal assertions via `setjmp`/`longjmp`
`longjmp` skips C++ destructors, leaking `Ref` objects and Luna heap memory and causing undefined behavior or crashes during `Luna::close()`. Early `return` from test bodies preserves full RAII cleanup.

### Keep interactive demos inside `Tests/` differentiated only by tags
Interactive demos have fundamentally different lifecycle and usage (manual window inspection vs automated pass/fail verification). Placing them under `Examples/` with `BuildTargetCategory.Examples` keeps `Tests/` unambiguous for both developers and tooling.

## Version history
* **2026/12/24** Proposed and approved full three-layer unit testing architecture.
* **2026/12/24** Implemented Layer 1 across `Runtime`, `RHI` (`DeviceMemory` profiler deallocate size), `Window` (opt-in `LUNA_WINDOW_CONSOLE_MAIN`), `LunaBuild` (`BuildTargetCategory.Examples` and `TargetRules.Tags`), and `Tests/RuntimeTest`. During verification, fixed three pre-existing `Runtime` bugs: Windows `File.cpp` calling `memfree()` before reading `GetLastError()` (clobbered under `--memory-profiler`), `BasicString::resize(0)` dereferencing `nullptr`, and `utf8_to_utf16_str`/`utf16_to_utf8_str` writing into a null buffer on empty input; also switched non-dialog Windows `Platform::assert_fail` to `TerminateProcess` to avoid `DLL_PROCESS_DETACH` tearing down static state while Runtime is still open. Verified on Windows x64: `LunaBuild.Core.Tests` (34/34, zero warnings), `inspect --root .`, `RHI` Debug shared `--memory-profiler`, `RuntimeTest` Debug shared `--memory-profiler` and Release static, `WindowEventTest` Debug shared, and `WindowAppDirTest` Debug shared all passed. POSIX, macOS, iOS, and Android paths were written by inspection and have not yet been compiled or executed on those hosts.
* **2026/12/24** Refactored `get_temp_dir()` from `R<Path>` to `const c8* get_temp_dir()` paired with `void release_temp_dir(const c8* path)` (matching `get_process_path()` / `release_process_path()`), removed `#include "Path.hpp"` from `Runtime/File.hpp`, and updated `RuntimeTest` call sites. Verified on Windows x64: `RuntimeTest` Debug shared `--memory-profiler` and Release static both passed.
* **2026/12/24** Refactored `get_environment_variable()` from `R<String>` to `const c8* get_environment_variable(const c8* name)` paired with `void release_environment_variable_string(const c8* value)` (backed by `Platform::memalloc`/`Platform::memfree` with UTF-16 to UTF-8 conversion on Windows and snapshot copying on POSIX), removed `#include "String.hpp"` from `Runtime/Environment.hpp`, and updated `RuntimeTest` call sites (including a snapshot-lifetime check). Verified on Windows x64: `RuntimeTest` Debug shared `--memory-profiler` and Release static both passed.
* **2026/12/24** Implemented Layer 2: added `Modules/Luna/Test` (using `SystemAllocator` and OS monotonic timers), `Tests/TestSelfTest`, and project-agnostic `lunabuild test` (`CppTargetGraphGenerator.GenerateTargets`, `TestTargetSelector`, `TestExitClassifier`, `JUnitReportMerger`). During verification, `ScopedMemoryLeakCheck` uncovered a pre-existing profiler imbalance bug in `Modules/Luna/Runtime/Source/Platform/Windows/Thread.cpp` (`utf8_to_wchar_buffered(name)` allocated via `Luna::memalloc` while unqualified `memfree(buf)` resolved to `Platform::memfree`, skipping `memory_profiler_deallocate`), fixed by calling `Luna::memfree(buf)`. Also switched surviving death-child exit on Windows (`finish_death_child_survived`) to `TerminateProcess(..., 0)` to avoid `DLL_PROCESS_DETACH` running while Runtime is still open. Verified on Windows x64: `LunaBuild.Core.Tests` (37/37, zero warnings), `inspect --root .` (95 targets), `TestSelfTest` Debug shared `--memory-profiler -- --check-leaks` (0 leaks), `TestSelfTest` Release static, `lunabuild test --tag test-framework --junit` (17 tests, 0 failures, 0 errors, 1 skipped), mixed `TestSelfTest` + `RuntimeTest` single-graph concurrent run with merged JUnit XML (18 tests, 0 failures, 0 errors, 1 skipped), and `lunabuild test --list --tag test-framework` all passed. POSIX, macOS, and Linux paths were written by inspection and have not yet been compiled or executed on those hosts.
* **2026/12/24** Completed Layer 3: migrated all 28 automated tests in `Tests/` to `Modules/Luna/Test` (29 desktop executable tests including `TestSelfTest`; `IOSPackageSmoke` kept in `Tests/`), relocated 15 interactive demo and helper targets (`RHITests/`, `WindowTest`, `AHITest`, `VGTest`, `VGCurveTest`, `FontArrangeTest`, `GUITest`, `EditorGUITest`, `ImGuiTest`, `MCPTestServer`, and `Shared/InteractiveGUIDemo.hpp`) to `Examples/` with `BuildTargetCategory.Examples`, removed obsolete `Tests/WindowKeyInputTest` and `Tests/HashBenchmark`, and integrated `LunaBuild.Core.Tests`, `lunabuild test --exclude-tag gpu,window`, and JUnit XML artifact uploads into `.github/workflows/ci-windows-main.yml` and `.github/workflows/ci-macos-main.yml`. During verification, fixed a pre-existing Windows DLL sentinel function-pointer bug in `Runtime` (`Reflection.hpp`, `Object.hpp`, `TypeInfo.cpp`) by exporting `get_unsupported_copy_ctor`/`get_unsupported_move_ctor`/`get_unsupported_copy_assign`/`get_unsupported_move_assign` so inline header templates record `LunaRuntime.dll`'s canonical sentinel addresses instead of consumer import-thunk addresses; also fixed ordering/isolation in `AssetTest` and `MCPTest`, replaced `lurequire_true` with `luexpect_true` in non-void helpers/lambdas in `TLSNetworkTest` and `TLSTest`, and cast `volatile u32 g_destroyed` to `u32` at the assertion site in `WindowEventTest`. Verified on Windows x64: `LunaBuild.Core.Tests` (37/37), `inspect --root .` (95 targets on Windows: 15 `[Examples]`, 30 `[Tests]` including `Test` module + 29 desktop tests), Debug shared full suite (29/29 targets; JUnit: 161 tests, 0 failures, 0 errors, 2 skipped, 40.61s), Release static headless suite `--exclude-tag gpu,window` (25/25 targets; JUnit: 146 tests, 0 failures, 0 errors, 2 skipped, 33.26s), `Examples` Debug shared build (`Nodes: 1826, Actions: 124`), and all four Python interoperability scripts (`ZipTest/Interop.py`, `PakTest/Interop.py`, `TLSTest/Interop.py`, `HTTPSTest/Interop.py`) all passed. macOS/Linux builds, POSIX paths, and remote CI workflow runs have not yet been executed on those hosts.
