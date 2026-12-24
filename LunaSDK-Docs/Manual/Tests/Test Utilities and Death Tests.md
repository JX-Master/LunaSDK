## Designed functionality

Beyond registration and assertions, the `Test` module provides three built-in utilities for common systems-testing scenarios:

- **`ScopedTempDir`**: Creates a unique, isolated temporary directory for filesystem tests and deletes it automatically on scope exit.
- **`ScopedMemoryLeakCheck`**: Detects leaked `Luna::memalloc` allocations inside a scope or across an entire test when memory profiling is enabled.
- **Death tests and `run_self_subprocess`**: Verify that fatal assertions, panics, or invalid-usage paths terminate abnormally with expected diagnostics without crashing the parent test process.

## Concepts

- **`ScopedTempDir`**: Built on `get_temp_dir()` / `release_temp_dir()`, `new_uuid_v4()` (falling back to process ID + atomic counter), `create_dir_recursive()`, and `delete_file_recursive()`. It requires Luna Runtime to be initialized when constructed and destroyed.
- **`ScopedMemoryLeakCheck`**: Subscribes to `ProfilerEventId::MEMORY_ALLOCATE` and `ProfilerEventId::MEMORY_DEALLOCATE` events using an internal hash table backed by the C runtime heap (`malloc` / `calloc` / `free`). Because it tracks only pointers allocated *after* the guard starts, freeing pre-existing blocks does not mask new leaks inside the scope.
  - When a build is compiled without `LUNA_MEMORY_PROFILER_ENABLED`, `ScopedMemoryLeakCheck::is_profiler_enabled()` returns `false` and the guard becomes a no-op.
  - Some Runtime operations allocate long-lived caches that persist until `Luna::close()`, such as `Name` interning or the thread-local `Error::message` buffer populated by `set_error()`. Tests that intentionally trigger those first-time caches can opt out of automatic per-test leak checks via `TestOptions::check_memory_leaks = false`.
- **Self-re-executing death tests**: Because LunaSDK disables C++ exceptions and terminates via `assert_fail` / `lupanic` / OS signals, death tests run the target statement inside a freshly spawned child copy of the same test executable using `run_self_subprocess`.
  - The parent invokes itself with internal flags `--luna-test-death-child <Suite.Test> --luna-test-death-index <N>` and captures `stdout` / `stderr`.
  - The child disables assertion dialogs (`set_assert_dialog_enabled(false)`), skips earlier death checks (`index < N`), executes only the target statement at index `N`, and terminates with exit code `0` if the statement returns without dying. On Windows, the surviving child uses `TerminateProcess(..., 0)` so DLL teardown does not run while Runtime is still open.
  - The parent verifies the child terminated abnormally (non-zero exit code or signal, or exact exit code for `*_death_exit`) and that `stderr` contains the expected substring.

## Programming guide

### 1. Temporary directories with `ScopedTempDir`

1. Construct `Test::ScopedTempDir dir("MyPrefix");` inside a test while Luna Runtime is initialized.
2. Check `lurequire_true(dir.valid())` (or inspect `dir.errcode()`).
3. Use `dir.c_str()`, `dir.path()`, or `dir.child_path("nested/file.bin")` to build paths under the directory.
4. Call `dir.keep(true)` if you want to preserve the directory for post-mortem debugging; otherwise the destructor removes the directory tree recursively.

### 2. Memory leak checking with `ScopedMemoryLeakCheck`

- **Per-test checking**: Build with `--memory-profiler` and pass `--check-leaks` to the test executable (or set `RunConfig::check_memory_leaks = true`). Any `auto_init` test with `check_memory_leaks = true` that leaves unfreed `Luna::memalloc` blocks fails with `FailureKind::memory_leak`.
- **Per-scope checking**: Construct `Test::ScopedMemoryLeakCheck guard(fail_on_leak, luna_u8_string(__FILE__), __LINE__);`.
  - Call `guard.snapshot()` to inspect `MemoryLeakStats` (`leaked_allocations`, `leaked_bytes`, `total_allocations`, `total_deallocations`) mid-scope.
  - Call `guard.finish()` to stop tracking and optionally record a failure immediately.
  - Call `guard.dismiss()` to stop tracking without recording a failure.
  - Otherwise the destructor calls `finish()` automatically.
