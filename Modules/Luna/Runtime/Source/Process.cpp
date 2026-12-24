/*!
* This file is a portion of LunaSDK.
* For conditions of distribution and use, see the disclaimer
* and license in LICENSE.txt
*
* @file Process.cpp
* @author JXMaster
* @date 2026/12/24
*/
#include "../PlatformDefines.hpp"
#define LUNA_RUNTIME_API LUNA_EXPORT
#include "ProcessImpl.hpp"
#include "../Thread.hpp"
#include "../Vector.hpp"
#include <cstring>

namespace Luna
{
    static bool validate_process_desc(const ProcessDesc& desc)
    {
        if(!desc.executable || !desc.executable[0]) return false;
        for(const c8* arg : desc.arguments)
        {
            if(!arg) return false;
        }
        for(const ProcessEnvEntry& entry : desc.environment)
        {
            if(!entry.name || !entry.name[0] || strchr(entry.name, '=')) return false;
        }
        return true;
    }

    LUNA_RUNTIME_API R<Ref<IProcess>> new_process(const ProcessDesc& desc)
    {
        if(!validate_process_desc(desc)) return E_BAD_ARGUMENTS;
        Platform::Process platform_process;
        Platform::ProcessPipe platform_stdin;
        Platform::ProcessPipe platform_stdout;
        Platform::ProcessPipe platform_stderr;
        auto r = Platform::spawn_process(desc, platform_process, platform_stdin, platform_stdout, platform_stderr);
        if(r != Platform::Result::success) return encode_platform_result(r).errcode();
        Ref<Process> process = new_object<Process>();
        process->m_process = platform_process;
        if(platform_stdin.valid())
        {
            Ref<ProcessPipe> pipe = new_object<ProcessPipe>();
            pipe->m_pipe = platform_stdin;
            process->m_stdin = pipe;
        }
        if(platform_stdout.valid())
        {
            Ref<ProcessPipe> pipe = new_object<ProcessPipe>();
            pipe->m_pipe = platform_stdout;
            process->m_stdout = pipe;
        }
        if(platform_stderr.valid())
        {
            Ref<ProcessPipe> pipe = new_object<ProcessPipe>();
            pipe->m_pipe = platform_stderr;
            process->m_stderr = pipe;
        }
        return Ref<IProcess>(process);
    }

    namespace
    {
        struct PipeReaderContext
        {
            IStream* stream = nullptr;
            Blob* output = nullptr;
            ResultCode error;
        };

        void pipe_reader_proc(void* userdata)
        {
            auto& ctx = *static_cast<PipeReaderContext*>(userdata);
            Vector<byte_t> accumulated;
            byte_t buffer[4096];
            for(;;)
            {
                usize read_bytes = 0;
                RV r = ctx.stream->read(buffer, sizeof(buffer), &read_bytes);
                if(failed(r))
                {
                    ctx.error = r.errcode();
                    break;
                }
                if(read_bytes == 0)
                {
                    break;
                }
                accumulated.insert(accumulated.end(), buffer, buffer + read_bytes);
            }
            if(!accumulated.empty())
            {
                *ctx.output = Blob(accumulated.data(), accumulated.size());
            }
        }

        struct PipeWriterContext
        {
            IProcess* process = nullptr;
            Span<const byte_t> data;
            ResultCode error;
        };

        void pipe_writer_proc(void* userdata)
        {
            auto& ctx = *static_cast<PipeWriterContext*>(userdata);
            IStream* stream = ctx.process->get_stdin();
            usize offset = 0;
            while(stream && offset < ctx.data.size())
            {
                usize written = 0;
                RV r = stream->write(ctx.data.data() + offset, ctx.data.size() - offset, &written);
                if(failed(r))
                {
                    ctx.error = r.errcode();
                    break;
                }
                if(written == 0)
                {
                    ctx.error = E_IO_ERROR;
                    break;
                }
                offset += written;
            }
            ctx.process->close_stdin();
        }
    }

    LUNA_RUNTIME_API R<ProcessOutput> run_process(
        const ProcessDesc& desc,
        u32 timeout_milliseconds,
        Span<const byte_t> stdin_data)
    {
        if(!validate_process_desc(desc)) return E_BAD_ARGUMENTS;
        ProcessDesc effective = desc;
        bool auto_close_stdin = false;
        if(!stdin_data.empty() && effective.stdin_mode != ProcessPipeMode::pipe)
        {
            effective.stdin_mode = ProcessPipeMode::pipe;
            auto_close_stdin = true;
        }
        ProcessOutput output;
        Ref<IProcess> process;
        lutry
        {
            luset(process, new_process(effective));
            if(stdin_data.empty() && auto_close_stdin)
            {
                process->close_stdin();
            }
            PipeWriterContext writer_ctx;
            PipeReaderContext stdout_ctx;
            PipeReaderContext stderr_ctx;
            Ref<IThread> writer_thread;
            Ref<IThread> stdout_thread;
            Ref<IThread> stderr_thread;

            if(process->get_stdin() && !stdin_data.empty())
            {
                writer_ctx.process = process.get();
                writer_ctx.data = stdin_data;
                luset(writer_thread, new_thread(pipe_writer_proc, &writer_ctx, "ProcessStdinWriter"));
            }
            else if(process->get_stdin())
            {
                // No stdin bytes supplied; close immediately so the child sees EOF instead of blocking forever.
                process->close_stdin();
            }
            if(process->get_stdout())
            {
                stdout_ctx.stream = process->get_stdout();
                stdout_ctx.output = &output.stdout_data;
                luset(stdout_thread, new_thread(pipe_reader_proc, &stdout_ctx, "ProcessStdoutReader"));
            }
            if(process->get_stderr())
            {
                stderr_ctx.stream = process->get_stderr();
                stderr_ctx.output = &output.stderr_data;
                luset(stderr_thread, new_thread(pipe_reader_proc, &stderr_ctx, "ProcessStderrReader"));
            }

            auto wait_res = process->wait(timeout_milliseconds);
            if(failed(wait_res))
            {
                if(unwrap_errcode(wait_res.errcode()) == E_TIMEOUT)
                {
                    auto _ = process->terminate();
                    auto _w = process->wait(5000);
                }
                if(writer_thread) writer_thread->wait();
                if(stdout_thread) stdout_thread->wait();
                if(stderr_thread) stderr_thread->wait();
                return wait_res.errcode();
            }
            output.status = wait_res.get();
            if(writer_thread) writer_thread->wait();
            if(stdout_thread) stdout_thread->wait();
            if(stderr_thread) stderr_thread->wait();
            if(failed(stdout_ctx.error)) return stdout_ctx.error;
            if(failed(stderr_ctx.error)) return stderr_ctx.error;
        }
        lucatchret;
        return output;
    }

    LUNA_RUNTIME_API u64 get_current_process_id()
    {
        return Platform::get_current_process_id();
    }
}
