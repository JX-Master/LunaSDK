/*!
* This file is a portion of LunaSDK.
* For conditions of distribution and use, see the disclaimer
* and license in LICENSE.txt
*
* @file Process.cpp
* @author JXMaster
* @date 2026/12/24
*/
#include "../Process.hpp"
#include "Errno.hpp"
#include "../../../Algorithm.hpp"
#include "../../../String.hpp"
#include "../../../Time.hpp"
#include "../../../Vector.hpp"

#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <pthread.h>
#include <signal.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

extern char** environ;

namespace Luna
{
    namespace Platform
    {
        namespace
        {
            static usize clamp_io_size(usize size)
            {
                return size > (usize)SSIZE_MAX ? (usize)SSIZE_MAX : size;
            }

            static void safe_close_fd(int& fd)
            {
                if(fd >= 0)
                {
                    ::close(fd);
                    fd = -1;
                }
            }

#if !defined(LUNA_PLATFORM_IOS)
            static bool set_cloexec(int fd)
            {
                int flags = ::fcntl(fd, F_GETFD);
                if(flags < 0) return false;
                return ::fcntl(fd, F_SETFD, flags | FD_CLOEXEC) == 0;
            }

            static bool clear_cloexec(int fd)
            {
                int flags = ::fcntl(fd, F_GETFD);
                if(flags < 0) return false;
                return ::fcntl(fd, F_SETFD, flags & ~FD_CLOEXEC) == 0;
            }

            static bool make_cloexec_pipe(int fds[2])
            {
                fds[0] = -1;
                fds[1] = -1;
                if(::pipe(fds) != 0) return false;
                if(!set_cloexec(fds[0]) || !set_cloexec(fds[1]))
                {
                    safe_close_fd(fds[0]);
                    safe_close_fd(fds[1]);
                    return false;
                }
                return true;
            }

            static int open_null_fd(bool writable)
            {
                int fd = ::open("/dev/null", writable ? O_WRONLY : O_RDONLY);
                if(fd >= 0)
                {
                    if(!set_cloexec(fd))
                    {
                        ::close(fd);
                        return -1;
                    }
                }
                return fd;
            }

            static bool dup_child_fd(int src_fd, int target_fd)
            {
                if(src_fd == target_fd)
                {
                    return clear_cloexec(target_fd);
                }
                while(::dup2(src_fd, target_fd) < 0)
                {
                    if(errno != EINTR) return false;
                }
                return true;
            }

            static void write_exec_error(int fd, int err)
            {
                ssize_t ignored = ::write(fd, &err, sizeof(err));
                (void)ignored;
            }

            static String resolve_executable_in_path(const c8* executable)
            {
                if(strchr(executable, '/'))
                {
                    return String(executable);
                }
                const char* path_env = ::getenv("PATH");
                if(!path_env || !path_env[0])
                {
                    return String(executable);
                }
                const char* cursor = path_env;
                while(*cursor)
                {
                    const char* sep = strchr(cursor, ':');
                    usize len = sep ? (usize)(sep - cursor) : strlen(cursor);
                    String candidate;
                    if(len > 0)
                    {
                        candidate.assign(cursor, len);
                        if(candidate.back() != '/') candidate.push_back('/');
                    }
                    else
                    {
                        candidate.assign("./");
                    }
                    candidate.append(executable);
                    struct stat st;
                    if(::stat(candidate.c_str(), &st) == 0 && !S_ISDIR(st.st_mode) && ::access(candidate.c_str(), X_OK) == 0)
                    {
                        return candidate;
                    }
                    if(!sep) break;
                    cursor = sep + 1;
                }
                return String(executable);
            }

            static Vector<String> build_posix_env_strings(const ProcessDesc& desc)
            {
                Vector<String> keys;
                Vector<String> values;
                auto upsert = [&](const c8* key, usize key_len, const c8* val)
                {
                    for(usize i = 0; i < keys.size(); ++i)
                    {
                        if(keys[i].size() == key_len && memcmp(keys[i].data(), key, key_len) == 0)
                        {
                            values[i] = val;
                            return;
                        }
                    }
                    keys.emplace_back(key, key_len);
                    values.emplace_back(val);
                };
                auto erase = [&](const c8* key, usize key_len)
                {
                    for(usize i = 0; i < keys.size(); ++i)
                    {
                        if(keys[i].size() == key_len && memcmp(keys[i].data(), key, key_len) == 0)
                        {
                            keys.erase(keys.begin() + i);
                            values.erase(values.begin() + i);
                            return;
                        }
                    }
                };
                if(!desc.clear_environment && environ)
                {
                    for(char** env = environ; *env; ++env)
                    {
                        const char* eq = strchr(*env, '=');
                        if(!eq || eq == *env) continue;
                        upsert(*env, (usize)(eq - *env), eq + 1);
                    }
                }
                for(const ProcessEnvEntry& entry : desc.environment)
                {
                    usize key_len = strlen(entry.name);
                    if(entry.value == nullptr)
                    {
                        erase(entry.name, key_len);
                    }
                    else
                    {
                        upsert(entry.name, key_len, entry.value);
                    }
                }
                Vector<String> env_strings;
                env_strings.reserve(keys.size());
                for(usize i = 0; i < keys.size(); ++i)
                {
                    String line;
                    line.append(keys[i]);
                    line.push_back('=');
                    line.append(values[i]);
                    env_strings.push_back(move(line));
                }
                return env_strings;
            }
#endif
        }

