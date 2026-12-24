/*!
* This file is a portion of LunaSDK.
* For conditions of distribution and use, see the disclaimer
* and license in LICENSE.txt
*
* @file Process.cpp
* @author JXMaster
* @date 2026/12/24
*/
#include "../../../Platform/Windows/MiniWin.hpp"
#include "../Process.hpp"
#include "../../../Algorithm.hpp"
#include "../../../Unicode.hpp"
#include "../../../Vector.hpp"
#include "ErrCode.hpp"
#include "Utils.hpp"

namespace Luna
{
    namespace Platform
    {
        namespace
        {
            static DWORD clamp_io_size(usize size)
            {
                return size > (usize)MAXDWORD ? MAXDWORD : (DWORD)size;
            }

            static void append_quoted_windows_arg(String16& cmdline, const String16& arg)
            {
                bool needs_quotes = arg.empty();
                if(!needs_quotes)
                {
                    for(c16 ch : arg)
                    {
                        if(ch == L' ' || ch == L'\t' || ch == L'\n' || ch == L'\v' || ch == L'"')
                        {
                            needs_quotes = true;
                            break;
                        }
                    }
                }
                if(!needs_quotes)
                {
                    cmdline.append(arg);
                    return;
                }
                cmdline.push_back(L'"');
                usize i = 0;
                while(i < arg.size())
                {
                    usize backslashes = 0;
                    while(i < arg.size() && arg[i] == L'\\')
                    {
                        ++backslashes;
                        ++i;
                    }
                    if(i == arg.size())
                    {
                        for(usize b = 0; b < backslashes * 2; ++b) cmdline.push_back(L'\\');
                        break;
                    }
                    if(arg[i] == L'"')
                    {
                        for(usize b = 0; b < backslashes * 2 + 1; ++b) cmdline.push_back(L'\\');
                        cmdline.push_back(L'"');
                    }
                    else
                    {
                        for(usize b = 0; b < backslashes; ++b) cmdline.push_back(L'\\');
                        cmdline.push_back(arg[i]);
                    }
                    ++i;
                }
                cmdline.push_back(L'"');
            }

            static c16 ascii_upper(c16 ch)
            {
                return (ch >= L'a' && ch <= L'z') ? (c16)(ch - (L'a' - L'A')) : ch;
            }

            static bool equal_case_insensitive_w(const String16& lhs, const String16& rhs)
            {
                if(lhs.size() != rhs.size()) return false;
                for(usize i = 0; i < lhs.size(); ++i)
                {
                    if(ascii_upper(lhs[i]) != ascii_upper(rhs[i])) return false;
                }
                return true;
            }

            static bool less_case_insensitive_w(const String16& lhs, const String16& rhs)
            {
                usize min_len = lhs.size() < rhs.size() ? lhs.size() : rhs.size();
                for(usize i = 0; i < min_len; ++i)
                {
                    c16 a = ascii_upper(lhs[i]);
                    c16 b = ascii_upper(rhs[i]);
                    if(a != b) return a < b;
                }
                return lhs.size() < rhs.size();
            }

            struct EnvPair
            {
                String16 key;
                String16 value;
            };

            static void upsert_env_pair(Vector<EnvPair>& env_list, const String16& key, const String16& value)
            {
                for(auto& pair : env_list)
                {
                    if(equal_case_insensitive_w(pair.key, key))
                    {
                        pair.key = key;
                        pair.value = value;
                        return;
                    }
                }
                env_list.push_back({key, value});
            }

            static void erase_env_pair(Vector<EnvPair>& env_list, const String16& key)
            {
                for(usize i = 0; i < env_list.size(); ++i)
                {
                    if(equal_case_insensitive_w(env_list[i].key, key))
                    {
                        env_list.erase(env_list.begin() + i);
                        return;
                    }
                }
            }

