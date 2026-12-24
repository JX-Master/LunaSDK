/*!
* This file is a portion of LunaSDK.
* For conditions of distribution and use, see the disclaimer
* and license in LICENSE.txt
*
* @file Assertion.hpp
* @author JXMaster
* @date 2026/12/24
*/
#pragma once
#include "Formatter.hpp"
#include <cmath>
#include <cstring>

namespace Luna
{
    namespace Test
    {
        //! @addtogroup Test
        //! @{

        //! Classifies a recorded test failure.
        enum class FailureKind : u8
        {
            expect_failed = 0,
            require_failed = 1,
            assert_failed = 2,
            memory_leak = 3,
            unexpected_error = 4,
        };

        //! Records a failure on the currently executing test. Thread-safe.
        LUNA_TEST_API void record_failure(
            FailureKind kind,
            const c8* file,
            u32 line,
            const c8* expression,
            const c8* message = nullptr,
            const c8* expected = nullptr,
            const c8* actual = nullptr);

        //! Marks the currently executing test as skipped. Thread-safe.
        LUNA_TEST_API void skip_current_test(const c8* file, u32 line, const c8* reason = nullptr);

        //! Queries whether the currently executing test has recorded at least one failure.
        LUNA_TEST_API bool is_current_test_failed();

        //! Queries whether the currently executing test has been marked as skipped.
        LUNA_TEST_API bool is_current_test_skipped();

        //! Returns the total number of failures recorded for the currently executing test.
        LUNA_TEST_API u32 get_current_test_failure_count();

        //! Triggers @ref Luna::debug_break if `--break-on-fail` is enabled and a debugger is attached.
        LUNA_TEST_API void break_if_requested();

        //! Intrusive node describing an active @ref ScopedTrace message on the current thread.
        struct ScopedTraceNode
        {
            const c8* file = nullptr;
            u32 line = 0;
            const c8* message = nullptr;
            ScopedTraceNode* prev = nullptr;
        };

        //! Pushes a trace node onto the current thread's scoped trace stack.
        LUNA_TEST_API void push_scoped_trace(ScopedTraceNode* node);

        //! Pops a trace node from the current thread's scoped trace stack.
        LUNA_TEST_API void pop_scoped_trace(ScopedTraceNode* node);

        //! Attaches a contextual message to any assertion failure recorded on the current thread within this scope.
        class ScopedTrace
        {
            TestString m_message;
            ScopedTraceNode m_node;

        public:
            ScopedTrace(const c8* file, u32 line, const c8* message)
            {
                m_message = message ? message : "";
                m_node.file = file;
                m_node.line = line;
                m_node.message = m_message.c_str();
                m_node.prev = nullptr;
                push_scoped_trace(&m_node);
            }

            ScopedTrace(const c8* file, u32 line, const TestString& message)
            {
                m_message = message;
                m_node.file = file;
                m_node.line = line;
                m_node.message = m_message.c_str();
                m_node.prev = nullptr;
                push_scoped_trace(&m_node);
            }

            template <typename _Alloc>
            ScopedTrace(const c8* file, u32 line, const BasicString<c8, _Alloc>& message)
            {
                m_message.assign(message.data(), message.size());
                m_node.file = file;
                m_node.line = line;
                m_node.message = m_message.c_str();
                m_node.prev = nullptr;
                push_scoped_trace(&m_node);
            }

            ScopedTrace(const ScopedTrace&) = delete;
            ScopedTrace(ScopedTrace&&) = delete;
            ScopedTrace& operator=(const ScopedTrace&) = delete;
            ScopedTrace& operator=(ScopedTrace&&) = delete;

            ~ScopedTrace()
            {
                pop_scoped_trace(&m_node);
            }
        };

        namespace Impl
        {
            template <typename _Ty>
            inline constexpr bool is_non_bool_char_integral_v =
                is_integral_v<_Ty> &&
                !is_same_v<remove_cv_t<_Ty>, bool>;

            template <typename _Lhs, typename _Rhs>
            inline constexpr bool both_integral_v =
                is_non_bool_char_integral_v<_Lhs> && is_non_bool_char_integral_v<_Rhs>;

            template <typename _Lhs, typename _Rhs>
            inline constexpr bool mixed_signed_integral_v =
                both_integral_v<_Lhs, _Rhs> && (is_signed_v<_Lhs> != is_signed_v<_Rhs>);