        Result read_process_pipe(ProcessPipe& pipe, void* buffer, usize size, usize* read_bytes)
        {
            if(read_bytes) *read_bytes = 0;
            if(!size) return Result::success;
            if(pipe.m_fd < 0) return Result::bad_file;
            ssize_t res;
            do
            {
                res = ::read(pipe.m_fd, buffer, clamp_io_size(size));
            } while(res < 0 && errno == EINTR);
            if(res < 0) return encode_errno(errno);
            if(read_bytes) *read_bytes = (usize)res;
            return Result::success;
        }

        Result write_process_pipe(ProcessPipe& pipe, const void* buffer, usize size, usize* write_bytes)
        {
            if(write_bytes) *write_bytes = 0;
            if(!size) return Result::success;
            if(pipe.m_fd < 0) return Result::bad_file;

            sigset_t signal_set;
            sigemptyset(&signal_set);
            sigaddset(&signal_set, SIGPIPE);

            sigset_t old_signal_set;
            int mask_result = pthread_sigmask(SIG_BLOCK, &signal_set, &old_signal_set);
            if(mask_result) return encode_errno(mask_result);

            sigset_t pending_signals;
            if(sigpending(&pending_signals) != 0)
            {
                int pending_error = errno;
                pthread_sigmask(SIG_SETMASK, &old_signal_set, nullptr);
                return encode_errno(pending_error);
            }
            bool sigpipe_was_pending = sigismember(&pending_signals, SIGPIPE) == 1;

            ssize_t result;
            do
            {
                result = ::write(pipe.m_fd, buffer, clamp_io_size(size));
            } while(result < 0 && errno == EINTR);
            int write_error = result < 0 ? errno : 0;
            int signal_error = 0;
            if(write_error == EPIPE && !sigpipe_was_pending)
            {
                if(sigpending(&pending_signals) != 0)
                {
                    signal_error = errno;
                }
                else if(sigismember(&pending_signals, SIGPIPE) == 1)
                {
                    int received_signal = 0;
                    signal_error = sigwait(&signal_set, &received_signal);
                }
            }

            int restore_result = pthread_sigmask(SIG_SETMASK, &old_signal_set, nullptr);
            if(result >= 0 && write_bytes) *write_bytes = (usize)result;
            if(signal_error) return encode_errno(signal_error);
            if(restore_result) return encode_errno(restore_result);
            if(result < 0) return encode_errno(write_error);
            return Result::success;
        }

        void close_process_pipe(ProcessPipe& pipe)
        {
            safe_close_fd(pipe.m_fd);
            pipe.m_writable = false;
        }

