## Designed functionality

The assertion layer replaces ad-hoc `luassert_always` test macros with structured, non-blocking diagnostics that work without C++ exceptions or `<iostream>`. On failure, assertions capture the source location, expression text, formatted expected and actual values, `ResultCode` metadata, byte-buffer diffs, and any active scoped trace messages, while preserving full C++ RAII cleanup.

## Concepts

- **Non-fatal vs. fatal assertions**:
  - `luexpect_*` macros record a failure (`FailureKind::expect_failed`) and let the test continue so multiple independent issues can be reported in a single run.
  - `lurequire_*` macros record a failure (`FailureKind::require_failed`) and immediately execute `return;` from the current function. Because no `longjmp` or exception is used, all local destructors (such as `Ref`, `String`, `ScopedTempDir`, and `ScopedMemoryLeakCheck`) run normally.
- **Single evaluation**: Comparison and result assertion macros pass expressions through inline helper functions so each argument is evaluated exactly once.
- **Mixed signed/unsigned safety**: Equality and ordering macros (`eq`, `ne`, `lt`, `le`, `gt`, `ge`) compare signed and unsigned integers mathematically without wrap-around bugs or sign-compare warnings (for example, `-1 < 1u` evaluates to `true` and `-1 == 0xFFFFFFFFu` evaluates to `false`).
- **`ResultCode` unwrapping vs. exact status**:
  - `luexpect_err` / `lurequire_err` verify that the result failed and compare `unwrap_errcode(actual)` against the expected code (transparently unwrapping `E_ERROR_OBJECT`).
  - `luexpect_status` / `lurequire_status` compare the exact `ResultCode` without unwrapping, which is useful for informative success codes such as `S_ALREADY_INITIALIZED` or checking `E_ERROR_OBJECT` directly.
- **`ScopedTrace` (`luscoped_trace`)**: Maintains a thread-local intrusive stack of contextual messages attached to any failure recorded on that thread within the scope.
- **Thread-safe failure recording**: `Test::record_failure`, `Test::skip_current_test`, and query helpers synchronize access to the active test context with a `SpinLock`, so worker threads spawned inside a test may safely invoke assertion macros.
- **Unexpected assertion interception**: While tests run normally, the runner disables interactive assertion dialogs (`set_assert_dialog_enabled(false)`) and installs a custom handler that prints the active test name, failure location, message, and symbolized stack backtrace to `stderr`, triggers `debug_break()` when `--break-on-fail` and a debugger are active, and forwards to `default_assert_fail`.
- **`ValueFormatter<T>`**: Extensible formatting trait writing into `Test::TestString` (`SystemAllocator`). Built-in specializations cover `bool`, `c8`, signed and unsigned integers, `f32`, `f64`, `nullptr_t`, `const c8*` / `c8*` / `c8[N]`, generic pointers, enums (formatted as underlying integers), `BasicString<c8, _Alloc>`, `Name`, `Path`, `Guid`, `ResultCode`, `RV`, and `R<T>`. Unsupported types fall back to `<unprintable (N bytes)>`.

## Programming guide

### 1. Boolean, comparison, and floating-point assertions

| Non-fatal | Fatal | Behavior |
| --- | --- | --- |
| `luexpect(_expr)` / `luexpect_true(_expr)` | `lurequire(_expr)` / `lurequire_true(_expr)` | Asserts `_expr` converts to `true`. |
| `luexpect_false(_expr)` | `lurequire_false(_expr)` | Asserts `_expr` converts to `false`. |
| `luexpect_eq(_a, _b)` | `lurequire_eq(_a, _b)` | Asserts equality (supports mixed signed/unsigned ints and `BasicString<c8>` vs `const c8*`). |
| `luexpect_ne(_a, _b)` | `lurequire_ne(_a, _b)` | Asserts inequality. |
| `luexpect_lt(_a, _b)` | `lurequire_lt(_a, _b)` | Asserts `_a < _b`. |
| `luexpect_le(_a, _b)` | `lurequire_le(_a, _b)` | Asserts `_a <= _b`. |
| `luexpect_gt(_a, _b)` | `lurequire_gt(_a, _b)` | Asserts `_a > _b`. |
| `luexpect_ge(_a, _b)` | `lurequire_ge(_a, _b)` | Asserts `_a >= _b`. |
| `luexpect_near(_a, _b, _tol)` | `lurequire_near(_a, _b, _tol)` | Asserts `fabs(_a - _b) <= _tol` (NaN always fails). |