            static Vector<wchar_t> build_windows_environment_block(const ProcessDesc& desc)
            {
                Vector<EnvPair> entries;
                if(!desc.clear_environment)
                {
                    LPWCH block = ::GetEnvironmentStringsW();
                    if(block)
                    {
                        const wchar_t* cursor = block;
                        while(*cursor)
                        {
                            const wchar_t* start = cursor;
                            while(*cursor) ++cursor;
                            usize len = (usize)(cursor - start);
                            ++cursor;
                            // Skip internal Windows drive-directory entries like "=C:=C:\..."
                            if(len == 0 || start[0] == L'=') continue;
                            const wchar_t* eq = start;
                            while(eq < start + len && *eq != L'=') ++eq;
                            if(eq == start + len) continue;
                            String16 key(reinterpret_cast<const c16*>(start), (usize)(eq - start));
                            String16 val(reinterpret_cast<const c16*>(eq + 1), (usize)((start + len) - (eq + 1)));
                            upsert_env_pair(entries, key, val);
                        }
                        ::FreeEnvironmentStringsW(block);
                    }
                }
                for(const ProcessEnvEntry& entry : desc.environment)
                {
                    String16 key;
                    utf8_to_utf16_str(key, entry.name);
                    if(entry.value == nullptr)
                    {
                        erase_env_pair(entries, key);
                    }
                    else
                    {
                        String16 val;
                        utf8_to_utf16_str(val, entry.value);
                        upsert_env_pair(entries, key, val);
                    }
                }
                sort(entries.begin(), entries.end(), [](const EnvPair& a, const EnvPair& b)
                {
                    return less_case_insensitive_w(a.key, b.key);
                });
                Vector<wchar_t> block;
                for(const auto& pair : entries)
                {
                    for(c16 ch : pair.key) block.push_back((wchar_t)ch);
                    block.push_back(L'=');
                    for(c16 ch : pair.value) block.push_back((wchar_t)ch);
                    block.push_back(L'\0');
                }
                if(block.empty())
                {
                    block.push_back(L'\0');
                }
                block.push_back(L'\0');
                return block;
            }

            static HANDLE open_null_handle(bool writable)
            {
                SECURITY_ATTRIBUTES sa = {};
                sa.nLength = sizeof(sa);
                sa.bInheritHandle = TRUE;
                DWORD access = writable ? GENERIC_WRITE : GENERIC_READ;
                HANDLE handle = ::CreateFileW(
                    L"NUL",
                    access,
                    FILE_SHARE_READ | FILE_SHARE_WRITE,
                    &sa,
                    OPEN_EXISTING,
                    FILE_ATTRIBUTE_NORMAL,
                    nullptr);
                return handle == INVALID_HANDLE_VALUE ? nullptr : handle;
            }

            static HANDLE duplicate_inheritable(HANDLE source)
            {
                if(!source || source == INVALID_HANDLE_VALUE) return nullptr;
                HANDLE dup = nullptr;
                if(!::DuplicateHandle(
                    ::GetCurrentProcess(),
                    source,
                    ::GetCurrentProcess(),
                    &dup,
                    0,
                    TRUE,
                    DUPLICATE_SAME_ACCESS))
                {
                    return nullptr;
                }
                return dup;
            }

            static void add_unique_handle(Vector<HANDLE>& list, HANDLE handle)
            {
                if(!handle || handle == INVALID_HANDLE_VALUE) return;
                for(HANDLE existing : list)
                {
                    if(existing == handle) return;
                }
                list.push_back(handle);
            }

            static void safe_close_handle(HANDLE& handle)
            {
                if(handle && handle != INVALID_HANDLE_VALUE)
                {
                    ::CloseHandle(handle);
                    handle = nullptr;
                }
            }

            static bool make_pipe(HANDLE& out_read, HANDLE& out_write, bool parent_writes)
            {
                SECURITY_ATTRIBUTES sa = {};
                sa.nLength = sizeof(sa);
                sa.bInheritHandle = TRUE;
                if(!::CreatePipe(&out_read, &out_write, &sa, 0))
                {
                    return false;
                }
                HANDLE parent_end = parent_writes ? out_write : out_read;
                if(!::SetHandleInformation(parent_end, HANDLE_FLAG_INHERIT, 0))
                {
                    safe_close_handle(out_read);
                    safe_close_handle(out_write);
                    return false;
                }
                return true;
            }
        }