        Result spawn_process(
            const ProcessDesc& desc,
            Process& out_process,
            ProcessPipe& out_stdin,
            ProcessPipe& out_stdout,
            ProcessPipe& out_stderr)
        {
#if defined(LUNA_PLATFORM_IOS)
            (void)desc;
            (void)out_process;
            (void)out_stdin;
            (void)out_stdout;
            (void)out_stderr;
            return Result::not_supported;
#else
            const bool custom_env = desc.clear_environment || !desc.environment.empty();
            String resolved_exe = custom_env ? resolve_executable_in_path(desc.executable) : String(desc.executable);
            Vector<String> arg_storage;
            arg_storage.reserve(desc.arguments.size() + 1);
            arg_storage.emplace_back(desc.executable);
            for(const c8* arg : desc.arguments)
            {
                arg_storage.emplace_back(arg);
            }
            Vector<char*> argv;
            argv.reserve(arg_storage.size() + 1);
            for(String& s : arg_storage)
            {
                argv.push_back(const_cast<char*>(s.c_str()));
            }
            argv.push_back(nullptr);

            Vector<String> env_storage;
            Vector<char*> envp;
            if(custom_env)
            {
                env_storage = build_posix_env_strings(desc);
                envp.reserve(env_storage.size() + 1);
                for(String& s : env_storage)
                {
                    envp.push_back(const_cast<char*>(s.c_str()));
                }
                envp.push_back(nullptr);
            }

            const char* cwd_ptr = (desc.working_directory && desc.working_directory[0]) ? desc.working_directory : nullptr;

            int exec_err_pipe[2] = { -1, -1 };
            int stdin_pipe[2] = { -1, -1 };
            int stdout_pipe[2] = { -1, -1 };
            int stderr_pipe[2] = { -1, -1 };
            int null_in_fd = -1;
            int null_out_fd = -1;
            int null_err_fd = -1;

            auto cleanup_all = [&]()
            {
                safe_close_fd(exec_err_pipe[0]);
                safe_close_fd(exec_err_pipe[1]);
                safe_close_fd(stdin_pipe[0]);
                safe_close_fd(stdin_pipe[1]);
                safe_close_fd(stdout_pipe[0]);
                safe_close_fd(stdout_pipe[1]);
                safe_close_fd(stderr_pipe[0]);
                safe_close_fd(stderr_pipe[1]);
                safe_close_fd(null_in_fd);
                safe_close_fd(null_out_fd);
                safe_close_fd(null_err_fd);
            };

            if(!make_cloexec_pipe(exec_err_pipe))
            {
                int err = errno;
                cleanup_all();
                return encode_errno(err);
            }
            if(desc.stdin_mode == ProcessPipeMode::pipe)
            {
                if(!make_cloexec_pipe(stdin_pipe)) { int err = errno; cleanup_all(); return encode_errno(err); }
            }
            else if(desc.stdin_mode == ProcessPipeMode::null)
            {
                null_in_fd = open_null_fd(false);
                if(null_in_fd < 0) { int err = errno; cleanup_all(); return encode_errno(err); }
            }
            if(desc.stdout_mode == ProcessPipeMode::pipe)
            {
                if(!make_cloexec_pipe(stdout_pipe)) { int err = errno; cleanup_all(); return encode_errno(err); }
            }
            else if(desc.stdout_mode == ProcessPipeMode::null)
            {
                null_out_fd = open_null_fd(true);
                if(null_out_fd < 0) { int err = errno; cleanup_all(); return encode_errno(err); }
            }
            if(!desc.merge_stderr_to_stdout)
            {
                if(desc.stderr_mode == ProcessPipeMode::pipe)
                {
                    if(!make_cloexec_pipe(stderr_pipe)) { int err = errno; cleanup_all(); return encode_errno(err); }
                }
                else if(desc.stderr_mode == ProcessPipeMode::null)
                {
                    null_err_fd = open_null_fd(true);
                    if(null_err_fd < 0) { int err = errno; cleanup_all(); return encode_errno(err); }
                }
            }

            pid_t pid = ::fork();
            if(pid < 0)
            {
                int err = errno;
                cleanup_all();
                return encode_errno(err);
            }
            if(pid == 0)
            {
                // Child process: execute async-signal-safe operations only.
                if(desc.stdin_mode == ProcessPipeMode::pipe)
                {
                    if(!dup_child_fd(stdin_pipe[0], STDIN_FILENO)) { write_exec_error(exec_err_pipe[1], errno); _exit(127); }
                }
                else if(desc.stdin_mode == ProcessPipeMode::null)
                {
                    if(!dup_child_fd(null_in_fd, STDIN_FILENO)) { write_exec_error(exec_err_pipe[1], errno); _exit(127); }
                }
                if(desc.stdout_mode == ProcessPipeMode::pipe)
                {
                    if(!dup_child_fd(stdout_pipe[1], STDOUT_FILENO)) { write_exec_error(exec_err_pipe[1], errno); _exit(127); }
                }
                else if(desc.stdout_mode == ProcessPipeMode::null)
                {
                    if(!dup_child_fd(null_out_fd, STDOUT_FILENO)) { write_exec_error(exec_err_pipe[1], errno); _exit(127); }
                }
                if(desc.merge_stderr_to_stdout)
                {
                    if(!dup_child_fd(STDOUT_FILENO, STDERR_FILENO)) { write_exec_error(exec_err_pipe[1], errno); _exit(127); }
                }
                else if(desc.stderr_mode == ProcessPipeMode::pipe)
                {
                    if(!dup_child_fd(stderr_pipe[1], STDERR_FILENO)) { write_exec_error(exec_err_pipe[1], errno); _exit(127); }
                }
                else if(desc.stderr_mode == ProcessPipeMode::null)
                {
                    if(!dup_child_fd(null_err_fd, STDERR_FILENO)) { write_exec_error(exec_err_pipe[1], errno); _exit(127); }
                }
                if(cwd_ptr && ::chdir(cwd_ptr) != 0)
                {
                    write_exec_error(exec_err_pipe[1], errno);
                    _exit(127);
                }
                if(custom_env)
                {
                    ::execve(resolved_exe.c_str(), argv.data(), envp.data());
                }
                else
                {
                    ::execvp(resolved_exe.c_str(), argv.data());
                }
                write_exec_error(exec_err_pipe[1], errno);
                _exit(127);
            }

            // Parent process.
            safe_close_fd(exec_err_pipe[1]);
            safe_close_fd(stdin_pipe[0]);
            safe_close_fd(stdout_pipe[1]);
            safe_close_fd(stderr_pipe[1]);
            safe_close_fd(null_in_fd);
            safe_close_fd(null_out_fd);
            safe_close_fd(null_err_fd);

            int child_err = 0;
            usize err_read = 0;
            while(err_read < sizeof(child_err))
            {
                ssize_t n = ::read(exec_err_pipe[0], reinterpret_cast<byte_t*>(&child_err) + err_read, sizeof(child_err) - err_read);
                if(n > 0)
                {
                    err_read += (usize)n;
                }
                else if(n < 0 && errno == EINTR)
                {
                    continue;
                }
                else
                {
                    break;
                }
            }
            safe_close_fd(exec_err_pipe[0]);

            if(err_read == sizeof(child_err))
            {
                int st = 0;
                while(::waitpid(pid, &st, 0) < 0 && errno == EINTR) {}
                cleanup_all();
                return encode_errno(child_err);
            }

            out_process.m_pid = (i64)pid;
            out_process.m_exited = false;
            out_process.m_status = {};

            if(stdin_pipe[1] >= 0)
            {
                out_stdin.m_fd = stdin_pipe[1];
                out_stdin.m_writable = true;
            }
            if(stdout_pipe[0] >= 0)
            {
                out_stdout.m_fd = stdout_pipe[0];
                out_stdout.m_writable = false;
            }
            if(stderr_pipe[0] >= 0)
            {
                out_stderr.m_fd = stderr_pipe[0];
                out_stderr.m_writable = false;
            }
            return Result::success;
#endif
        }

