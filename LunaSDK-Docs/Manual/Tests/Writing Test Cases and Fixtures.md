## Designed functionality

Test registration, fixtures, global environments, and Runtime lifecycle orchestration allow test authors to write isolated, deterministic test cases without maintaining manual call lists or duplicating `Luna::init()` / `Luna::close()` boilerplate. Tests that need to exercise SDK initialization and shutdown directly can opt into manual Runtime control while coexisting in the same executable as standard tests.

## Concepts

- **`TestCaseNode` and deterministic ordering**: Every test macro declares a static `TestCaseNode` and a static `TestRegistrar` that links the node into a process-global intrusive list without heap allocation. Before running or listing tests, the runner sorts nodes by `(suite, name, file, line)`.
- **`TestOptions`**: Per-test metadata passed to `LUNA_TEST_EX` and `LUNA_TEST_F_EX`:
  - `tags` (`const c8*`, default `nullptr`): Comma-separated case-level tags (for example, `"unit,fixture"`).
  - `runtime_policy` (`RuntimePolicy`, default `RuntimePolicy::auto_init`): Controls whether the runner initializes or closes Luna Runtime before entering the test.
  - `check_memory_leaks` (`bool`, default `true`): Controls whether per-test memory leak checking runs for this case when leak checking is enabled globally.
  - `disabled` (`bool`, default `false`): Excludes the test from normal runs unless `--run-disabled` is specified.
- **`TestFixture`**: Base class for reusable per-test setup and cleanup. Each `LUNA_TEST_F` / `LUNA_TEST_F_EX` invocation constructs a fresh derived fixture instance, calls `set_up()`, runs the test body only if `set_up()` did not fail or skip, always calls `tear_down()`, and destroys the fixture.
- **`TestEnvironment`**: Base class for process-level setup and teardown shared across `auto_init` tests. Environments register statically with `LUNA_TEST_ENVIRONMENT(EnvClass)` or dynamically via `Test::add_environment(env)`. `set_up()` runs once after Luna Runtime and configured modules initialize; `tear_down()` runs in reverse order before `Luna::close()`.
- **`RuntimePolicy`**:
  - `RuntimePolicy::auto_init`: Ensures Luna Runtime, `RunConfig::modules`, lifecycle hooks, and all registered `TestEnvironment` instances are initialized before the test runs.
  - `RuntimePolicy::manual`: Ensures any active `TestEnvironment` instances and Luna Runtime are closed before the test runs so the test controls `Luna::init()` / `Luna::close()` directly.
- **`RunConfig`**: Passed to `Test::run_tests`, `LUNA_TEST_MAIN_WITH_CONFIG`, or `LUNA_WINDOW_TEST_MAIN_WITH_CONFIG`:
  - `suite_name` (`const c8*`): Logical suite name used in reports (defaults to the executable stem).
  - `default_runtime_policy` (`RuntimePolicy`): Default policy when a test uses `auto_init`. Setting this to `RuntimePolicy::manual` makes all tests manual by default.
  - `check_memory_leaks` (`bool`): Enables memory leak checking by default (equivalent to passing `--check-leaks`).
  - `modules` (`Span<Module* const>`): Modules added via `add_module` and initialized via `init_modules()` for `auto_init` tests.
  - `before_module_init` (`void (*)()`): Optional callback invoked after `Luna::init()` and `add_module`, immediately before `init_modules()` (useful for configuring `Window::set_startup_params` or registering reflection metadata).
  - `after_runtime_init` (`void (*)()`): Optional callback invoked after modules finish initializing.
  - `before_runtime_close` (`void (*)()`): Optional callback invoked immediately before `Luna::close()`.

## Programming guide

### 1. Define plain tests

Include `<Luna/Test/Test.hpp>` and use `LUNA_TEST(SuiteName, CaseName)` for standard tests or `LUNA_TEST_EX(SuiteName, CaseName, { ... })` to specify `TestOptions`. The test's full name used by `--filter` and reports is `SuiteName.CaseName`.

### 2. Define fixture-based tests

Derive a class from `Luna::Test::TestFixture`, override `set_up()` and `tear_down()`, and register cases with `LUNA_TEST_F(FixtureClass, CaseName)` or `LUNA_TEST_F_EX(FixtureClass, CaseName, { ... })`.

