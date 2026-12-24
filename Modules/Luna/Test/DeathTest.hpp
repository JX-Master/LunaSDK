/*!
* This file is a portion of LunaSDK.
* For conditions of distribution and use, see the disclaimer
* and license in LICENSE.txt
*
* @file DeathTest.hpp
* @author JXMaster
* @date 2026/12/24
*/
#pragma once
#include "Assertion.hpp"
#include <Luna/Runtime/Process.hpp>

namespace Luna
{
    namespace Test
    {
        //! @addtogroup Test
        //! @{

        //! Result returned by @ref run_self_subprocess.
        struct DeathTestResult
        {
            //! `true` if the child process started successfully.
            bool launched = false;
            //! `true` if the child process exceeded the timeout and was terminated.
            bool timed_out = false;
            //! Exit status of the child process when `launched && !timed_out`.
            ProcessExitStatus status;
            //! Captured UTF-8 standard output bytes.
            TestString stdout_text;
            //! Captured UTF-8 standard error bytes.
            TestString stderr_text;
            //! Failure result code if launching or waiting failed.
            ResultCode error = ResultCode(0);
        };

        //! Spawns the current executable with `arguments`, captures stdout/stderr, and waits for completion.
        LUNA_TEST_API DeathTestResult run_self_subprocess(
            Span<const c8* const> arguments,
            u32 timeout_milliseconds = 10000);

        //! Internal action returned by @ref begin_death_check.
        enum class DeathDispatchAction : u8
        {
            run_parent = 0,
            skip_in_child = 1,
            execute_in_child = 2,
        };

        //! Assigns a sequential index to a death check and reports whether the current process should run it.
        LUNA_TEST_API DeathDispatchAction begin_death_check(u32& out_index);

        //! Terminates a death-test child process with exit code `0` when the statement did not abort.
        LUNA_TEST_API void finish_death_child_survived();

        //! Re-executes the current test inside a child process targeting `death_index` and verifies failure diagnostics.
        LUNA_TEST_API bool execute_death_parent(
            FailureKind kind,
            const c8* file,
            u32 line,
            const c8* expression,
            u32 death_index,
            bool check_exit_code,
            i32 expected_exit_code,
            const c8* expected_stderr_substr,
            u32 timeout_milliseconds = 10000);

        //! @}
    }
}

#define LUNA_TEST_DEATH_IMPL(_kind, _fatal, _stmt, _check_exit, _exit_code, _expected_stderr) \
    do { \
        ::Luna::u32 _luna_death_index = 0; \
        ::Luna::Test::DeathDispatchAction _luna_death_action = ::Luna::Test::begin_death_check(_luna_death_index); \
        if(_luna_death_action == ::Luna::Test::DeathDispatchAction::execute_in_child) \
        { \
            _stmt; \
            ::Luna::Test::finish_death_child_survived(); \
        } \
        else if(_luna_death_action == ::Luna::Test::DeathDispatchAction::run_parent) \
        { \
            bool _luna_death_ok = ::Luna::Test::execute_death_parent( \
                (_kind), \
                luna_u8_string(__FILE__), \
                (::Luna::u32)(__LINE__), \
                luna_u8_string(#_stmt), \
                _luna_death_index, \
                (_check_exit), \
                (_exit_code), \
                (_expected_stderr)); \
            if(!_luna_death_ok && (_fatal)) return; \
        } \
    } while(0)

//! Non-fatal death test asserting `_stmt` terminates abnormally (non-zero exit or signal) with matching stderr text.
#define luexpect_death(_stmt, _expected_stderr_substr) \
    LUNA_TEST_DEATH_IMPL(::Luna::Test::FailureKind::expect_failed, false, _stmt, false, 0, (_expected_stderr_substr))

//! Fatal death test asserting `_stmt` terminates abnormally with matching stderr text.
#define lurequire_death(_stmt, _expected_stderr_substr) \
    LUNA_TEST_DEATH_IMPL(::Luna::Test::FailureKind::require_failed, true, _stmt, false, 0, (_expected_stderr_substr))

//! Non-fatal death test asserting `_stmt` terminates with an exact exit code and matching stderr text.
#define luexpect_death_exit(_stmt, _expected_exit_code, _expected_stderr_substr) \
    LUNA_TEST_DEATH_IMPL(::Luna::Test::FailureKind::expect_failed, false, _stmt, true, (_expected_exit_code), (_expected_stderr_substr))

//! Fatal death test asserting `_stmt` terminates with an exact exit code and matching stderr text.
#define lurequire_death_exit(_stmt, _expected_exit_code, _expected_stderr_substr) \
    LUNA_TEST_DEATH_IMPL(::Luna::Test::FailureKind::require_failed, true, _stmt, true, (_expected_exit_code), (_expected_stderr_substr))
