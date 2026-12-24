## Designed functionality

The `Test` module provides a self-hosted unit and integration testing framework for LunaSDK. It replaces ad-hoc test macros, handwritten test runners, and blocking debug assertion dialogs with a uniform API for test registration, exception-free assertions, fixture and Runtime lifecycle management, temporary directories, memory leak detection, death testing, and structured reporting.

The framework is designed specifically for LunaSDK's constraints:

- Does not use C++ exceptions (`try` / `throw` / `catch`) or RTTI (`dynamic_cast` / `typeid`).
- Works cleanly before `Luna::init()` and after `Luna::close()`.
- Integrates natively with `ResultCode`, `R<T>`, `RV`, `String`, `Name`, `Path`, `Guid`, `Module`, and `Profiler`.
- Depends only on `Runtime` and is not registered as a `Luna::Module`.
- Pairs with the `lunabuild test` command to build and run multiple test executables with merged JUnit XML reporting.

## Concepts

- **Test target**: An executable target declared with `Category = BuildTargetCategory.Tests` and `Kind = BuildTargetKind.Executable` that depends on `Runtime` and `Test`. Target-level metadata such as `Tags(...)` lets `lunabuild test` select or exclude entire test binaries.
- **`SystemAllocator` isolation**: All internal test framework containers (`TestString`, `TestVector<T>`), failure records, leak tracker entries, formatter buffers, and reporter buffers allocate from the C runtime heap (`malloc` / `free`) rather than `Luna::memalloc`, and timing uses OS monotonic timers (`QueryPerformanceCounter`, `mach_absolute_time`, `clock_gettime(CLOCK_MONOTONIC)`). Framework overhead therefore works outside Runtime lifetime and never triggers false positives during memory leak checks.
- **Intrusive static registration**: Tests and global environments register themselves into intrusive linked lists before `main` without performing heap allocations, and are sorted deterministically by `(suite, name, file, line)` before execution.
- **Entry points**: Console test executables include `<Luna/Test/Main.hpp>` (`LUNA_TEST_MAIN()` / `LUNA_TEST_MAIN_WITH_CONFIG(...)`). Window-dependent test executables include `<Luna/Test/WindowMain.hpp>` (`LUNA_WINDOW_TEST_MAIN()` / `LUNA_WINDOW_TEST_MAIN_WITH_CONFIG(...)`), which enables console entry mode on Windows (`LUNA_WINDOW_CONSOLE_MAIN`) so standard output and exit codes work reliably in automation.

## Programming guide

### 1. Define a test target

Create a `*.Target.cs` file inside your test directory, set `Category = BuildTargetCategory.Tests` and `Kind = BuildTargetKind.Executable`, optionally add target-level tags with `Tags(...)`, and depend on `Runtime` and `Test`.

The `Test` module builds as a shared library in `--shared` mode and as a static library in `--static` mode automatically.

### 2. Add a test entry point

Add a `Main.cpp` file using `<Luna/Test/Main.hpp>` for console tests or `<Luna/Test/WindowMain.hpp>` for tests that depend on `Window`:

- Call `LUNA_TEST_MAIN()` when your tests only need `Runtime`.
- Call `LUNA_TEST_MAIN_WITH_CONFIG(config)` (or `LUNA_WINDOW_TEST_MAIN_WITH_CONFIG(config)`) to supply `Test::RunConfig` with `modules`, `suite_name`, `default_runtime_policy`, `check_memory_leaks`, or lifecycle hooks.

### 3. Write tests

Include `<Luna/Test/Test.hpp>` in each test source file. It re-exports `TestConfig.hpp`, `Formatter.hpp`, `Assertion.hpp`, `Registry.hpp`, `TempDir.hpp`, `MemoryLeak.hpp`, `DeathTest.hpp`, and `Runner.hpp`.

- Define standalone cases with `LUNA_TEST` / `LUNA_TEST_EX` and fixture-based cases with `LUNA_TEST_F` / `LUNA_TEST_F_EX`.
- Verify conditions with non-fatal `luexpect_*` macros or RAII-safe fatal `lurequire_*` macros.
- Use `Test::ScopedTempDir`, `Test::ScopedMemoryLeakCheck`, and `luexpect_death` / `lurequire_death` when testing filesystem state, allocations, or fatal assertions.

### 4. Build, run, and shut down

Use `lunabuild test` to build selected test executables in a single build graph and run them with filtering, timeouts, concurrency, and optional JUnit XML output. During execution, the runner installs a non-interactive assertion handler (disabling modal dialogs and printing backtraces on unexpected assertions), manages `Luna::init()` / `Luna::close()` and configured modules, tears down global `TestEnvironment` instances and Runtime cleanly, writes reports, and returns exit code `0` (all passed or no tests matched), `1` (test or environment failure), or `2` (invalid CLI arguments or report write error).

## Examples

### `Tests/MyModuleTest/MyModuleTest.Target.cs`

```csharp
namespace LunaBuild.Core.Targets;

public sealed class MyModuleTestTargetRules : TargetRules
{
    public MyModuleTestTargetRules()
        : base(
            name: "MyModuleTest",
            targetDirectory: "Tests/MyModuleTest",
            rulesPath: "Tests/MyModuleTest/MyModuleTest.Target.cs")
    {
        SupportedPlatforms(BuildPlatform.Windows, BuildPlatform.MacOS, BuildPlatform.Linux);
        Category = BuildTargetCategory.Tests;
        Kind = BuildTargetKind.Executable;
        Tags("unit");
        Sources("Source/*.cpp");
        DependsOn("Runtime", "Test");
    }
}
```

### `Tests/MyModuleTest/Source/Main.cpp`

```cpp
#include <Luna/Test/Main.hpp>

LUNA_TEST_MAIN()
```

### `Tests/MyModuleTest/Source/BasicTest.cpp`

```cpp
#include <Luna/Test/Test.hpp>
#include <Luna/Runtime/String.hpp>

using namespace Luna;

LUNA_TEST(MySuite, BasicChecks)
{
    i32 sum = 2 + 2;
    luexpect_eq(sum, 4);

    String greeting("LunaSDK");
    luexpect_eq(greeting, "LunaSDK");
}
```

### Build and run

```powershell
dotnet run --project LunaBuild.csproj -- test --target MyModuleTest
dotnet run --project LunaBuild.csproj -- test --target MyModuleTest --mode Debug --shared --memory-profiler -- --check-leaks
```