        Result read_process_pipe(ProcessPipe& pipe, void* buffer, usize size, usize* read_bytes)
        {
            if(read_bytes) *read_bytes = 0;
            if(!size) return Result::success;
            HANDLE handle = (HANDLE)pipe.m_handle;
            if(!handle || handle == INVALID_HANDLE_VALUE) return Result::bad_file;
            DWORD actual = 0;
            if(!::ReadFile(handle, buffer, clamp_io_size(size), &actual, nullptr))
            {
                DWORD err = ::GetLastError();
                if(err == ERROR_BROKEN_PIPE || err == ERROR_HANDLE_EOF) return Result::success;
                return translate_last_error(err);
            }
            if(read_bytes) *read_bytes = (usize)actual;
            return Result::success;
        }

        Result write_process_pipe(ProcessPipe& pipe, const void* buffer, usize size, usize* write_bytes)
        {
            if(write_bytes) *write_bytes = 0;
            if(!size) return Result::success;
            HANDLE handle = (HANDLE)pipe.m_handle;
            if(!handle || handle == INVALID_HANDLE_VALUE) return Result::bad_file;
            DWORD actual = 0;
            if(!::WriteFile(handle, buffer, clamp_io_size(size), &actual, nullptr))
            {
                DWORD err = ::GetLastError();
                if(err == ERROR_BROKEN_PIPE || err == ERROR_NO_DATA) return Result::bad_pipe;
                return translate_last_error(err);
            }
            if(write_bytes) *write_bytes = (usize)actual;
            return Result::success;
        }

        void close_process_pipe(ProcessPipe& pipe)
        {
            HANDLE handle = (HANDLE)pipe.m_handle;
            safe_close_handle(handle);
            pipe.m_handle = nullptr;
            pipe.m_writable = false;
        }