- Use `if(!Test::ScopedMemoryLeakCheck::is_profiler_enabled()) luskip("...");` in tests that strictly require memory profiling.

### 3. Writing death tests

Use one of the four death-test macros (default timeout is `10000` ms):

| Non-fatal | Fatal | Condition |
| --- | --- | --- |
| `luexpect_death(_stmt, _stderr_substr)` | `lurequire_death(_stmt, _stderr_substr)` | Child terminates with signal or non-zero exit code, and `stderr` contains `_stderr_substr`. |
| `luexpect_death_exit(_stmt, _code, _stderr_substr)` | `lurequire_death_exit(_stmt, _code, _stderr_substr)` | Child exits normally with exact code `_code`, and `stderr` contains `_stderr_substr`. |

Pass `nullptr` or `""` for `_stderr_substr` when you only want to assert abnormal termination. Multiple death checks may appear inside a single test; each check runs in its own isolated child process, so any setup code executed before a death check should be fast and deterministic.

### 4. Spawning custom subprocess modes

When a test needs to exercise a custom child-process CLI flag (for example, testing an unconfigured module state or running the test executable with `--filter` / `--reporter`), call `Test::run_self_subprocess(args, timeout_ms)`. It returns a `DeathTestResult` containing `launched`, `timed_out`, `status`, `stdout_text`, `stderr_text`, and `error`.

### 5. Shutdown

Ensure any resources created inside `ScopedTempDir` (such as open `IFile` handles or mounted VFS roots) are released before `ScopedTempDir` leaves scope so directory cleanup succeeds on Windows. Death-test children clean up through OS process termination and do not affect parent test state.

## Examples

### `ScopedTempDir`

```cpp
#include <Luna/Test/Test.hpp>
#include <Luna/Runtime/File.hpp>

using namespace Luna;

LUNA_TEST(Filesystem, WritesInsideTempDir)
{
    Test::ScopedTempDir dir("MyFsTest");
    lurequire_true(dir.valid());

    Test::TestString file_path = dir.child_path("data.txt");
    lurequire_unwrap(file, open_file(file_path.c_str(), FileOpenFlag::write, FileCreationMode::create_always));
    const c8 payload[] = "hello";
    lurequire_ok(file->write(payload, sizeof(payload) - 1));
    file.reset();

    luexpect_ok(get_file_attribute(file_path.c_str()));
} // `dir` is recursively deleted here.
```

### `ScopedMemoryLeakCheck`

```cpp
#include <Luna/Test/Test.hpp>
#include <Luna/Runtime/Memory.hpp>

using namespace Luna;

LUNA_TEST(Memory, TracksScopeAllocationsOnly)
{
    if(!Test::ScopedMemoryLeakCheck::is_profiler_enabled())
    {
        luskip("Memory profiler is disabled in this build.");
    }

    void* pre_existing = memalloc(64);
    lurequire_true(pre_existing != nullptr);
    {
        Test::ScopedMemoryLeakCheck guard(false);
        memfree(pre_existing);
        void* local = memalloc(32);
        lurequire_true(local != nullptr);
        luexpect_eq(guard.snapshot().leaked_allocations, 1u);
        memfree(local);
        luexpect_eq(guard.finish().leaked_allocations, 0u);
    }
}
```

### Death tests and `run_self_subprocess`

```cpp
#include <Luna/Test/Test.hpp>
#include <Luna/Runtime/Assert.hpp>

using namespace Luna;

LUNA_TEST(Contracts, TriggersExpectedAssertion)
{
    luexpect_death(luassert_always(false), "Assertion Failed");
    lurequire_death(lupanic_msg_always("invalid state"), "invalid state");
}

LUNA_TEST(Cli, ListsTestsAsJson)
{
    const c8* args[] = { "--list-json", "--filter", "Contracts.*" };
    Test::DeathTestResult res = Test::run_self_subprocess({ args, sizeof(args) / sizeof(args[0]) });
    lurequire_true(res.launched);
    luexpect_false(res.timed_out);
    luexpect_eq(res.status.exit_code, 0);
    luexpect_true(res.stdout_text.find("Contracts.TriggersExpectedAssertion") != Test::TestString::npos);
}
```
