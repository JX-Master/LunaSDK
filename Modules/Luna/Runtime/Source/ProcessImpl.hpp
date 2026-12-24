/*!
* This file is a portion of LunaSDK.
* For conditions of distribution and use, see the disclaimer
* and license in LICENSE.txt
*
* @file ProcessImpl.hpp
* @author JXMaster
* @date 2026/12/24
*/
#pragma once
#include "../Process.hpp"
#include "Platform/Process.hpp"
#include "ErrorImpl.hpp"
#include "ProcessImpl.generated.hpp"

namespace Luna
{
    struct [[Luna::struct("{7e874515-5969-4162-97d7-e46e34005cab}")]] ProcessPipe : IStream
    {
        luiimpl();

        Platform::ProcessPipe m_pipe;

        ~ProcessPipe()
        {
            close();
        }
        void close()
        {
            if(m_pipe.valid())
            {
                Platform::close_process_pipe(m_pipe);
            }
        }
        virtual RV read(void* buffer, usize size, usize* read_bytes) override
        {
            if(!m_pipe.valid())
            {
                if(read_bytes) *read_bytes = 0;
                return E_BAD_FILE;
            }
            if(m_pipe.m_writable)
            {
                if(read_bytes) *read_bytes = 0;
                return E_ACCESS_DENIED;
            }
            return encode_platform_result(Platform::read_process_pipe(m_pipe, buffer, size, read_bytes));
        }
        virtual RV write(const void* buffer, usize size, usize* write_bytes) override
        {
            if(!m_pipe.valid())
            {
                if(write_bytes) *write_bytes = 0;
                return E_BAD_FILE;
            }
            if(!m_pipe.m_writable)
            {
                if(write_bytes) *write_bytes = 0;
                return E_ACCESS_DENIED;
            }
            return encode_platform_result(Platform::write_process_pipe(m_pipe, buffer, size, write_bytes));
        }
    };

    struct [[Luna::struct("{dd204e1f-a5ff-4efb-80db-143f490b121b}")]] Process : IProcess
    {
        luiimpl();

        Platform::Process m_process;
        Ref<ProcessPipe> m_stdin;
        Ref<ProcessPipe> m_stdout;
        Ref<ProcessPipe> m_stderr;

        ~Process()
        {
            close_stdin();
            close_stdout();
            close_stderr();
            if(m_process.valid())
            {
                Platform::close_process(m_process);
            }
        }
        virtual u64 get_id() override
        {
#if defined(LUNA_PLATFORM_WINDOWS)
            return m_process.m_id;
#elif defined(LUNA_PLATFORM_POSIX)
            return m_process.m_pid >= 0 ? (u64)m_process.m_pid : 0;
#else
            return 0;
#endif
        }
        virtual R<ProcessExitStatus> wait(u32 timeout_milliseconds) override
        {
            ProcessExitStatus status;
            auto r = Platform::wait_process(m_process, timeout_milliseconds, status);
            if(r != Platform::Result::success) return encode_platform_result(r).errcode();
            return status;
        }
        virtual RV terminate() override
        {
            return encode_platform_result(Platform::terminate_process(m_process));
        }
        virtual IStream* get_stdin() override
        {
            return m_stdin.valid() ? m_stdin.get() : nullptr;
        }
        virtual IStream* get_stdout() override
        {
            return m_stdout.valid() ? m_stdout.get() : nullptr;
        }
        virtual IStream* get_stderr() override
        {
            return m_stderr.valid() ? m_stderr.get() : nullptr;
        }
        virtual void close_stdin() override
        {
            if(m_stdin)
            {
                m_stdin->close();
                m_stdin.reset();
            }
        }
        virtual void close_stdout() override
        {
            if(m_stdout)
            {
                m_stdout->close();
                m_stdout.reset();
            }
        }
        virtual void close_stderr() override
        {
            if(m_stderr)
            {
                m_stderr->close();
                m_stderr.reset();
            }
        }
    };
}
