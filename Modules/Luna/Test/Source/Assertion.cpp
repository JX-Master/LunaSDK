/*!
* This file is a portion of LunaSDK.
* For conditions of distribution and use, see the disclaimer
* and license in LICENSE.txt
*
* @file Assertion.cpp
* @author JXMaster
* @date 2026/12/24
*/
#include <Luna/Runtime/PlatformDefines.hpp>
#define LUNA_TEST_API LUNA_EXPORT
#include "TestInternal.hpp"
#include <Luna/Runtime/Debug.hpp>
#include <Luna/Runtime/Runtime.hpp>
#include <cstdarg>
#include <cstdio>
#include <cstring>

namespace Luna
{
    namespace Test
    {
        namespace
        {
            ActiveTestContext g_active_context;
            thread_local ScopedTraceNode* g_trace_top = nullptr;
        }

        ActiveTestContext& get_active_test_context()
        {
            return g_active_context;
        }

        const c8* failure_kind_name(FailureKind kind)
        {
            switch(kind)
            {
            case FailureKind::expect_failed: return "expect_failed";
            case FailureKind::require_failed: return "require_failed";
            case FailureKind::assert_failed: return "assert_failed";
            case FailureKind::memory_leak: return "memory_leak";
            case FailureKind::unexpected_error: return "unexpected_error";
            default: return "failure";
            }
        }

        LUNA_TEST_API void append_formatted(TestString& out, const c8* fmt, ...)
        {
            if(!fmt) return;
            va_list args;
            va_start(args, fmt);
            va_list args_copy;
            va_copy(args_copy, args);
            c8 stack_buf[256];
            i32 needed = std::vsnprintf(stack_buf, sizeof(stack_buf), fmt, args);
            va_end(args);
            if(needed <= 0)
            {
                va_end(args_copy);
                return;
            }
            if(static_cast<usize>(needed) < sizeof(stack_buf))
            {
                out.append(stack_buf, static_cast<usize>(needed));
                va_end(args_copy);
                return;
            }
            usize base = out.size();
            out.resize(base + static_cast<usize>(needed), 0);
            std::vsnprintf(out.data() + base, static_cast<usize>(needed) + 1, fmt, args_copy);
            va_end(args_copy);
        }

        LUNA_TEST_API void append_escaped_string(TestString& out, const c8* str, usize len)
        {
            out.push_back('"');
            if(str)
            {
                for(usize i = 0; i < len; ++i)
                {
                    u8 ch = static_cast<u8>(str[i]);
                    switch(ch)
                    {
                    case '\\': out.append("\\\\"); break;
                    case '"': out.append("\\\""); break;
                    case '\n': out.append("\\n"); break;
                    case '\r': out.append("\\r"); break;
                    case '\t': out.append("\\t"); break;
                    default:
                        if(ch < 32 || ch == 127)
                        {
                            append_formatted(out, "\\x%02X", (unsigned)ch);
                        }
                        else
                        {
                            out.push_back(static_cast<c8>(ch));
                        }
                        break;
                    }
                }
            }
            out.push_back('"');
        }

        LUNA_TEST_API void format_result_code(ResultCode code, TestString& out)
        {
            if(is_plain_success(code))
            {
                out.append("ok (0x0000000000000000)");
                return;
            }
            if(Luna::is_initialized())
            {
                if(code == E_ERROR_OBJECT)
                {
                    const Error& err = get_error();
                    ResultCode inner = err.code;
                    const c8* cat = get_error_category_name(get_error_code_category(inner));
                    const c8* name = get_error_code_name(inner);
                    append_formatted(out, "E_ERROR_OBJECT -> ");
                    if(cat && cat[0])
                    {
                        out.append(cat);
                        out.append("::");
                    }
                    if(name && name[0])
                    {
                        out.append(name);
                    }
                    else
                    {
                        append_formatted(out, "domain=%u,cat=%u,val=%d",
                            (unsigned)get_error_code_domain(inner),
                            (unsigned)get_error_code_category_id(inner),
                            (int)get_error_code_result(inner));
                    }
                    append_formatted(out, " (0x%016" PRIX64 ")", (unsigned long long)inner.code);
                    if(!err.message.empty())
                    {
                        out.append(": ");
                        out.append(err.message.data(), err.message.size());
                    }
                    return;
                }
                const c8* cat = get_error_category_name(get_error_code_category(code));
                const c8* name = get_error_code_name(code);
                const c8* desc = explain(code);
                if(cat && cat[0])
                {
                    out.append(cat);
                    out.append("::");
                }
                if(name && name[0])
                {
                    out.append(name);
                }
                else
                {
                    append_formatted(out, "domain=%u,cat=%u,val=%d",
                        (unsigned)get_error_code_domain(code),
                        (unsigned)get_error_code_category_id(code),
                        (int)get_error_code_result(code));
                }
                append_formatted(out, " (0x%016" PRIX64 ")", (unsigned long long)code.code);
                if(desc && desc[0] && (!name || std::strcmp(desc, name) != 0))
                {
                    out.append(": ");
                    out.append(desc);
                }
                return;
            }
            append_formatted(out, "ResultCode(domain=%u,cat=%u,val=%d,0x%016" PRIX64 ")",
                (unsigned)get_error_code_domain(code),
                (unsigned)get_error_code_category_id(code),
                (int)get_error_code_result(code),
                (unsigned long long)code.code);
        }