        static void decode_wait_status(int st, ProcessExitStatus& out_status)
        {
            if(WIFEXITED(st))
            {
                out_status.exit_code = WEXITSTATUS(st);
                out_status.signal = 0;
                out_status.signaled = false;
            }
            else if(WIFSIGNALED(st))
            {
                out_status.signal = WTERMSIG(st);
                out_status.exit_code = 128 + out_status.signal;
                out_status.signaled = true;
            }
            else
            {
                out_status.exit_code = -1;
                out_status.signal = 0;
                out_status.signaled = false;
            }
        }

        Result wait_process(Process& process, u32 timeout_milliseconds, ProcessExitStatus& out_status)
        {
            if(process.m_exited)
            {
                out_status = process.m_status;
                return Result::success;
            }
            if(process.m_pid < 0) return Result::bad_arguments;
            pid_t pid = (pid_t)process.m_pid;
            int st = 0;
            if(timeout_milliseconds == U32_MAX)
            {
                pid_t r;
                do
                {
                    r = ::waitpid(pid, &st, 0);
                } while(r < 0 && errno == EINTR);
                if(r < 0) return encode_errno(errno);
            }
            else if(timeout_milliseconds == 0)
            {
                pid_t r = ::waitpid(pid, &st, WNOHANG);
                if(r == 0) return Result::timeout;
                if(r < 0) return encode_errno(errno);
            }
            else
            {
                u64 deadline = get_ticks() + (u64)(get_ticks_per_second() * ((f64)timeout_milliseconds / 1000.0));
                for(;;)
                {
                    pid_t r = ::waitpid(pid, &st, WNOHANG);
                    if(r == pid) break;
                    if(r < 0)
                    {
                        if(errno == EINTR) continue;
                        return encode_errno(errno);
                    }
                    if(get_ticks() >= deadline)
                    {
                        return Result::timeout;
                    }
                    ::usleep(1000);
                }
            }
            decode_wait_status(st, process.m_status);
            process.m_exited = true;
            out_status = process.m_status;
            return Result::success;
        }

        Result terminate_process(Process& process)
        {
            if(process.m_exited) return Result::success;
            if(process.m_pid < 0) return Result::bad_arguments;
            if(::kill((pid_t)process.m_pid, SIGKILL) != 0)
            {
                if(errno == ESRCH) return Result::success;
                return encode_errno(errno);
            }
            return Result::success;
        }

        void close_process(Process& process)
        {
            process.m_pid = -1;
        }

        u64 get_current_process_id()
        {
            return (u64)::getpid();
        }
    }
}