            template <typename _Lhs, typename _Rhs>
            inline bool cmp_eq(const _Lhs& lhs, const _Rhs& rhs)
            {
                if constexpr(mixed_signed_integral_v<_Lhs, _Rhs>)
                {
                    if constexpr(is_signed_v<_Lhs>)
                    {
                        if(lhs < 0) return false;
                        return static_cast<unsigned long long>(lhs) == static_cast<unsigned long long>(rhs);
                    }
                    else
                    {
                        if(rhs < 0) return false;
                        return static_cast<unsigned long long>(lhs) == static_cast<unsigned long long>(rhs);
                    }
                }
                else
                {
                    return lhs == rhs;
                }
            }

            template <typename _A1, typename _A2>
            inline bool cmp_eq(const BasicString<c8, _A1>& lhs, const BasicString<c8, _A2>& rhs)
            {
                return lhs.size() == rhs.size() && (lhs.size() == 0 || std::memcmp(lhs.data(), rhs.data(), lhs.size()) == 0);
            }

            template <typename _Alloc>
            inline bool cmp_eq(const BasicString<c8, _Alloc>& lhs, const c8* rhs)
            {
                if(!rhs) return false;
                return std::strlen(rhs) == lhs.size() && (lhs.size() == 0 || std::memcmp(lhs.data(), rhs, lhs.size()) == 0);
            }

            template <typename _Alloc>
            inline bool cmp_eq(const c8* lhs, const BasicString<c8, _Alloc>& rhs)
            {
                return cmp_eq(rhs, lhs);
            }

            template <typename _Lhs, typename _Rhs>
            inline bool cmp_ne(const _Lhs& lhs, const _Rhs& rhs)
            {
                return !cmp_eq(lhs, rhs);
            }

            template <typename _Lhs, typename _Rhs>
            inline bool cmp_lt(const _Lhs& lhs, const _Rhs& rhs)
            {
                if constexpr(mixed_signed_integral_v<_Lhs, _Rhs>)
                {
                    if constexpr(is_signed_v<_Lhs>)
                    {
                        if(lhs < 0) return true;
                        return static_cast<unsigned long long>(lhs) < static_cast<unsigned long long>(rhs);
                    }
                    else
                    {
                        if(rhs < 0) return false;
                        return static_cast<unsigned long long>(lhs) < static_cast<unsigned long long>(rhs);
                    }
                }
                else
                {
                    return lhs < rhs;
                }
            }

            template <typename _Lhs, typename _Rhs>
            inline bool cmp_le(const _Lhs& lhs, const _Rhs& rhs)
            {
                return cmp_lt(lhs, rhs) || cmp_eq(lhs, rhs);
            }

            template <typename _Lhs, typename _Rhs>
            inline bool cmp_gt(const _Lhs& lhs, const _Rhs& rhs)
            {
                return cmp_lt(rhs, lhs);
            }

            template <typename _Lhs, typename _Rhs>
            inline bool cmp_ge(const _Lhs& lhs, const _Rhs& rhs)
            {
                return !cmp_lt(lhs, rhs);
            }

            inline bool check_bool(FailureKind kind, const c8* file, u32 line, const c8* expr, bool actual, bool expected)
            {
                if(actual == expected) return true;
                record_failure(kind, file, line, expr, nullptr, expected ? "true" : "false", actual ? "true" : "false");
                return false;
            }

            template <typename _Actual, typename _Expected>
            inline bool check_eq(FailureKind kind, const c8* file, u32 line, const c8* expr, const _Actual& actual, const _Expected& expected)
            {
                if(cmp_eq(actual, expected)) return true;
                TestString exp_str = format_value(expected);
                TestString act_str = format_value(actual);
                record_failure(kind, file, line, expr, nullptr, exp_str.c_str(), act_str.c_str());
                return false;
            }

            template <typename _Actual, typename _Expected>
            inline bool check_ne(FailureKind kind, const c8* file, u32 line, const c8* expr, const _Actual& actual, const _Expected& expected)
            {
                if(cmp_ne(actual, expected)) return true;
                TestString exp_str;
                exp_str.append("!= ");
                exp_str.append(format_value(expected));
                TestString act_str = format_value(actual);
                record_failure(kind, file, line, expr, nullptr, exp_str.c_str(), act_str.c_str());
                return false;
            }