        static void append_hex_slice(TestString& out, const u8* bytes, usize total_size, usize start_offset)
        {
            if(!bytes && total_size > 0)
            {
                out.append("nullptr");
                return;
            }
            usize count = (start_offset < total_size) ? (total_size - start_offset) : 0;
            if(count > 16) count = 16;
            for(usize i = 0; i < count; ++i)
            {
                if(i > 0) out.push_back(' ');
                append_formatted(out, "%02X", (unsigned)bytes[start_offset + i]);
            }
            if(count == 0)
            {
                out.append("<empty>");
            }
        }

        LUNA_TEST_API TestString format_bytes_diff(
            const void* actual,
            usize actual_size,
            const void* expected,
            usize expected_size)
        {
            TestString out;
            append_formatted(out, "size actual=%zu, expected=%zu", actual_size, expected_size);
            const u8* act_bytes = static_cast<const u8*>(actual);
            const u8* exp_bytes = static_cast<const u8*>(expected);
            if((actual_size > 0 && !act_bytes) || (expected_size > 0 && !exp_bytes))
            {
                out.append("; null buffer pointer");
                return out;
            }
            usize min_size = actual_size < expected_size ? actual_size : expected_size;
            usize first_diff = min_size;
            for(usize i = 0; i < min_size; ++i)
            {
                if(act_bytes[i] != exp_bytes[i])
                {
                    first_diff = i;
                    break;
                }
            }
            if(first_diff < min_size || actual_size != expected_size)
            {
                append_formatted(out, "; first diff at offset %zu", first_diff);
                usize window_start = first_diff > 4 ? first_diff - 4 : 0;
                out.append("\n      actual   : ");
                append_hex_slice(out, act_bytes, actual_size, window_start);
                out.append("\n      expected : ");
                append_hex_slice(out, exp_bytes, expected_size, window_start);
            }
            return out;
        }

        LUNA_TEST_API void push_scoped_trace(ScopedTraceNode* node)
        {
            if(!node) return;
            node->prev = g_trace_top;
            g_trace_top = node;
        }

        LUNA_TEST_API void pop_scoped_trace(ScopedTraceNode* node)
        {
            if(g_trace_top == node)
            {
                g_trace_top = node ? node->prev : nullptr;
            }
        }

        LUNA_TEST_API void break_if_requested()
        {
            bool should_break = false;
            {
                LockGuard guard(g_active_context.lock);
                should_break = g_active_context.break_on_fail;
            }
            if(should_break && is_debugger_present())
            {
                debug_break();
            }
        }

        LUNA_TEST_API void record_failure(
            FailureKind kind,
            const c8* file,
            u32 line,
            const c8* expression,
            const c8* message,
            const c8* expected,
            const c8* actual)
        {
            FailureRecord rec;
            rec.kind = kind;
            rec.file = file ? file : "";
            rec.line = line;
            rec.expression = expression ? expression : "";
            rec.message = message ? message : "";
            rec.expected = expected ? expected : "";
            rec.actual = actual ? actual : "";

            // Capture current thread's scoped trace stack outside the context lock.
            for(ScopedTraceNode* node = g_trace_top; node != nullptr; node = node->prev)
            {
                TraceRecord trace;
                trace.file = node->file ? node->file : "";
                trace.line = node->line;
                trace.message = node->message ? node->message : "";
                rec.traces.push_back(move(trace));
            }

            bool should_break = false;
            {
                LockGuard guard(g_active_context.lock);
                should_break = g_active_context.break_on_fail;
                if(g_active_context.active)
                {
                    g_active_context.failures.push_back(move(rec));
                }
                else
                {
                    std::fprintf(stderr, "[TEST FAILURE] %s:%u: %s",
                        rec.file.c_str(), rec.line, rec.expression.c_str());
                    if(!rec.message.empty())
                    {
                        std::fprintf(stderr, " (%s)", rec.message.c_str());
                    }
                    std::fprintf(stderr, "\n");
                    std::fflush(stderr);
                }
            }
            if(should_break && is_debugger_present())
            {
                debug_break();
            }
        }

        LUNA_TEST_API void skip_current_test(const c8* file, u32 line, const c8* reason)
        {
            (void)file;
            (void)line;
            LockGuard guard(g_active_context.lock);
            g_active_context.skipped = true;
            g_active_context.skip_reason = reason ? reason : "";
        }

        LUNA_TEST_API bool is_current_test_failed()
        {
            LockGuard guard(g_active_context.lock);
            return !g_active_context.failures.empty();
        }

        LUNA_TEST_API bool is_current_test_skipped()
        {
            LockGuard guard(g_active_context.lock);
            return g_active_context.skipped;
        }

        LUNA_TEST_API u32 get_current_test_failure_count()
        {
            LockGuard guard(g_active_context.lock);
            return static_cast<u32>(g_active_context.failures.size());
        }
    }
}
