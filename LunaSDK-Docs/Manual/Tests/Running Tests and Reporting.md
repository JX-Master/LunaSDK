## Designed functionality

Test executables built with the `Test` module expose a uniform command-line interface for discovery, filtering, repetition, deterministic shuffling, leak checking, and structured reporting. At the workspace level, `lunabuild test` selects matching test targets, compiles them in a single build graph, runs them concurrently with timeout and crash detection, and merges their reports into one JUnit XML file for CI.

## Concepts

- **Wildcard `--filter` syntax**: Matches against `Suite.Case`.
  - `*` matches any sequence of characters; `?` matches a single character.
  - Multiple patterns separated by `,` or `:` are OR'd together.
  - Patterns after `-` act as exclusions (for example, `Math.*:-Math.Slow*`).
  - If only negative patterns are provided (for example, `-*Slow*`), all non-matching tests are selected.
- **Two levels of tags**:
  - **Target tags** (`TargetRules.Tags(...)` in `*.Target.cs`): Used by `lunabuild test --tag` / `--exclude-tag` to choose which test executables to build and launch.
  - **Case tags** (`TestOptions::tags` in `LUNA_TEST_EX` / `LUNA_TEST_F_EX`): Used by the executable's own `--tag` / `--exclude-tag` flags to filter tests inside a binary.
  - Both tag filters match case-insensitively. A target or case matches `--tag` if it carries *any* listed tag, and is excluded if it carries *any* tag listed in `--exclude-tag`.
- **Deterministic shuffling**: `--shuffle` uses a SplitMix64 PRNG seeded by `--seed <u64>` (or the OS monotonic timer if omitted). The chosen seed is printed in text reports and recorded in JSON reports so any failing ordering can be reproduced.
- **Exit codes**:
  - Test executable: `0` when all executed tests pass (including when filters match 0 tests); `1` when any test or `TestEnvironment::set_up()` fails; `2` on invalid CLI arguments or report file write error.
  - `lunabuild test`: `0` when all executed targets pass (or 0 targets match); `1` when any target fails, crashes, or times out.
- **Color policy**: `--color auto` checks the `NO_COLOR` environment variable, checks `is_standard_stream_tty(StandardStream::output)`, and enables virtual terminal processing via `enable_standard_stream_virtual_terminal` only when stdout is an interactive TTY.
- **Merged JUnit XML**: When `--junit <path>` (or `--output <path>`) is passed to `lunabuild test`, each target runs with `--reporter junit --report-file <temp.xml>`. Existing XML suites are imported and merged; legacy executables that do not emit XML receive a synthesized `<testsuite>` based on exit code and timeout status. If a target exits non-zero or times out after writing an XML file with zero failures/errors, `lunabuild test` appends a synthetic error `<testcase>` so crashes and timeouts are never masked.

## Programming guide

### 1. Test executable CLI flags

| Option | Description |
| --- | --- |
| `--help`, `-h` | Print usage and exit `0`. |
| `--list` | List matching tests in plain text without running them. |
| `--list-json` | List matching tests as JSON without running them. |
| `--filter <pattern>` | Filter tests by wildcard pattern against `Suite.Case`. |
| `--tag <tags>` | Include tests matching any comma-separated tag (repeatable). |
| `--exclude-tag <tags>` | Exclude tests matching any comma-separated tag (repeatable). |
| `--run-disabled` | Include tests registered with `disabled = true`. |
| `--repeat <N>` | Repeat selected tests `N` times (`N >= 1`, default `1`). |
| `--shuffle` | Shuffle execution order before each run. |
| `--seed <u64>` | Seed used when `--shuffle` is enabled. |
| `--fail-fast` | Stop launching remaining tests after the first failure. |
| `--break-on-fail` | Call `Luna::debug_break()` when a failure or assert occurs and a debugger is attached. |
| `--check-leaks` | Enable per-test Luna heap leak checking (requires `--memory-profiler` build). |
| `--color <auto\|always\|never>` | ANSI color mode for text output (default `auto`). |
| `--reporter <text\|json\|junit>` | Report format (default `text`). |
| `--report-file <path>` | Write the report to `<path>`, creating missing parent directories. When paired with `json` or `junit`, human-readable text output is still printed to `stdout`. |

### 2. `lunabuild test` CLI flags

```text
lunabuild test [target...] [options] -- [test executable arguments]
```

Without explicit targets, `lunabuild test` selects all host-project targets with `Category = BuildTargetCategory.Tests` and `Kind = BuildTargetKind.Executable`. Build options such as `--mode`, `--platform`, `--arch`, `--shared`, `--static`, `--force`, and project properties (for example, `--memory-profiler`) work the same as with `lunabuild build`.

| Option | Description |
| --- | --- |
| `--target <name>` | Select specific targets (repeatable, comma-separated, or positional before `--`). |
| `--tag <tags>` | Include test targets matching any target-level tag (repeatable or comma-separated). |
| `--exclude-tag <tags>` | Exclude test targets matching any target-level tag (repeatable or comma-separated). |
| `--filter <pattern>` | Forward `--filter <pattern>` to every executed test binary. |
| `--jobs`, `-j <N>` | Maximum test executables to run concurrently (`N >= 1`, default `1`). |
| `--timeout <sec>` | Per-target timeout in seconds (`0` disables timeout, default `120`). |
| `--list` | List matching test targets without building or running. |
| `--no-build` | Run existing test binaries without invoking the build. |
| `--fail-fast` | Stop launching remaining test targets after the first failure. |
| `--junit <path>` | Write merged JUnit XML report to `<path>` (`--output <path>` is also accepted). |
| `--verbose` | Print captured `stdout` / `stderr` even for passing targets. |

### 3. Interpret target statuses

- `[PASS]`: Process exited with code `0` before the timeout.
- `[FAIL (exit N)]`: Process exited with a non-zero code (for example, `1` for test failures).
- `[CRASH (...)]`: Process terminated via a crash status (Windows NTSTATUS codes / abort exit `3`, or POSIX signal exit codes `129..192`).
- `[TIMEOUT]`: Process exceeded `--timeout` and was terminated along with its process tree.

Captured `stdout` and `stderr` are printed automatically for failed, crashed, or timed-out targets, and for passing targets when `--verbose` is set.

## Examples

### Build and run a single test target with leak checking

```powershell
dotnet run --project LunaBuild.csproj -- test --target TestSelfTest --mode Debug --shared --memory-profiler -- --check-leaks
```

### Filter targets by tag, run in parallel, and export JUnit XML

```powershell
dotnet run --project LunaBuild.csproj -- test --tag unit --exclude-tag gpu --jobs 4 --timeout 60 --junit build/LunaBuild/test-report.xml
```

### List matching targets without building

```powershell
dotnet run --project LunaBuild.csproj -- test --list --tag test-framework
```

### Re-run a specific case repeatedly with a fixed shuffle seed

```powershell
dotnet run --project LunaBuild.csproj -- test TestSelfTest --no-build --filter "Assertions.*" -- --repeat 5 --shuffle --seed 12345 --reporter json --report-file build/LunaBuild/assertions.json
```

### Run a test binary directly

```powershell
./build/LunaBuild/Windows/x64/Debug/bin/TestSelfTest.exe --list-json
./build/LunaBuild/Windows/x64/Debug/bin/TestSelfTest.exe --filter "Death.*" --color never
```