### 2. String and byte-buffer assertions

| Non-fatal | Fatal | Behavior |
| --- | --- | --- |
| `luexpect_streq(_a, _b)` | `lurequire_streq(_a, _b)` | Null-safe C-string equality (`nullptr == nullptr`). |
| `luexpect_strne(_a, _b)` | `lurequire_strne(_a, _b)` | Null-safe C-string inequality. |
| `luexpect_bytes_eq(_a, _an, _b, _bn)` | `lurequire_bytes_eq(_a, _an, _b, _bn)` | Compares buffer sizes and bytes; on mismatch prints sizes, first differing offset, and hex windows. |

### 3. Luna `ResultCode`, `RV`, and `R<T>` assertions

| Non-fatal | Fatal | Behavior |
| --- | --- | --- |
| `luexpect_ok(_expr)` | `lurequire_ok(_expr)` | Asserts `succeeded(_expr)`. |
| `luexpect_failed(_expr)` | `lurequire_failed(_expr)` | Asserts `failed(_expr)`. |
| `luexpect_err(_expr, _code)` | `lurequire_err(_expr, _code)` | Asserts failure with `unwrap_errcode(_expr) == _code`. |
| `luexpect_status(_expr, _code)` | `lurequire_status(_expr, _code)` | Asserts exact `errcode() == _code` without unwrapping. |
| — | `lurequire_unwrap(_var, _expr)` | Evaluates `R<T>`, returns on failure, otherwise declares `auto _var = move(_res.get())`. |

When Luna Runtime is initialized, `Test::format_result_code` prints category name, result name, hex value, and `explain()` text (including the unwrapped code and thread error message for `E_ERROR_OBJECT`). Outside Runtime lifetime, it falls back to raw `(domain, category, value, hex)`.

### 4. Control flow, tracing, and helper subroutines

- `luadd_failure(_msg)`: Records a non-fatal failure with a custom message.
- `lufail(_msg)`: Records a fatal failure and returns immediately.
- `luskip(_reason)`: Marks the current test as skipped and returns immediately (ignored if a failure was already recorded).
- `luscoped_trace(_msg)`: Attaches `_msg` (accepts `const c8*`, `TestString`, or `Luna::String`) to failures recorded within the current lexical scope on the current thread.
- `lurequire_no_fatal_failure(_stmt)`: Runs `_stmt` (such as a helper function containing `lurequire_*` assertions) and returns from the caller if `_stmt` recorded any new failure.

### 5. Specialize `ValueFormatter<T>`

To print custom types clearly in failure messages, specialize `Luna::Test::ValueFormatter<MyType>` and implement `static void format(const MyType& value, TestString& out)` using `Test::append_formatted` and `Test::append_escaped_string`.

## Examples

### Result assertions and scoped tracing

```cpp
#include <Luna/Test/Test.hpp>
#include <Luna/Runtime/Error.hpp>

using namespace Luna;

static R<i32> parse_positive(i32 value)
{
    if(value <= 0) return set_error(E_BAD_ARGUMENTS, "expected positive integer");
    return value;
}

LUNA_TEST(Parsing, ValidatesInput)
{
    lurequire_unwrap(ok_value, parse_positive(7));
    luexpect_eq(ok_value, 7);

    luexpect_err(parse_positive(-3), E_BAD_ARGUMENTS);
    luexpect_status(RV(S_ALREADY_INITIALIZED), S_ALREADY_INITIALIZED);

    for(i32 i = 1; i <= 3; ++i)
    {
        Test::TestString trace;
        Test::append_formatted(trace, "iteration=%d", (int)i);
        luscoped_trace(trace);
        luexpect_ok(parse_positive(i));
    }
}
```

### Custom `ValueFormatter<T>` specialization

```cpp
#include <Luna/Test/Test.hpp>

struct Vec2i
{
    Luna::i32 x = 0;
    Luna::i32 y = 0;
    bool operator==(const Vec2i& rhs) const { return x == rhs.x && y == rhs.y; }
};

namespace Luna
{
    namespace Test
    {
        template <>
        struct ValueFormatter<Vec2i>
        {
            static void format(const Vec2i& v, TestString& out)
            {
                append_formatted(out, "Vec2i(%d, %d)", (int)v.x, (int)v.y);
            }
        };
    }
}
```
