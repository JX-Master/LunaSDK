/*!
* This file is a portion of LunaSDK.
* For conditions of distribution and use, see the disclaimer
* and license in LICENSE.txt
*
* @file Process.hpp
* @author JXMaster
* @date 2026/12/24
*/
#pragma once
#include "../../Process.hpp"
#include "Result.hpp"

namespace Luna
{
    namespace Platform
    {
        struct ProcessPipe
        {
#if defined(LUNA_PLATFORM_WINDOWS)
            opaque_t m_handle = nullptr;
#elif defined(LUNA_PLATFORM_POSIX)
            int m_fd = -1;
#endif
            bool m_writable = false;

            bool valid() const
            {
#if defined(LUNA_PLATFORM_WINDOWS)
                return m_handle != nullptr;
#elif defined(LUNA_PLATFORM_POSIX)
                return m_fd != -1;
#endif
            }
        };

        struct Process
        {
#if defined(LUNA_PLATFORM_WINDOWS)
            opaque_t m_handle = nullptr;
            u64 m_id = 0;
#elif defined(LUNA_PLATFORM_POSIX)
            i64 m_pid = -1;
#endif
            bool m_exited = false;
            ProcessExitStatus m_status;

            bool valid() const
            {
#if defined(LUNA_PLATFORM_WINDOWS)
                return m_handle != nullptr;
#elif defined(LUNA_PLATFORM_POSIX)
                return m_pid >= 0;
#endif
            }
        };

        Result read_process_pipe(ProcessPipe& pipe, void* buffer, usize size, usize* read_bytes);
        Result write_process_pipe(ProcessPipe& pipe, const void* buffer, usize size, usize* write_bytes);
        void close_process_pipe(ProcessPipe& pipe);

        Result spawn_process(
            const ProcessDesc& desc,
            Process& out_process,
            ProcessPipe& out_stdin,
            ProcessPipe& out_stdout,
            ProcessPipe& out_stderr);
        Result wait_process(Process& process, u32 timeout_milliseconds, ProcessExitStatus& out_status);
        Result terminate_process(Process& process);
        void close_process(Process& process);
        u64 get_current_process_id();
    }
}