        Result spawn_process(
            const ProcessDesc& desc,
            Process& out_process,
            ProcessPipe& out_stdin,
            ProcessPipe& out_stdout,
            ProcessPipe& out_stderr)
        {
            String16 exe_w;
            utf8_to_utf16_str(exe_w, desc.executable);

            String16 cmdline;
            append_quoted_windows_arg(cmdline, exe_w);
            for(const c8* arg : desc.arguments)
            {
                String16 arg_w;
                utf8_to_utf16_str(arg_w, arg);
                cmdline.push_back(L' ');
                append_quoted_windows_arg(cmdline, arg_w);
            }
            Vector<wchar_t> cmdline_buf(cmdline.size() + 1, 0);
            memcpy(cmdline_buf.data(), cmdline.c_str(), cmdline.size() * sizeof(wchar_t));

            String16 cwd_w;
            const wchar_t* cwd_ptr = nullptr;
            if(desc.working_directory && desc.working_directory[0])
            {
                utf8_to_utf16_str(cwd_w, desc.working_directory);
                cwd_ptr = reinterpret_cast<const wchar_t*>(cwd_w.c_str());
            }

            Vector<wchar_t> env_block;
            LPVOID env_ptr = nullptr;
            DWORD creation_flags = 0;
            if(desc.clear_environment || !desc.environment.empty())
            {
                env_block = build_windows_environment_block(desc);
                env_ptr = env_block.data();
                creation_flags |= CREATE_UNICODE_ENVIRONMENT;
            }

            const bool redirect =
                desc.stdin_mode != ProcessPipeMode::inherit ||
                desc.stdout_mode != ProcessPipeMode::inherit ||
                desc.stderr_mode != ProcessPipeMode::inherit ||
                desc.merge_stderr_to_stdout;

            HANDLE stdin_parent = nullptr;
            HANDLE stdin_child = nullptr;
            HANDLE stdout_parent = nullptr;
            HANDLE stdout_child = nullptr;
            HANDLE stderr_parent = nullptr;
            HANDLE stderr_child = nullptr;
            HANDLE owned_stdin_child = nullptr;
            HANDLE owned_stdout_child = nullptr;
            HANDLE owned_stderr_child = nullptr;

            auto cleanup_pipes = [&]()
            {
                safe_close_handle(owned_stdin_child);
                safe_close_handle(owned_stdout_child);
                safe_close_handle(owned_stderr_child);
                safe_close_handle(stdin_parent);
                safe_close_handle(stdout_parent);
                safe_close_handle(stderr_parent);
            };

            if(redirect)
            {
                if(desc.stdin_mode == ProcessPipeMode::pipe)
                {
                    if(!make_pipe(stdin_child, stdin_parent, true))
                    {
                        DWORD err = ::GetLastError();
                        cleanup_pipes();
                        return translate_last_error(err);
                    }
                    owned_stdin_child = stdin_child;
                }
                else if(desc.stdin_mode == ProcessPipeMode::null)
                {
                    stdin_child = open_null_handle(false);
                    if(!stdin_child)
                    {
                        DWORD err = ::GetLastError();
                        cleanup_pipes();
                        return translate_last_error(err);
                    }
                    owned_stdin_child = stdin_child;
                }
                else
                {
                    owned_stdin_child = duplicate_inheritable(::GetStdHandle(STD_INPUT_HANDLE));
                    stdin_child = owned_stdin_child;
                }

                if(desc.stdout_mode == ProcessPipeMode::pipe)
                {
                    if(!make_pipe(stdout_parent, stdout_child, false))
                    {
                        DWORD err = ::GetLastError();
                        cleanup_pipes();
                        return translate_last_error(err);
                    }
                    owned_stdout_child = stdout_child;
                }
                else if(desc.stdout_mode == ProcessPipeMode::null)
                {
                    stdout_child = open_null_handle(true);
                    if(!stdout_child)
                    {
                        DWORD err = ::GetLastError();
                        cleanup_pipes();
                        return translate_last_error(err);
                    }
                    owned_stdout_child = stdout_child;
                }
                else
                {
                    owned_stdout_child = duplicate_inheritable(::GetStdHandle(STD_OUTPUT_HANDLE));
                    stdout_child = owned_stdout_child;
                }

                if(desc.merge_stderr_to_stdout)
                {
                    stderr_child = stdout_child;
                }
                else if(desc.stderr_mode == ProcessPipeMode::pipe)
                {
                    if(!make_pipe(stderr_parent, stderr_child, false))
                    {
                        DWORD err = ::GetLastError();
                        cleanup_pipes();
                        return translate_last_error(err);
                    }
                    owned_stderr_child = stderr_child;
                }
                else if(desc.stderr_mode == ProcessPipeMode::null)
                {
                    stderr_child = open_null_handle(true);
                    if(!stderr_child)
                    {
                        DWORD err = ::GetLastError();
                        cleanup_pipes();
                        return translate_last_error(err);
                    }
                    owned_stderr_child = stderr_child;
                }
                else
                {
                    owned_stderr_child = duplicate_inheritable(::GetStdHandle(STD_ERROR_HANDLE));
                    stderr_child = owned_stderr_child;
                }
            }

            STARTUPINFOEXW si = {};
            si.StartupInfo.cb = sizeof(STARTUPINFOEXW);
            Vector<byte_t> attr_buffer;
            Vector<HANDLE> inherit_handles;
            BOOL inherit_flag = FALSE;

            if(redirect)
            {
                si.StartupInfo.dwFlags |= STARTF_USESTDHANDLES;
                si.StartupInfo.hStdInput = stdin_child;
                si.StartupInfo.hStdOutput = stdout_child;
                si.StartupInfo.hStdError = stderr_child;

                add_unique_handle(inherit_handles, stdin_child);
                add_unique_handle(inherit_handles, stdout_child);
                add_unique_handle(inherit_handles, stderr_child);

                if(!inherit_handles.empty())
                {
                    SIZE_T attr_size = 0;
                    ::InitializeProcThreadAttributeList(nullptr, 1, 0, &attr_size);
                    attr_buffer.resize(attr_size, 0);
                    si.lpAttributeList = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(attr_buffer.data());
                    if(!::InitializeProcThreadAttributeList(si.lpAttributeList, 1, 0, &attr_size))
                    {
                        DWORD err = ::GetLastError();
                        cleanup_pipes();
                        return translate_last_error(err);
                    }
                    if(!::UpdateProcThreadAttribute(
                        si.lpAttributeList,
                        0,
                        PROC_THREAD_ATTRIBUTE_HANDLE_LIST,
                        inherit_handles.data(),
                        inherit_handles.size() * sizeof(HANDLE),
                        nullptr,
                        nullptr))
                    {
                        DWORD err = ::GetLastError();
                        ::DeleteProcThreadAttributeList(si.lpAttributeList);
                        cleanup_pipes();
                        return translate_last_error(err);
                    }
                    inherit_flag = TRUE;
                    creation_flags |= EXTENDED_STARTUPINFO_PRESENT;
                }
            }

            PROCESS_INFORMATION pi = {};
            BOOL created = ::CreateProcessW(
                nullptr,
                cmdline_buf.data(),
                nullptr,
                nullptr,
                inherit_flag,
                creation_flags,
                env_ptr,
                cwd_ptr,
                &si.StartupInfo,
                &pi);
            DWORD create_err = created ? ERROR_SUCCESS : ::GetLastError();

            if(si.lpAttributeList)
            {
                ::DeleteProcThreadAttributeList(si.lpAttributeList);
            }

            safe_close_handle(owned_stdin_child);
            safe_close_handle(owned_stdout_child);
            safe_close_handle(owned_stderr_child);

            if(!created)
            {
                safe_close_handle(stdin_parent);
                safe_close_handle(stdout_parent);
                safe_close_handle(stderr_parent);
                return translate_last_error(create_err);
            }

            ::CloseHandle(pi.hThread);
            out_process.m_handle = pi.hProcess;
            out_process.m_id = (u64)pi.dwProcessId;
            out_process.m_exited = false;
            out_process.m_status = {};

            if(stdin_parent)
            {
                out_stdin.m_handle = stdin_parent;
                out_stdin.m_writable = true;
            }
            if(stdout_parent)
            {
                out_stdout.m_handle = stdout_parent;
                out_stdout.m_writable = false;
            }
            if(stderr_parent)
            {
                out_stderr.m_handle = stderr_parent;
                out_stderr.m_writable = false;
            }
            return Result::success;
        }

