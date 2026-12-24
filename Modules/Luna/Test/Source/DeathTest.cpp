/*!
* This file is a portion of LunaSDK.
* For conditions of distribution and use, see the disclaimer
* and license in LICENSE.txt
*
* @file DeathTest.cpp
* @author JXMaster
* @date 2026/12/24
*/
#include <Luna/Runtime/PlatformDefines.hpp>
#define LUNA_TEST_API LUNA_EXPORT
#include "TestInternal.hpp"
#include <Luna/Runtime/File.hpp>
#include <Luna/Runtime/Process.hpp>
#include <Luna/Runtime/Runtime.hpp>
#include <cstdlib>
#include <cstring>
#ifdef LUNA_PLATFORM_WINDOWS
#include <Luna/Runtime/Platform/Windows/MiniWin.hpp>
#else
#include <unistd.h>
#endif

namespace Luna
{
    namespace Test
    {
        namespace
        {
            DeathChildState g_death_child;
        }

        DeathChildState& get_death_child_state()
        {
            return g_death_child;
        }

        LUNA_TEST_API DeathTestResult run_self_subprocess(
            Span<const c8* const> arguments,
            u32 timeout_milliseconds)
        {
            DeathTestResult out;
            if(!Luna::is_initialized())
            {
                out.error = E_BAD_CALLING_TIME;
                return out;
            }
            const c8* self_exe = get_process_path();
            if(!self_exe || !self_exe[0])
            {
                if(self_exe) release_process_path(self_exe);
                out.error = E_BAD_PLATFORM_CALL;
                return out;
            }
            TestString exe_str(self_exe);
            release_process_path(self_exe);

            ProcessDesc desc;
            desc.executable = exe_str.c_str();
            desc.arguments = arguments;
            desc.stdin_mode = ProcessPipeMode::null;
            desc.stdout_mode = ProcessPipeMode::pipe;
            desc.stderr_mode = ProcessPipeMode::pipe;

            auto proc_res = run_process(desc, timeout_milliseconds);
            if(failed(proc_res))
            {
                if(unwrap_errcode(proc_res.errcode()) == E_TIMEOUT)
                {
                    out.launched = true;
                    out.timed_out = true;
                }
                out.error = proc_res.errcode();
                return out;
            }
            out.launched = true;
            out.status = proc_res.get().status;
            if(!proc_res.get().stdout_data.empty())
            {
                out.stdout_text.assign(
                    reinterpret_cast<const c8*>(proc_res.get().stdout_data.data()),
                    proc_res.get().stdout_data.size());
            }
            if(!proc_res.get().stderr_data.empty())
            {
                out.stderr_text.assign(
                    reinterpret_cast<const c8*>(proc_res.get().stderr_data.data()),
                    proc_res.get().stderr_data.size());
            }
            return out;
        }

        LUNA_TEST_API DeathDispatchAction begin_death_check(u32& out_index)
        {
            u32 idx = g_death_child.current_index++;
            out_index = idx;
            if(!g_death_child.is_child)
            {
                return DeathDispatchAction::run_parent;
            }
            return (idx == g_death_child.target_index)
                ? DeathDispatchAction::execute_in_child
                : DeathDispatchAction::skip_in_child;
        }

        LUNA_TEST_API void finish_death_child_survived()
        {
            std::fflush(stdout);
            std::fflush(stderr);
#ifdef LUNA_PLATFORM_WINDOWS
            ::TerminateProcess(::GetCurrentProcess(), 0);
#else
            ::_exit(0);
#endif
        }

        LUNA_TEST_API bool execute_death_parent(
            FailureKind kind,
            const c8* file,
            u32 line,
            const c8* expression,
            u32 death_index,
            bool check_exit_code,
            i32 expected_exit_code,
            const c8* expected_stderr_substr,
            u32 timeout_milliseconds)
        {
            TestString full_name;
            {
                ActiveTestContext& ctx = get_active_test_context();
                LockGuard guard(ctx.lock);
                full_name = ctx.full_name;
            }
            if(full_name.empty())
            {
                record_failure(kind, file, line, expression, "Death test invoked outside an active test case.");
                return false;
            }

            TestString index_str;
            append_formatted(index_str, "%u", (unsigned)death_index);
            const c8* args[] = {
                "--luna-test-death-child",
                full_name.c_str(),
                "--luna-test-death-index",
                index_str.c_str()
            };
            DeathTestResult res = run_self_subprocess({ args, 4 }, timeout_milliseconds);
            if(!res.launched)
            {
                TestString msg;
                msg.append("Failed to spawn death-test subprocess: ");
                format_result_code(res.error, msg);
                record_failure(kind, file, line, expression, msg.c_str());
                return false;
            }
            if(res.timed_out)
            {
                record_failure(kind, file, line, expression, "Death-test subprocess timed out.");
                return false;
            }
            bool died = res.status.signaled || res.status.exit_code != 0;
            if(!died)
            {
                record_failure(kind, file, line, expression, "Expected subprocess to terminate abnormally, but it exited with code 0.");
                return false;
            }
            if(check_exit_code)
            {
                if(res.status.signaled || res.status.exit_code != expected_exit_code)
                {
                    TestString exp_str;
                    append_formatted(exp_str, "exit code %d", (int)expected_exit_code);
                    TestString act_str;
                    if(res.status.signaled)
                    {
                        append_formatted(act_str, "signal %d (exit %d)", (int)res.status.signal, (int)res.status.exit_code);
                    }
                    else
                    {
                        append_formatted(act_str, "exit code %d", (int)res.status.exit_code);
                    }
                    record_failure(kind, file, line, expression, "Death-test exit code mismatch.", exp_str.c_str(), act_str.c_str());
                    return false;
                }
            }
            if(expected_stderr_substr && expected_stderr_substr[0])
            {
                if(res.stderr_text.find(expected_stderr_substr) == TestString::npos)
                {
                    TestString exp_str;
                    exp_str.append("stderr containing ");
                    append_escaped_string(exp_str, expected_stderr_substr, std::strlen(expected_stderr_substr));
                    TestString act_str;
                    append_escaped_string(act_str, res.stderr_text.data(), res.stderr_text.size());
                    record_failure(kind, file, line, expression, "Death-test stderr did not match expected substring.", exp_str.c_str(), act_str.c_str());
                    return false;
                }
            }
            return true;
        }
    }
}