            template <typename _Lhs, typename _Rhs>
            inline bool check_lt(FailureKind kind, const c8* file, u32 line, const c8* expr, const _Lhs& lhs, const _Rhs& rhs)
            {
                if(cmp_lt(lhs, rhs)) return true;
                TestString exp_str;
                exp_str.append("< ");
                exp_str.append(format_value(rhs));
                TestString act_str = format_value(lhs);
                record_failure(kind, file, line, expr, nullptr, exp_str.c_str(), act_str.c_str());
                return false;
            }

            template <typename _Lhs, typename _Rhs>
            inline bool check_le(FailureKind kind, const c8* file, u32 line, const c8* expr, const _Lhs& lhs, const _Rhs& rhs)
            {
                if(cmp_le(lhs, rhs)) return true;
                TestString exp_str;
                exp_str.append("<= ");
                exp_str.append(format_value(rhs));
                TestString act_str = format_value(lhs);
                record_failure(kind, file, line, expr, nullptr, exp_str.c_str(), act_str.c_str());
                return false;
            }

            template <typename _Lhs, typename _Rhs>
            inline bool check_gt(FailureKind kind, const c8* file, u32 line, const c8* expr, const _Lhs& lhs, const _Rhs& rhs)
            {
                if(cmp_gt(lhs, rhs)) return true;
                TestString exp_str;
                exp_str.append("> ");
                exp_str.append(format_value(rhs));
                TestString act_str = format_value(lhs);
                record_failure(kind, file, line, expr, nullptr, exp_str.c_str(), act_str.c_str());
                return false;
            }

            template <typename _Lhs, typename _Rhs>
            inline bool check_ge(FailureKind kind, const c8* file, u32 line, const c8* expr, const _Lhs& lhs, const _Rhs& rhs)
            {
                if(cmp_ge(lhs, rhs)) return true;
                TestString exp_str;
                exp_str.append(">= ");
                exp_str.append(format_value(rhs));
                TestString act_str = format_value(lhs);
                record_failure(kind, file, line, expr, nullptr, exp_str.c_str(), act_str.c_str());
                return false;
            }

            inline bool check_near(FailureKind kind, const c8* file, u32 line, const c8* expr, f64 actual, f64 expected, f64 abs_error)
            {
                f64 diff = std::fabs(actual - expected);
                if(diff <= abs_error) return true;
                TestString exp_str;
                append_formatted(exp_str, "%.17g (tol %.17g)", expected, abs_error);
                TestString act_str;
                append_formatted(act_str, "%.17g (diff %.17g)", actual, diff);
                record_failure(kind, file, line, expr, nullptr, exp_str.c_str(), act_str.c_str());
                return false;
            }

            inline bool check_streq(FailureKind kind, const c8* file, u32 line, const c8* expr, const c8* actual, const c8* expected)
            {
                bool equal = (actual == expected) || (actual && expected && std::strcmp(actual, expected) == 0);
                if(equal) return true;
                TestString exp_str = format_value(expected);
                TestString act_str = format_value(actual);
                record_failure(kind, file, line, expr, nullptr, exp_str.c_str(), act_str.c_str());
                return false;
            }

            inline bool check_strne(FailureKind kind, const c8* file, u32 line, const c8* expr, const c8* actual, const c8* expected)
            {
                bool equal = (actual == expected) || (actual && expected && std::strcmp(actual, expected) == 0);
                if(!equal) return true;
                TestString exp_str;
                exp_str.append("!= ");
                exp_str.append(format_value(expected));
                TestString act_str = format_value(actual);
                record_failure(kind, file, line, expr, nullptr, exp_str.c_str(), act_str.c_str());
                return false;
            }

            inline bool check_bytes_eq(
                FailureKind kind,
                const c8* file,
                u32 line,
                const c8* expr,
                const void* actual,
                usize actual_size,
                const void* expected,
                usize expected_size)
            {
                bool equal = (actual_size == expected_size) &&
                    (actual_size == 0 || (actual && expected && std::memcmp(actual, expected, actual_size) == 0));
                if(equal) return true;
                TestString diff = format_bytes_diff(actual, actual_size, expected, expected_size);
                record_failure(kind, file, line, expr, diff.c_str(), nullptr, nullptr);
                return false;
            }