        Result wait_process(Process& process, u32 timeout_milliseconds, ProcessExitStatus& out_status)
        {
            if(process.m_exited)
            {
                out_status = process.m_status;
                return Result::success;
            }
            HANDLE handle = (HANDLE)process.m_handle;
            if(!handle || handle == INVALID_HANDLE_VALUE) return Result::bad_arguments;
            DWORD timeout = timeout_milliseconds == U32_MAX ? INFINITE : timeout_milliseconds;
            DWORD wait_res = ::WaitForSingleObject(handle, timeout);
            if(wait_res == WAIT_TIMEOUT)
            {
                return Result::timeout;
            }
            if(wait_res != WAIT_OBJECT_0)
            {
                return translate_last_error(::GetLastError());
            }
            DWORD exit_code = 0;
            if(!::GetExitCodeProcess(handle, &exit_code))
            {
                return translate_last_error(::GetLastError());
            }
            process.m_status.exit_code = static_cast<i32>(exit_code);
            process.m_status.signal = 0;
            process.m_status.signaled = false;
            process.m_exited = true;
            out_status = process.m_status;
            return Result::success;
        }

        Result terminate_process(Process& process)
        {
            if(process.m_exited) return Result::success;
            HANDLE handle = (HANDLE)process.m_handle;
            if(!handle || handle == INVALID_HANDLE_VALUE) return Result::bad_arguments;
            if(!::TerminateProcess(handle, 1))
            {
                DWORD err = ::GetLastError();
                if(err == ERROR_ACCESS_DENIED)
                {
                    DWORD exit_code = 0;
                    if(::GetExitCodeProcess(handle, &exit_code) && exit_code != STILL_ACTIVE)
                    {
                        return Result::success;
                    }
                }
                return translate_last_error(err);
            }
            return Result::success;
        }

        void close_process(Process& process)
        {
            HANDLE handle = (HANDLE)process.m_handle;
            safe_close_handle(handle);
            process.m_handle = nullptr;
            process.m_id = 0;
        }

        u64 get_current_process_id()
        {
            return (u64)::GetCurrentProcessId();
        }
    }
}
