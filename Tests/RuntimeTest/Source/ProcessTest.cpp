/*!
* This file is a portion of LunaSDK.
* For conditions of distribution and use, see the disclaimer
* and license in LICENSE.txt
*
* @file ProcessTest.cpp
* @author JXMaster
* @date 2026/12/24
*/
#include "TestCommon.hpp"
#include <Luna/Runtime/Environment.hpp>
#include <Luna/Runtime/File.hpp>
#include <Luna/Runtime/Guid.hpp>
#include <Luna/Runtime/Path.hpp>
#include <Luna/Runtime/Process.hpp>
#include <Luna/Runtime/StdIO.hpp>
#include <Luna/Runtime/Thread.hpp>
#include <Luna/Runtime/Time.hpp>
#include <cstdlib>
#include <cstring>

#ifdef LUNA_PLATFORM_WINDOWS
#include <Luna/Runtime/Platform/Windows/MiniWin.hpp>
#include <shellapi.h>
#include <Luna/Runtime/Unicode.hpp>
#pragma comment(lib, "Shell32.lib")
#endif

namespace Luna
{
    namespace
    {
        void write_all_std(bool to_stderr, const void* data, usize size)
        {
            const byte_t* ptr = static_cast<const byte_t*>(data);
            usize offset = 0;
            while(offset < size)
            {
                usize written = 0;
                RV r = to_stderr
                    ? write_standard_error(ptr + offset, size - offset, &written)
                    : write_standard_output(ptr + offset, size - offset, &written);
                lupanic_if_failed(r);
                luassert_always(written > 0);
                offset += written;
            }
        }

        String blob_to_string(const Blob& blob)
        {
            return String(reinterpret_cast<const c8*>(blob.data()), blob.size());
        }

        String get_self_exe()
        {
            const c8* path = get_process_path();
            lutest(path && path[0]);
            String result(path);
            release_process_path(path);
            return result;
        }
    }

    int run_process_child_mode(int argc, const char* argv[])
    {
        if(argc < 3) return 2;
        const char* mode = argv[2];
        if(strcmp(mode, "exit") == 0)
        {
            return argc >= 4 ? atoi(argv[3]) : 0;
        }
        lupanic_if_failed(Luna::init());
        int exit_code = 0;
        if(strcmp(mode, "echo-args") == 0)
        {
#ifdef LUNA_PLATFORM_WINDOWS
            int wargc = 0;
            LPWSTR* wargv = ::CommandLineToArgvW(::GetCommandLineW(), &wargc);
            luassert_always(wargv != nullptr);
            for(int i = 3; i < wargc; ++i)
            {
                String utf8;
                utf16_to_utf8_str(utf8, reinterpret_cast<const c16*>(wargv[i]));
                if(!utf8.empty())
                {
                    write_all_std(false, utf8.data(), utf8.size());
                }
                c8 nul = '\0';
                write_all_std(false, &nul, 1);
            }
            ::LocalFree(wargv);
#else
            for(int i = 3; i < argc; ++i)
            {
                write_all_std(false, argv[i], strlen(argv[i]));
                c8 nul = '\0';
                write_all_std(false, &nul, 1);
            }
#endif
        }
        else if(strcmp(mode, "echo-cwd") == 0)
        {
            const c8* cwd = get_current_dir();
            write_all_std(false, cwd, strlen(cwd));
            release_current_dir(cwd);
        }
        else if(strcmp(mode, "echo-env") == 0)
        {
            for(int i = 3; i < argc; ++i)
            {
                const c8* val = get_environment_variable(argv[i]);
                String line;
                line.append(argv[i]);
                line.push_back('=');
                if(val)
                {
                    line.append("SET:");
                    line.append(val);
                    release_environment_variable_string(val);
                }
                else
                {
                    line.append("UNSET");
                }
                line.push_back('\n');
                write_all_std(false, line.data(), line.size());
            }
        }
        else if(strcmp(mode, "pipe-io") == 0)
        {
            Vector<byte_t> input;
            byte_t buf[4096];
            for(;;)
            {
                usize read_bytes = 0;
                lupanic_if_failed(read_standard_input(buf, sizeof(buf), &read_bytes));
                if(read_bytes == 0) break;
                input.insert(input.end(), buf, buf + read_bytes);
            }
            Vector<byte_t> out_big(90000, (byte_t)'O');
            Vector<byte_t> err_big(90000, (byte_t)'E');
            if(!input.empty())
            {
                write_all_std(false, input.data(), input.size());
                write_all_std(false, "\n", 1);
            }
            write_all_std(false, out_big.data(), out_big.size());
            write_all_std(true, err_big.data(), err_big.size());
        }
        else if(strcmp(mode, "merge-io") == 0)
        {
            const c8* out_msg = "OUT;";
            const c8* err_msg = "ERR;";
            write_all_std(false, out_msg, strlen(out_msg));
            write_all_std(true, err_msg, strlen(err_msg));
        }
        else if(strcmp(mode, "sleep") == 0)
        {
            sleep(30000);
        }
        else if(strcmp(mode, "assert-fail") == 0)
        {
            set_assert_dialog_enabled(false);
            luassert_always(false);
        }
        else
        {
            exit_code = 3;
        }
        Luna::close();
        return exit_code;
    }