            inline bool check_ok(FailureKind kind, const c8* file, u32 line, const c8* expr, ResultCode code)
            {
                if(succeeded(code)) return true;
                TestString act_str;
                format_result_code(code, act_str);
                record_failure(kind, file, line, expr, nullptr, "succeeded ResultCode", act_str.c_str());
                return false;
            }

            inline bool check_ok(FailureKind kind, const c8* file, u32 line, const c8* expr, const RV& result)
            {
                return check_ok(kind, file, line, expr, result.errcode());
            }

            template <typename _Ty>
            inline bool check_ok(FailureKind kind, const c8* file, u32 line, const c8* expr, const R<_Ty>& result)
            {
                return check_ok(kind, file, line, expr, result.errcode());
            }

            inline bool check_failed(FailureKind kind, const c8* file, u32 line, const c8* expr, ResultCode code)
            {
                if(failed(code)) return true;
                TestString act_str;
                format_result_code(code, act_str);
                record_failure(kind, file, line, expr, nullptr, "failed ResultCode", act_str.c_str());
                return false;
            }

            inline bool check_failed(FailureKind kind, const c8* file, u32 line, const c8* expr, const RV& result)
            {
                return check_failed(kind, file, line, expr, result.errcode());
            }

            template <typename _Ty>
            inline bool check_failed(FailureKind kind, const c8* file, u32 line, const c8* expr, const R<_Ty>& result)
            {
                return check_failed(kind, file, line, expr, result.errcode());
            }

            inline bool check_err(FailureKind kind, const c8* file, u32 line, const c8* expr, ResultCode actual_code, ResultCode expected_code)
            {
                ResultCode unwrapped = unwrap_errcode(actual_code);
                if(failed(actual_code) && unwrapped == expected_code) return true;
                TestString exp_str;
                format_result_code(expected_code, exp_str);
                TestString act_str;
                format_result_code(actual_code, act_str);
                record_failure(kind, file, line, expr, nullptr, exp_str.c_str(), act_str.c_str());
                return false;
            }

            inline bool check_err(FailureKind kind, const c8* file, u32 line, const c8* expr, const RV& result, ResultCode expected_code)
            {
                return check_err(kind, file, line, expr, result.errcode(), expected_code);
            }

            template <typename _Ty>
            inline bool check_err(FailureKind kind, const c8* file, u32 line, const c8* expr, const R<_Ty>& result, ResultCode expected_code)
            {
                return check_err(kind, file, line, expr, result.errcode(), expected_code);
            }

            inline bool check_status(FailureKind kind, const c8* file, u32 line, const c8* expr, ResultCode actual_code, ResultCode expected_code)
            {
                if(actual_code == expected_code) return true;
                TestString exp_str;
                format_result_code(expected_code, exp_str);
                TestString act_str;
                format_result_code(actual_code, act_str);
                record_failure(kind, file, line, expr, nullptr, exp_str.c_str(), act_str.c_str());
                return false;
            }

            inline bool check_status(FailureKind kind, const c8* file, u32 line, const c8* expr, const RV& result, ResultCode expected_code)
            {
                return check_status(kind, file, line, expr, result.errcode(), expected_code);
            }

            template <typename _Ty>
            inline bool check_status(FailureKind kind, const c8* file, u32 line, const c8* expr, const R<_Ty>& result, ResultCode expected_code)
            {
                return check_status(kind, file, line, expr, result.errcode(), expected_code);
            }
        }

        //! @}
    }
}

#define LUNA_TEST_CONCAT_IMPL(_a, _b) _a##_b
#define LUNA_TEST_CONCAT(_a, _b) LUNA_TEST_CONCAT_IMPL(_a, _b)