- The test's suite name equals `FixtureClass`.
- Member fields and methods of `FixtureClass` are accessible directly inside the test body.
- `tear_down()` always runs even if a fatal `lurequire_*` assertion returns early from the test body.

### 3. Register global test environments

Derive a class from `Luna::Test::TestEnvironment`, optionally override `get_name()`, `set_up()`, and `tear_down()`, and register it with `LUNA_TEST_ENVIRONMENT(EnvClass)`. Assertions inside `set_up()` are recorded on the environment; if `set_up()` fails, the runner tears down already-started environments and exits with code `1`.

### 4. Configure modules and hooks

For test executables that depend on engine modules (such as `VFS`, `Window`, or `Asset`), populate a `Test::RunConfig` and pass it to `LUNA_TEST_MAIN_WITH_CONFIG(config)` or `LUNA_WINDOW_TEST_MAIN_WITH_CONFIG(config)`.

If you need custom CLI argument dispatch before entering the framework (for example, to support an external interoperability helper mode), write a normal `main(int argc, const char* argv[])` and call `Luna::Test::run_tests(argc, argv, config)` when no custom mode applies.

### 5. Control Runtime lifecycle manually

Use `RuntimePolicy::manual` for tests that verify repeated `Luna::init()` / `Luna::close()` cycles, pre-init configuration, or module registration behavior. The runner automatically shuts down the active Runtime session before entering a `manual` test and re-initializes it for subsequent `auto_init` tests. Always call `Luna::close()` before returning from a `manual` test; if a `manual` test returns while Runtime is still initialized, the runner records an `unexpected_error` failure and closes Runtime automatically.

### 6. Clean shutdown

After the final test (or on `--fail-fast` / environment setup failure), the runner calls `TestEnvironment::tear_down()` in reverse registration order, invokes `RunConfig::before_runtime_close`, and closes Runtime via `Luna::close()` before formatting and flushing final reports.

## Examples

### Plain test, fixture, options, and global environment

```cpp
#include <Luna/Test/Test.hpp>
#include <Luna/Runtime/Runtime.hpp>

using namespace Luna;

namespace
{
    class GlobalEnv : public Test::TestEnvironment
    {
    public:
        const c8* get_name() const override { return "GlobalEnv"; }
        void set_up() override
        {
            luexpect_true(Luna::is_initialized());
        }
        void tear_down() override {}
    };

    LUNA_TEST_ENVIRONMENT(GlobalEnv);

    class CounterFixture : public Test::TestFixture
    {
    public:
        i32 counter = 0;

        void set_up() override
        {
            counter = 10;
        }

        void tear_down() override
        {
            counter = 0;
        }
    };
}

LUNA_TEST_F(CounterFixture, IncrementsFromInitialValue)
{
    counter += 5;
    luexpect_eq(counter, 15);
}

LUNA_TEST_F_EX(CounterFixture, TaggedFixtureCase, { .tags = "unit,fixture" })
{
    luexpect_eq(counter, 10);
}

LUNA_TEST_EX(Lifecycle, ManualInitClose, { .tags = "lifecycle", .runtime_policy = ::Luna::Test::RuntimePolicy::manual })
{
    luexpect_false(Luna::is_initialized());
    lurequire_ok(Luna::init());
    luexpect_true(Luna::is_initialized());
    Luna::close();
    luexpect_false(Luna::is_initialized());
}
```

### Window test entry point with module configuration

```cpp
#include <Luna/Test/WindowMain.hpp>
#include <Luna/VFS/VFS.hpp>
#include <Luna/Window/Application.hpp>
#include <Luna/Window/Window.hpp>

namespace
{
    Luna::Module* const g_modules[] = {
        Luna::module_window(),
        Luna::module_vfs(),
    };

    void configure_window()
    {
        Luna::Window::StartupParams params;
        params.name = "MyWindowTest";
        params.identifier = "com.example.mywindowtest";
        Luna::Window::set_startup_params(params);
    }

    Luna::Test::RunConfig make_run_config()
    {
        Luna::Test::RunConfig config;
        config.suite_name = "MyWindowTest";
        config.modules = { g_modules, sizeof(g_modules) / sizeof(g_modules[0]) };
        config.before_module_init = &configure_window;
        return config;
    }
}

LUNA_WINDOW_TEST_MAIN_WITH_CONFIG(make_run_config())
```