    void process_test()
    {
        lutest(get_current_process_id() != 0);

        // Validation.
        ProcessDesc invalid;
        lutest(new_process(invalid).errcode() == E_BAD_ARGUMENTS);
        lutest(run_process(invalid).errcode() == E_BAD_ARGUMENTS);

        String exe = get_self_exe();

        // Exit codes (0 and 42).
        {
            const c8* args0[] = { "--process-child", "exit", "0" };
            ProcessDesc desc;
            desc.executable = exe.c_str();
            desc.arguments = { args0, 3 };
            auto r = run_process(desc, 10000);
            lupanic_if_failed(r);
            lutest(r.get().status.exited_normally());
            lutest(r.get().status.exit_code == 0);

            const c8* args42[] = { "--process-child", "exit", "42" };
            desc.arguments = { args42, 3 };
            r = run_process(desc, 10000);
            lupanic_if_failed(r);
            lutest(r.get().status.exited_normally());
            lutest(r.get().status.exit_code == 42);
        }

        // Argument quoting (spaces, quotes, backslashes, empty arg, UTF-8).
        {
            const c8* expected[] = {
                "simple",
                "hello world",
                "quote \"inside\" here",
                "trailing\\slash\\",
                "slash\\\"quote",
                "",
                "\xE4\xB8\xAD\xE6\x96\x87 arg"
            };
            const c8* args[] = {
                "--process-child", "echo-args",
                expected[0], expected[1], expected[2], expected[3], expected[4], expected[5], expected[6]
            };
            ProcessDesc desc;
            desc.executable = exe.c_str();
            desc.arguments = { args, 9 };
            desc.stdout_mode = ProcessPipeMode::pipe;
            desc.stderr_mode = ProcessPipeMode::pipe;
            auto r = run_process(desc, 10000);
            lupanic_if_failed(r);
            lutest(r.get().status.exit_code == 0);
            lutest(r.get().stderr_data.empty());
            const c8* data = reinterpret_cast<const c8*>(r.get().stdout_data.data());
            usize size = r.get().stdout_data.size();
            usize pos = 0;
            for(const c8* exp : expected)
            {
                lutest(pos < size);
                usize exp_len = strlen(exp);
                lutest(pos + exp_len < size);
                lutest(memcmp(data + pos, exp, exp_len) == 0);
                lutest(data[pos + exp_len] == '\0');
                pos += exp_len + 1;
            }
            lutest(pos == size);
        }

        // Working directory.
        {
            const c8* temp_dir = get_temp_dir();
            lutest(temp_dir && temp_dir[0]);
            Path work_dir(temp_dir);
            release_temp_dir(temp_dir);
            auto uuid = new_uuid_v4();
            lupanic_if_failed(uuid);
            c8 guid[GUID_STRING_LENGTH + 1] = {};
            lupanic_if_failed(encode_guid(uuid.get(), guid, GUID_STRING_LENGTH));
            String work_name("LunaProcessTest_");
            work_name.append(guid);
            work_dir.push_back(work_name);
            String work_dir_str = work_dir.encode(PathSeparator::system_preferred);
            lupanic_if_failed(create_dir_recursive(work_dir_str.c_str()));

            const c8* args[] = { "--process-child", "echo-cwd" };
            ProcessDesc desc;
            desc.executable = exe.c_str();
            desc.arguments = { args, 2 };
            desc.working_directory = work_dir_str.c_str();
            desc.stdout_mode = ProcessPipeMode::pipe;
            auto r = run_process(desc, 10000);
            auto _cleanup = delete_file_recursive(work_dir_str.c_str());
            lupanic_if_failed(r);
            lutest(r.get().status.exit_code == 0);
            Path actual_cwd(blob_to_string(r.get().stdout_data));
            lutest(actual_cwd == work_dir);
        }

        // Environment inheritance, override, removal, and clear_environment.
        {
            lupanic_if_failed(set_environment_variable("LUNA_PROC_KEEP", "kept"));
            lupanic_if_failed(set_environment_variable("LUNA_PROC_OVERRIDE", "old"));
            lupanic_if_failed(set_environment_variable("LUNA_PROC_REMOVE", "gone"));

            const c8* args[] = {
                "--process-child", "echo-env",
                "LUNA_PROC_KEEP", "LUNA_PROC_OVERRIDE", "LUNA_PROC_REMOVE", "LUNA_PROC_ADDED"
            };
            ProcessEnvEntry overrides[] = {
                { "LUNA_PROC_OVERRIDE", "new" },
                { "LUNA_PROC_REMOVE", nullptr },
                { "LUNA_PROC_ADDED", "added" },
            };
            ProcessDesc desc;
            desc.executable = exe.c_str();
            desc.arguments = { args, 6 };
            desc.environment = { overrides, 3 };
            desc.stdout_mode = ProcessPipeMode::pipe;
            auto r = run_process(desc, 10000);
            lupanic_if_failed(r);
            lutest(r.get().status.exit_code == 0);
            String out = blob_to_string(r.get().stdout_data);
            lutest(out.compare("LUNA_PROC_KEEP=SET:kept\nLUNA_PROC_OVERRIDE=SET:new\nLUNA_PROC_REMOVE=UNSET\nLUNA_PROC_ADDED=SET:added\n") == 0);

            desc.clear_environment = true;
            ProcessEnvEntry minimal[] = {
                { "LUNA_PROC_ADDED", "only" },
            };
            desc.environment = { minimal, 1 };
            r = run_process(desc, 10000);
            lupanic_if_failed(r);
            lutest(r.get().status.exit_code == 0);
            out = blob_to_string(r.get().stdout_data);
            lutest(out.compare("LUNA_PROC_KEEP=UNSET\nLUNA_PROC_OVERRIDE=UNSET\nLUNA_PROC_REMOVE=UNSET\nLUNA_PROC_ADDED=SET:only\n") == 0);

            lupanic_if_failed(remove_environment_variable("LUNA_PROC_KEEP"));
            lupanic_if_failed(remove_environment_variable("LUNA_PROC_OVERRIDE"));
            lupanic_if_failed(remove_environment_variable("LUNA_PROC_REMOVE"));
        }

        // Large bidirectional pipes (must not deadlock on OS pipe buffers).
        {
            const c8* args[] = { "--process-child", "pipe-io" };
            const c8* input_text = "stdin-payload-12345";
            ProcessDesc desc;
            desc.executable = exe.c_str();
            desc.arguments = { args, 2 };
            desc.stdin_mode = ProcessPipeMode::pipe;
            desc.stdout_mode = ProcessPipeMode::pipe;
            desc.stderr_mode = ProcessPipeMode::pipe;
            auto r = run_process(desc, 15000, { reinterpret_cast<const byte_t*>(input_text), strlen(input_text) });
            lupanic_if_failed(r);
            lutest(r.get().status.exit_code == 0);
            String out = blob_to_string(r.get().stdout_data);
            String err = blob_to_string(r.get().stderr_data);
            lutest(out.size() == strlen(input_text) + 1 + 90000);
            lutest(memcmp(out.data(), input_text, strlen(input_text)) == 0);
            lutest(out[strlen(input_text)] == '\n');
            lutest(out[strlen(input_text) + 1] == 'O');
            lutest(out.back() == 'O');
            lutest(err.size() == 90000);
            lutest(err[0] == 'E' && err.back() == 'E');
        }

        // Merging stderr into stdout.
        {
            const c8* args[] = { "--process-child", "merge-io" };
            ProcessDesc desc;
            desc.executable = exe.c_str();
            desc.arguments = { args, 2 };
            desc.stdout_mode = ProcessPipeMode::pipe;
            desc.stderr_mode = ProcessPipeMode::pipe;
            desc.merge_stderr_to_stdout = true;
            auto r = run_process(desc, 10000);
            lupanic_if_failed(r);
            lutest(r.get().status.exit_code == 0);
            lutest(r.get().stderr_data.empty());
            String out = blob_to_string(r.get().stdout_data);
            lutest(out.find("OUT;") != String::npos);
            lutest(out.find("ERR;") != String::npos);
        }

        // Timeout terminates child cleanly.
        {
            const c8* args[] = { "--process-child", "sleep" };
            ProcessDesc desc;
            desc.executable = exe.c_str();
            desc.arguments = { args, 2 };
            desc.stdout_mode = ProcessPipeMode::null;
            desc.stderr_mode = ProcessPipeMode::null;
            u64 start = get_ticks();
            auto r = run_process(desc, 200);
            f64 elapsed_ms = ((f64)(get_ticks() - start) / get_ticks_per_second()) * 1000.0;
            lutest(r.errcode() == E_TIMEOUT);
            lutest(elapsed_ms < 5000.0);
        }

        // Non-interactive assert failure in child process (no modal dialog, stderr captured).
        {
            const c8* args[] = { "--process-child", "assert-fail" };
            ProcessDesc desc;
            desc.executable = exe.c_str();
            desc.arguments = { args, 2 };
            desc.stdout_mode = ProcessPipeMode::pipe;
            desc.stderr_mode = ProcessPipeMode::pipe;
            auto r = run_process(desc, 10000);
            lupanic_if_failed(r);
            lutest(r.get().status.signaled || r.get().status.exit_code != 0);
            String err = blob_to_string(r.get().stderr_data);
            lutest(err.find("Assertion Failed") != String::npos);
        }
    }
}