//! Non-fatal boolean assertions.
#define luexpect(_expr) \
    ::Luna::Test::Impl::check_bool(::Luna::Test::FailureKind::expect_failed, luna_u8_string(__FILE__), (::Luna::u32)(__LINE__), luna_u8_string(#_expr), !!(_expr), true)
#define luexpect_true(_expr) luexpect(_expr)
#define luexpect_false(_expr) \
    ::Luna::Test::Impl::check_bool(::Luna::Test::FailureKind::expect_failed, luna_u8_string(__FILE__), (::Luna::u32)(__LINE__), luna_u8_string(#_expr), !!(_expr), false)

//! Fatal boolean assertions (returns from the current test function with full RAII cleanup).
#define lurequire(_expr) \
    do { if(!::Luna::Test::Impl::check_bool(::Luna::Test::FailureKind::require_failed, luna_u8_string(__FILE__), (::Luna::u32)(__LINE__), luna_u8_string(#_expr), !!(_expr), true)) return; } while(0)
#define lurequire_true(_expr) lurequire(_expr)
#define lurequire_false(_expr) \
    do { if(!::Luna::Test::Impl::check_bool(::Luna::Test::FailureKind::require_failed, luna_u8_string(__FILE__), (::Luna::u32)(__LINE__), luna_u8_string(#_expr), !!(_expr), false)) return; } while(0)

//! Non-fatal comparison assertions.
#define luexpect_eq(_actual, _expected) \
    ::Luna::Test::Impl::check_eq(::Luna::Test::FailureKind::expect_failed, luna_u8_string(__FILE__), (::Luna::u32)(__LINE__), luna_u8_string(#_actual " == " #_expected), (_actual), (_expected))
#define luexpect_ne(_actual, _expected) \
    ::Luna::Test::Impl::check_ne(::Luna::Test::FailureKind::expect_failed, luna_u8_string(__FILE__), (::Luna::u32)(__LINE__), luna_u8_string(#_actual " != " #_expected), (_actual), (_expected))
#define luexpect_lt(_lhs, _rhs) \
    ::Luna::Test::Impl::check_lt(::Luna::Test::FailureKind::expect_failed, luna_u8_string(__FILE__), (::Luna::u32)(__LINE__), luna_u8_string(#_lhs " < " #_rhs), (_lhs), (_rhs))
#define luexpect_le(_lhs, _rhs) \
    ::Luna::Test::Impl::check_le(::Luna::Test::FailureKind::expect_failed, luna_u8_string(__FILE__), (::Luna::u32)(__LINE__), luna_u8_string(#_lhs " <= " #_rhs), (_lhs), (_rhs))
#define luexpect_gt(_lhs, _rhs) \
    ::Luna::Test::Impl::check_gt(::Luna::Test::FailureKind::expect_failed, luna_u8_string(__FILE__), (::Luna::u32)(__LINE__), luna_u8_string(#_lhs " > " #_rhs), (_lhs), (_rhs))
#define luexpect_ge(_lhs, _rhs) \
    ::Luna::Test::Impl::check_ge(::Luna::Test::FailureKind::expect_failed, luna_u8_string(__FILE__), (::Luna::u32)(__LINE__), luna_u8_string(#_lhs " >= " #_rhs), (_lhs), (_rhs))

//! Fatal comparison assertions.
#define lurequire_eq(_actual, _expected) \
    do { if(!::Luna::Test::Impl::check_eq(::Luna::Test::FailureKind::require_failed, luna_u8_string(__FILE__), (::Luna::u32)(__LINE__), luna_u8_string(#_actual " == " #_expected), (_actual), (_expected))) return; } while(0)
#define lurequire_ne(_actual, _expected) \
    do { if(!::Luna::Test::Impl::check_ne(::Luna::Test::FailureKind::require_failed, luna_u8_string(__FILE__), (::Luna::u32)(__LINE__), luna_u8_string(#_actual " != " #_expected), (_actual), (_expected))) return; } while(0)
#define lurequire_lt(_lhs, _rhs) \
    do { if(!::Luna::Test::Impl::check_lt(::Luna::Test::FailureKind::require_failed, luna_u8_string(__FILE__), (::Luna::u32)(__LINE__), luna_u8_string(#_lhs " < " #_rhs), (_lhs), (_rhs))) return; } while(0)
#define lurequire_le(_lhs, _rhs) \
    do { if(!::Luna::Test::Impl::check_le(::Luna::Test::FailureKind::require_failed, luna_u8_string(__FILE__), (::Luna::u32)(__LINE__), luna_u8_string(#_lhs " <= " #_rhs), (_lhs), (_rhs))) return; } while(0)
#define lurequire_gt(_lhs, _rhs) \
    do { if(!::Luna::Test::Impl::check_gt(::Luna::Test::FailureKind::require_failed, luna_u8_string(__FILE__), (::Luna::u32)(__LINE__), luna_u8_string(#_lhs " > " #_rhs), (_lhs), (_rhs))) return; } while(0)
#define lurequire_ge(_lhs, _rhs) \
    do { if(!::Luna::Test::Impl::check_ge(::Luna::Test::FailureKind::require_failed, luna_u8_string(__FILE__), (::Luna::u32)(__LINE__), luna_u8_string(#_lhs " >= " #_rhs), (_lhs), (_rhs))) return; } while(0)

//! Floating-point near assertions (NaN-safe).
#define luexpect_near(_actual, _expected, _abs_error) \
    ::Luna::Test::Impl::check_near(::Luna::Test::FailureKind::expect_failed, luna_u8_string(__FILE__), (::Luna::u32)(__LINE__), luna_u8_string(#_actual " ~= " #_expected), static_cast<::Luna::f64>(_actual), static_cast<::Luna::f64>(_expected), static_cast<::Luna::f64>(_abs_error))
#define lurequire_near(_actual, _expected, _abs_error) \
    do { if(!::Luna::Test::Impl::check_near(::Luna::Test::FailureKind::require_failed, luna_u8_string(__FILE__), (::Luna::u32)(__LINE__), luna_u8_string(#_actual " ~= " #_expected), static_cast<::Luna::f64>(_actual), static_cast<::Luna::f64>(_expected), static_cast<::Luna::f64>(_abs_error))) return; } while(0)

//! Null-safe C string assertions.
#define luexpect_streq(_actual, _expected) \
    ::Luna::Test::Impl::check_streq(::Luna::Test::FailureKind::expect_failed, luna_u8_string(__FILE__), (::Luna::u32)(__LINE__), luna_u8_string(#_actual " == " #_expected), (_actual), (_expected))
#define lurequire_streq(_actual, _expected) \
    do { if(!::Luna::Test::Impl::check_streq(::Luna::Test::FailureKind::require_failed, luna_u8_string(__FILE__), (::Luna::u32)(__LINE__), luna_u8_string(#_actual " == " #_expected), (_actual), (_expected))) return; } while(0)
#define luexpect_strne(_actual, _expected) \
    ::Luna::Test::Impl::check_strne(::Luna::Test::FailureKind::expect_failed, luna_u8_string(__FILE__), (::Luna::u32)(__LINE__), luna_u8_string(#_actual " != " #_expected), (_actual), (_expected))
#define lurequire_strne(_actual, _expected) \
    do { if(!::Luna::Test::Impl::check_strne(::Luna::Test::FailureKind::require_failed, luna_u8_string(__FILE__), (::Luna::u32)(__LINE__), luna_u8_string(#_actual " != " #_expected), (_actual), (_expected))) return; } while(0)

//! Raw byte buffer equality assertions.
#define luexpect_bytes_eq(_actual, _actual_size, _expected, _expected_size) \
    ::Luna::Test::Impl::check_bytes_eq(::Luna::Test::FailureKind::expect_failed, luna_u8_string(__FILE__), (::Luna::u32)(__LINE__), luna_u8_string("bytes_eq(" #_actual ", " #_expected ")"), (_actual), static_cast<::Luna::usize>(_actual_size), (_expected), static_cast<::Luna::usize>(_expected_size))
#define lurequire_bytes_eq(_actual, _actual_size, _expected, _expected_size) \
    do { if(!::Luna::Test::Impl::check_bytes_eq(::Luna::Test::FailureKind::require_failed, luna_u8_string(__FILE__), (::Luna::u32)(__LINE__), luna_u8_string("bytes_eq(" #_actual ", " #_expected ")"), (_actual), static_cast<::Luna::usize>(_actual_size), (_expected), static_cast<::Luna::usize>(_expected_size))) return; } while(0)

//! Luna @ref ResultCode / @ref RV / @ref R assertions.
#define luexpect_ok(_expr) \
    ::Luna::Test::Impl::check_ok(::Luna::Test::FailureKind::expect_failed, luna_u8_string(__FILE__), (::Luna::u32)(__LINE__), luna_u8_string(#_expr), (_expr))
#define lurequire_ok(_expr) \
    do { if(!::Luna::Test::Impl::check_ok(::Luna::Test::FailureKind::require_failed, luna_u8_string(__FILE__), (::Luna::u32)(__LINE__), luna_u8_string(#_expr), (_expr))) return; } while(0)
#define luexpect_failed(_expr) \
    ::Luna::Test::Impl::check_failed(::Luna::Test::FailureKind::expect_failed, luna_u8_string(__FILE__), (::Luna::u32)(__LINE__), luna_u8_string(#_expr), (_expr))
#define lurequire_failed(_expr) \
    do { if(!::Luna::Test::Impl::check_failed(::Luna::Test::FailureKind::require_failed, luna_u8_string(__FILE__), (::Luna::u32)(__LINE__), luna_u8_string(#_expr), (_expr))) return; } while(0)
#define luexpect_err(_expr, _expected_code) \
    ::Luna::Test::Impl::check_err(::Luna::Test::FailureKind::expect_failed, luna_u8_string(__FILE__), (::Luna::u32)(__LINE__), luna_u8_string(#_expr " == " #_expected_code), (_expr), (_expected_code))
#define lurequire_err(_expr, _expected_code) \
    do { if(!::Luna::Test::Impl::check_err(::Luna::Test::FailureKind::require_failed, luna_u8_string(__FILE__), (::Luna::u32)(__LINE__), luna_u8_string(#_expr " == " #_expected_code), (_expr), (_expected_code))) return; } while(0)
#define luexpect_status(_expr, _expected_code) \
    ::Luna::Test::Impl::check_status(::Luna::Test::FailureKind::expect_failed, luna_u8_string(__FILE__), (::Luna::u32)(__LINE__), luna_u8_string(#_expr " == " #_expected_code), (_expr), (_expected_code))
#define lurequire_status(_expr, _expected_code) \
    do { if(!::Luna::Test::Impl::check_status(::Luna::Test::FailureKind::require_failed, luna_u8_string(__FILE__), (::Luna::u32)(__LINE__), luna_u8_string(#_expr " == " #_expected_code), (_expr), (_expected_code))) return; } while(0)

//! Unwraps an `R<T>` expression into a local variable named `_var`, or records a fatal failure and returns.
#define lurequire_unwrap(_var, _expr) \
    auto LUNA_TEST_CONCAT(_luna_test_res_, _var) = (_expr); \
    if(!::Luna::Test::Impl::check_ok(::Luna::Test::FailureKind::require_failed, luna_u8_string(__FILE__), (::Luna::u32)(__LINE__), luna_u8_string(#_expr), LUNA_TEST_CONCAT(_luna_test_res_, _var))) return; \
    auto _var = ::Luna::move(LUNA_TEST_CONCAT(_luna_test_res_, _var).get())

//! Explicitly records a failure or skips the current test.
#define luadd_failure(_msg) \
    ::Luna::Test::record_failure(::Luna::Test::FailureKind::expect_failed, luna_u8_string(__FILE__), (::Luna::u32)(__LINE__), luna_u8_string("luadd_failure"), (_msg))
#define lufail(_msg) \
    do { ::Luna::Test::record_failure(::Luna::Test::FailureKind::require_failed, luna_u8_string(__FILE__), (::Luna::u32)(__LINE__), luna_u8_string("lufail"), (_msg)); return; } while(0)
#define luskip(_reason) \
    do { ::Luna::Test::skip_current_test(luna_u8_string(__FILE__), (::Luna::u32)(__LINE__), (_reason)); return; } while(0)

//! Pushes a contextual message onto the current thread's scoped trace stack for this scope.
#define luscoped_trace(_msg) \
    ::Luna::Test::ScopedTrace LUNA_TEST_CONCAT(_luna_test_trace_, __LINE__)(luna_u8_string(__FILE__), (::Luna::u32)(__LINE__), (_msg))

//! Executes `_stmt` and returns early if it recorded any new failures.
#define lurequire_no_fatal_failure(_stmt) \
    do { \
        ::Luna::u32 _luna_test_fail_before = ::Luna::Test::get_current_test_failure_count(); \
        _stmt; \
        if(::Luna::Test::get_current_test_failure_count() > _luna_test_fail_before) return; \
    } while(0)
