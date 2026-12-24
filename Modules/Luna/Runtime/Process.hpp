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
#include "Stream.hpp"
#include "Ref.hpp"
#include "Span.hpp"
#include "Blob.hpp"
#include "Process.generated.hpp"

#ifndef LUNA_RUNTIME_API
#define LUNA_RUNTIME_API
#endif

namespace Luna
{
    //! @addtogroup Runtime
    //! @{
    //! @defgroup RuntimeProcess Subprocess management
    //! @}

    //! @addtogroup RuntimeProcess
    //! @{

    //! Specifies how a child process standard stream is wired.
    enum class ProcessPipeMode : u8
    {
        //! Inherit the parent process's standard stream.
        inherit = 0,
        //! Redirect the stream to the platform null device (`NUL` on Windows, `/dev/null` on POSIX).
        null = 1,
        //! Connect the stream to a pipe accessible through @ref IProcess.
        pipe = 2,
    };

    //! Describes a single environment variable override for a child process.
    struct ProcessEnvEntry
    {
        //! The UTF-8 environment variable name. Must be non-empty and must not contain `'='`.
        const c8* name = nullptr;
        //! The UTF-8 value to assign, or `nullptr` to remove this variable from the child environment.
        const c8* value = nullptr;
    };

    //! Describes how to spawn a child process.
    struct ProcessDesc
    {
        //! The UTF-8 executable path or name to launch. Must be non-empty.
        const c8* executable = nullptr;
        //! Command-line arguments passed after the executable name (excluding `argv[0]`).
        Span<const c8* const> arguments;
        //! Optional UTF-8 working directory for the child process. If `nullptr` or empty, inherits the parent directory.
        const c8* working_directory = nullptr;
        //! Environment variable overrides applied on top of the inherited (or cleared) environment.
        Span<const ProcessEnvEntry> environment;
        //! If `true`, starts the child with an empty environment before applying @ref environment overrides.
        bool clear_environment = false;
        //! How the child's standard input stream is connected.
        ProcessPipeMode stdin_mode = ProcessPipeMode::inherit;
        //! How the child's standard output stream is connected.
        ProcessPipeMode stdout_mode = ProcessPipeMode::inherit;
        //! How the child's standard error stream is connected.
        ProcessPipeMode stderr_mode = ProcessPipeMode::inherit;
        //! If `true`, redirects the child's standard error to the same destination as standard output
        //! and ignores @ref stderr_mode.
        bool merge_stderr_to_stdout = false;
    };

    //! Describes how a child process terminated.
    struct ProcessExitStatus
    {
        //! The exit code returned by the process, or `128 + signal` when terminated by a POSIX signal.
        i32 exit_code = 0;
        //! The POSIX signal number that terminated the process, or `0` if not signaled.
        i32 signal = 0;
        //! `true` if the process was terminated by a POSIX signal, `false` otherwise.
        bool signaled = false;

        //! Returns `true` if the process exited normally rather than being terminated by a signal.
        constexpr bool exited_normally() const { return !signaled; }
    };

    //! Stores the exit status and captured streams returned by @ref run_process.
    struct ProcessOutput
    {
        //! The exit status of the completed child process.
        ProcessExitStatus status;
        //! Bytes captured from standard output when @ref ProcessDesc::stdout_mode is @ref ProcessPipeMode::pipe.
        Blob stdout_data;
        //! Bytes captured from standard error when @ref ProcessDesc::stderr_mode is @ref ProcessPipeMode::pipe
        //! and @ref ProcessDesc::merge_stderr_to_stdout is `false`.
        Blob stderr_data;
    };

    //! @interface IProcess
    //! Represents a spawned child process.
    struct [[Luna::interface("{cea881bd-b8bb-466b-8a72-e9811039b487}")]] IProcess : virtual Interface
    {
        //! Gets the operating system process identifier of the child process.
        virtual u64 get_id() = 0;

        //! Waits for the child process to exit.
        //! @param[in] timeout_milliseconds Maximum wait time in milliseconds, or `U32_MAX` to wait indefinitely.
        //! @return Returns the cached exit status on success, or @ref E_TIMEOUT if the timeout expires before exit.
        virtual R<ProcessExitStatus> wait(u32 timeout_milliseconds = U32_MAX) = 0;

        //! Forcibly terminates the child process if it has not already exited.
        virtual RV terminate() = 0;

        //! Gets the writable standard input pipe stream, or `nullptr` if not piped or already closed.
        virtual IStream* get_stdin() = 0;

        //! Gets the readable standard output pipe stream, or `nullptr` if not piped or already closed.
        virtual IStream* get_stdout() = 0;

        //! Gets the readable standard error pipe stream, or `nullptr` if not piped or already closed.
        virtual IStream* get_stderr() = 0;

        //! Closes the parent's end of the child's standard input pipe immediately.
        virtual void close_stdin() = 0;

        //! Closes the parent's end of the child's standard output pipe immediately.
        virtual void close_stdout() = 0;

        //! Closes the parent's end of the child's standard error pipe immediately.
        virtual void close_stderr() = 0;
    };

    //! Spawns a new child process.
    //! @param[in] desc Process creation options.
    //! @return Returns the spawned process object, or a failure code such as @ref E_BAD_ARGUMENTS or @ref E_NOT_SUPPORTED.
    LUNA_RUNTIME_API R<Ref<IProcess>> new_process(const ProcessDesc& desc);

    //! Spawns a child process, optionally feeds `stdin_data`, captures piped `stdout`/`stderr` concurrently
    //! without deadlocking on full pipe buffers, and waits for completion.
    //! @param[in] desc Process creation options. If `stdin_data` is non-empty, `stdin_mode` is treated as
    //! @ref ProcessPipeMode::pipe.
    //! @param[in] timeout_milliseconds Maximum time to wait for completion, or `U32_MAX` to wait indefinitely.
    //! On timeout, the child process is terminated and @ref E_TIMEOUT is returned.
    //! @param[in] stdin_data Optional raw bytes written to the child's standard input before closing it.
    //! @return Returns the child exit status and captured output buffers on success, or a failure result code.
    LUNA_RUNTIME_API R<ProcessOutput> run_process(
        const ProcessDesc& desc,
        u32 timeout_milliseconds = U32_MAX,
        Span<const byte_t> stdin_data = {});

    //! Gets the operating system process identifier of the current process.
    LUNA_RUNTIME_API u64 get_current_process_id();

    //! @}
}
