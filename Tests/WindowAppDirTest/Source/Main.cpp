/*!
* This file is a portion of LunaSDK.
* For conditions of distribution and use, see the disclaimer
* and license in LICENSE.txt
*
* @file Main.cpp
* @author JXMaster
* @date 2026/12/24
*/
#include <Luna/Runtime/File.hpp>
#include <Luna/Runtime/Guid.hpp>
#include <Luna/Runtime/Module.hpp>
#include <Luna/Runtime/Runtime.hpp>
#include <Luna/Runtime/String.hpp>
#include <Luna/Runtime/Thread.hpp>
#include <Luna/Runtime/Unicode.hpp>
#include <Luna/Runtime/Vector.hpp>
#include <Luna/VFS/NativeFileSystem.hpp>
#include <Luna/VFS/VFS.hpp>
#include <Luna/Test/WindowMain.hpp>
#include <Luna/Window/Application.hpp>
#include <Luna/Window/Window.hpp>
#include <cstdio>
#include <cstring>

#if defined(LUNA_PLATFORM_WINDOWS)
#include <Luna/Runtime/Platform/Windows/MiniWin.hpp>
#include <ShlObj.h>
#include <KnownFolders.h>
#pragma comment(lib, "Shell32.lib")
#pragma comment(lib, "Ole32.lib")
#endif

using namespace Luna;

#define lutest luexpect_true

namespace
{
    template <typename _Ty>
    _Ty must(R<_Ty> result)
    {
        lupanic_if_failed(result);
        return move(result.get());
    }

    String make_uuid_string()
    {
        Guid guid = must(new_uuid_v4());
        c8 buf[GUID_STRING_LENGTH + 1] = {};
        lupanic_if_failed(encode_guid(guid, buf, GUID_STRING_LENGTH));
        return String(buf);
    }

    String make_prefixed_name(const c8* prefix, const String& suffix)
    {
        String result(prefix);
        result.append(suffix);
        return result;
    }

    void expect_not_found(const Path& path)
    {
        auto attr = get_file_attribute(path.encode(PathSeparator::system_preferred).c_str());
        lutest(failed(attr));
        lutest(unwrap_errcode(attr.errcode()) == E_NOT_FOUND);
    }

    void expect_file_contents(const c8* vfs_path, const c8* expected)
    {
        auto file = must(VFS::open_file(vfs_path, FileOpenFlag::read, FileCreationMode::open_existing));
        usize expected_len = strlen(expected);
        lutest(file->get_size() == expected_len);
        Vector<c8> buf(expected_len + 1, 0);
        usize read_bytes = 0;
        lupanic_if_failed(file->read(buf.data(), expected_len, &read_bytes));
        lutest(read_bytes == expected_len);
        lutest(memcmp(buf.data(), expected, expected_len) == 0);
    }

    void write_vfs_text(const c8* vfs_path, const c8* text)
    {
        auto file = must(VFS::open_file(vfs_path, FileOpenFlag::write, FileCreationMode::create_always));
        usize len = strlen(text);
        usize written = 0;
        lupanic_if_failed(file->write(text, len, &written));
        lutest(written == len);
        file->flush();
    }

#if defined(LUNA_PLATFORM_WINDOWS)
    struct EnvVarGuard
    {
        const wchar_t* name;
        bool was_set = false;
        Vector<wchar_t> old_value;

        explicit EnvVarGuard(const wchar_t* var_name) : name(var_name)
        {
            DWORD needed = ::GetEnvironmentVariableW(name, nullptr, 0);
            if(needed > 0)
            {
                was_set = true;
                old_value.resize(static_cast<usize>(needed), 0);
                DWORD actual = ::GetEnvironmentVariableW(name, old_value.data(), needed);
                lutest(actual > 0 && actual < needed);
            }
            else
            {
                lutest(::GetLastError() == ERROR_ENVVAR_NOT_FOUND);
            }
        }

        void set(const wchar_t* value) const
        {
            BOOL ok_set = ::SetEnvironmentVariableW(name, value);
            lutest(ok_set != FALSE);
        }

        ~EnvVarGuard()
        {
            if(was_set)
            {
                ::SetEnvironmentVariableW(name, old_value.data());
            }
            else
            {
                ::SetEnvironmentVariableW(name, nullptr);
            }
        }
    };

    Path windows_full_path(const wchar_t* raw_path)
    {
        Vector<wchar_t> buf(MAX_PATH + 1, 0);
        for(;;)
        {
            DWORD written = ::GetFullPathNameW(raw_path, static_cast<DWORD>(buf.size()), buf.data(), nullptr);
            lutest(written != 0);
            if(written >= static_cast<DWORD>(buf.size()))
            {
                buf.resize(static_cast<usize>(written) + 1, 0);
                continue;
            }
            break;
        }
        String utf8;
        utf16_to_utf8_str(utf8, reinterpret_cast<const c16*>(buf.data()));
        return Path(utf8);
    }

    Path windows_expected_data_dir()
    {
        PWSTR wpath = nullptr;
        HRESULT hr = ::SHGetKnownFolderPath(FOLDERID_LocalAppData, KF_FLAG_DONT_VERIFY, nullptr, &wpath);
        lutest(SUCCEEDED(hr) && wpath != nullptr);
        String utf8;
        utf16_to_utf8_str(utf8, reinterpret_cast<const c16*>(wpath));
        ::CoTaskMemFree(wpath);
        return Path(utf8);
    }

    Path windows_expected_cache_dir()
    {
        Vector<wchar_t> buf(MAX_PATH + 1, 0);
        for(;;)
        {
            DWORD written = ::GetTempPathW(static_cast<DWORD>(buf.size()), buf.data());
            lutest(written != 0);
            if(written >= static_cast<DWORD>(buf.size()))
            {
                buf.resize(static_cast<usize>(written) + 1, 0);
                continue;
            }
            break;
        }
        return windows_full_path(buf.data());
    }

    void test_windows_query_only_and_overrides(const Path& original_cache_base, const String& app_id)
    {
        EnvVarGuard tmp_guard(L"TMP");
        EnvVarGuard temp_guard(L"TEMP");

        // Non-existent nested Unicode path: verify exact resolution with <app_id> without creating directories.
        String id = make_uuid_string();
        String test_dir_name = make_prefixed_name("LunaAppDirTest_", id);
        Path unicode_target = original_cache_base;
        unicode_target.push_back(test_dir_name);
        unicode_target.push_back("\xE6\xB5\x8B\xE8\xAF\x95\xE7\x9B\xAE\xE5\xBD\x95"); // U+6D4B U+8BD5 U+76EE U+5F55 in UTF-8
        unicode_target.push_back("nested");
        String unicode_str = unicode_target.encode(PathSeparator::system_preferred);
        String16 unicode_wstr;
        utf8_to_utf16_str(unicode_wstr, unicode_str.c_str());

        tmp_guard.set(reinterpret_cast<const wchar_t*>(unicode_wstr.c_str()));
        temp_guard.set(reinterpret_cast<const wchar_t*>(unicode_wstr.c_str()));

        Path expected_unicode = unicode_target;
        expected_unicode.push_back(app_id);

        Path resolved_unicode = must(Window::get_application_cache_dir());
        lutest(test_flags(resolved_unicode.flags(), PathFlag::absolute));
        lutest(resolved_unicode == expected_unicode);
        expect_not_found(expected_unicode);
        expect_not_found(unicode_target);

        Path unicode_parent = original_cache_base;
        unicode_parent.push_back(test_dir_name);
        expect_not_found(unicode_parent);

        // Relative non-existent TMP/TEMP path: verify normalization to absolute + <app_id> without creating it.
        String rel_name = make_prefixed_name("LunaAppDirRel_", id);
        String16 rel_wstr;
        utf8_to_utf16_str(rel_wstr, rel_name.c_str());

        tmp_guard.set(reinterpret_cast<const wchar_t*>(rel_wstr.c_str()));
        temp_guard.set(reinterpret_cast<const wchar_t*>(rel_wstr.c_str()));

        const c8* cwd = get_current_dir();
        lutest(cwd != nullptr);
        Path expected_rel(cwd);
        release_current_dir(cwd);
        expected_rel.push_back(rel_name);
        Path expected_rel_app = expected_rel;
        expected_rel_app.push_back(app_id);

        Path resolved_rel = must(Window::get_application_cache_dir());
        lutest(test_flags(resolved_rel.flags(), PathFlag::absolute));
        lutest(resolved_rel == expected_rel_app);
        expect_not_found(expected_rel_app);
        expect_not_found(expected_rel);
    }

    void test_unconfigured_child_process()
    {
        const c8* proc_path = get_process_path();
        lutest(proc_path != nullptr);
        String exe_path(proc_path);
        release_process_path(proc_path);

        String cmd_line("\"");
        cmd_line.append(exe_path);
        cmd_line.append("\" --unconfigured");

        String16 exe_wstr;
        utf8_to_utf16_str(exe_wstr, exe_path.c_str());
        String16 cmd_wstr;
        utf8_to_utf16_str(cmd_wstr, cmd_line.c_str());

        Vector<wchar_t> cmd_buf(cmd_wstr.size() + 1, 0);
        memcpy(cmd_buf.data(), cmd_wstr.c_str(), cmd_wstr.size() * sizeof(wchar_t));

        STARTUPINFOW si{};
        si.cb = sizeof(si);
        PROCESS_INFORMATION pi{};
        BOOL created = ::CreateProcessW(
            reinterpret_cast<const wchar_t*>(exe_wstr.c_str()),
            cmd_buf.data(),
            nullptr,
            nullptr,
            FALSE,
            0,
            nullptr,
            nullptr,
            &si,
            &pi);
        lutest(created != FALSE);

        DWORD wait_res = ::WaitForSingleObject(pi.hProcess, 30000);
        lutest(wait_res == WAIT_OBJECT_0);
        DWORD exit_code = 1;
        lutest(::GetExitCodeProcess(pi.hProcess, &exit_code) != FALSE);
        ::CloseHandle(pi.hThread);
        ::CloseHandle(pi.hProcess);
        lutest(exit_code == 0);
    }
#endif

    void test_invalid_identifiers()
    {
        const c8* invalid_ids[] = {
            ".",
            "..",
            "a/b",
            "a\\b",
            "foo:bar",
            "bad*name",
            "bad?name",
            "bad\"name",
            "bad<name",
            "bad>name",
            "bad|name",
            "trailing.",
            "trailing ",
            " leading",
            "CON",
            "prn",
            "Aux.app",
            "nul",
            "COM1",
            "lpt9.test",
            "\x01ctrl",
            "\xFF\xFE"
        };

        for(const c8* bad_id : invalid_ids)
        {
            Window::StartupParams params;
            params.name = "WindowAppDirTest";
            params.identifier = bad_id;
            Window::set_startup_params(params);
            RV r = init_module(module_window());
            lutest(failed(r));
            lutest(unwrap_errcode(r.errcode()) == E_BAD_ARGUMENTS);
            lutest(strstr(explain(r.errcode()), "Invalid application identifier") != nullptr);
        }

        String too_long;
        too_long.resize(256, 'a');
        Window::StartupParams params;
        params.name = "WindowAppDirTest";
        params.identifier = too_long.c_str();
        Window::set_startup_params(params);
        RV r = init_module(module_window());
        lutest(failed(r));
        lutest(unwrap_errcode(r.errcode()) == E_BAD_ARGUMENTS);
        lutest(strstr(explain(r.errcode()), "Invalid application identifier") != nullptr);
    }

    struct ThreadCheckState
    {
        Path data_dir;
        Path cache_dir;
        bool ok = false;
    };

    void thread_query_proc(void* userdata)
    {
        auto& state = *static_cast<ThreadCheckState*>(userdata);
        auto data = Window::get_application_data_dir();
        auto cache = Window::get_application_cache_dir();
        if(succeeded(data) && succeeded(cache))
        {
            state.data_dir = move(data.get());
            state.cache_dir = move(cache.get());
            state.ok = true;
        }
    }

    struct TempDirCleanup
    {
        Path dir;
        Vector<Path> files;
        const c8* mount_path = nullptr;
        bool created = false;

        ~TempDirCleanup()
        {
            if(mount_path)
            {
                auto _ = VFS::unmount(mount_path);
            }
            for(const auto& file : files)
            {
                auto _ = delete_file(file.encode(PathSeparator::system_preferred).c_str());
            }
            if(created)
            {
                auto _ = delete_file(dir.encode(PathSeparator::system_preferred).c_str());
            }
        }
    };

    void test_direct_vfs_roundtrip(const Path& data_dir, const Path& cache_dir)
    {
        // Mount the returned application-dedicated directories directly without adding an app subdirectory.
        TempDirCleanup data_cleanup;
        data_cleanup.dir = data_dir;
        String data_native = data_cleanup.dir.encode(PathSeparator::system_preferred);
        lupanic_if_failed(create_dir(data_native.c_str()));
        data_cleanup.created = true;

        TempDirCleanup cache_cleanup;
        cache_cleanup.dir = cache_dir;
        String cache_native = cache_cleanup.dir.encode(PathSeparator::system_preferred);
        lupanic_if_failed(create_dir(cache_native.c_str()));
        cache_cleanup.created = true;

        {
            auto data_fs = must(VFS::new_native_file_system(data_native.c_str()));
            lupanic_if_failed(VFS::mount(data_fs.get(), "/AppData"));
            data_cleanup.mount_path = "/AppData";

            auto cache_fs = must(VFS::new_native_file_system(cache_native.c_str()));
            lupanic_if_failed(VFS::mount(cache_fs.get(), "/AppCache"));
            cache_cleanup.mount_path = "/AppCache";

            Path data_file = data_cleanup.dir;
            data_file.push_back("config.txt");
            data_cleanup.files.push_back(data_file);

            Path cache_file = cache_cleanup.dir;
            cache_file.push_back("cache.bin");
            cache_cleanup.files.push_back(cache_file);

            const c8* config_text = "user_config=1";
            const c8* cache_text = "cached_bytes_42";
            write_vfs_text("/AppData/config.txt", config_text);
            write_vfs_text("/AppCache/cache.bin", cache_text);

            expect_file_contents("/AppData/config.txt", config_text);
            expect_file_contents("/AppCache/cache.bin", cache_text);

            Name resolved_native = must(VFS::get_native_path("/AppData/config.txt"));
            lutest(Path(resolved_native.c_str()) == data_file);

            lupanic_if_failed(VFS::unmount("/AppCache"));
            cache_cleanup.mount_path = nullptr;
            lupanic_if_failed(VFS::unmount("/AppData"));
            data_cleanup.mount_path = nullptr;
        }

        for(const auto& file : data_cleanup.files)
        {
            lupanic_if_failed(delete_file(file.encode(PathSeparator::system_preferred).c_str()));
        }
        data_cleanup.files.clear();
        for(const auto& file : cache_cleanup.files)
        {
            lupanic_if_failed(delete_file(file.encode(PathSeparator::system_preferred).c_str()));
        }
        cache_cleanup.files.clear();

        lupanic_if_failed(delete_file(data_native.c_str()));
        data_cleanup.created = false;
        lupanic_if_failed(delete_file(cache_native.c_str()));
        cache_cleanup.created = false;

        expect_not_found(data_cleanup.dir);
        expect_not_found(cache_cleanup.dir);
    }

    void run_unconfigured_test()
    {
        lupanic_if_failed(add_modules({module_window()}));
        lupanic_if_failed(init_modules());
        lutest(strcmp(Window::get_app_identifier(), "") == 0);
#if defined(LUNA_PLATFORM_DESKTOP)
        lutest(unwrap_errcode(Window::get_application_data_dir().errcode()) == E_NOT_CONFIGURED);
        lutest(unwrap_errcode(Window::get_application_cache_dir().errcode()) == E_NOT_CONFIGURED);
#endif
    }

    void run_tests()
    {
        // Calling before Window module initialization must return E_BAD_CALLING_TIME.
        lutest(Window::get_application_data_dir().errcode() == E_BAD_CALLING_TIME);
        lutest(Window::get_application_cache_dir().errcode() == E_BAD_CALLING_TIME);

        lupanic_if_failed(add_modules({module_window(), module_vfs()}));

        // Invalid identifiers must be rejected before platform_init().
        test_invalid_identifiers();

        String app_id = make_prefixed_name("com.lunasdk.WindowAppDirTest.", make_uuid_string());
        {
            // Pass a temporary copy to ensure Window owns its identifier string.
            String transient_id(app_id);
            Window::StartupParams params;
            params.name = "WindowAppDirTest";
            params.identifier = transient_id.c_str();
            Window::set_startup_params(params);
            lupanic_if_failed(init_modules());
        }

        lutest(strcmp(Window::get_app_identifier(), app_id.c_str()) == 0);

        Path data_dir = must(Window::get_application_data_dir());
        Path cache_dir = must(Window::get_application_cache_dir());

        lutest(test_flags(data_dir.flags(), PathFlag::absolute));
        lutest(test_flags(cache_dir.flags(), PathFlag::absolute));
        lutest(data_dir != cache_dir);

#if defined(LUNA_PLATFORM_DESKTOP)
        lutest(data_dir.size() > 0 && data_dir.back() == Name(app_id.c_str()));
        lutest(cache_dir.size() > 0 && cache_dir.back() == Name(app_id.c_str()));
#endif

#if defined(LUNA_PLATFORM_WINDOWS)
        lutest(!data_dir.root().empty());
        lutest(!cache_dir.root().empty());
        Path expected_data_base = windows_expected_data_dir();
        Path expected_cache_base = windows_expected_cache_dir();
        Path expected_data = expected_data_base;
        expected_data.push_back(app_id);
        Path expected_cache = expected_cache_base;
        expected_cache.push_back(app_id);
        lutest(data_dir == expected_data);
        lutest(cache_dir == expected_cache);
        expect_not_found(data_dir);
        expect_not_found(cache_dir);
        test_windows_query_only_and_overrides(expected_cache_base, app_id);
#endif

        // Thread safety: querying from a worker thread must match the main thread.
        ThreadCheckState thread_state;
        Ref<IThread> worker = must(new_thread(thread_query_proc, &thread_state, "WindowAppDirWorker"));
        worker->wait();
        worker.reset();
        lutest(thread_state.ok);
        lutest(thread_state.data_dir == data_dir);
        lutest(thread_state.cache_dir == cache_dir);

        test_direct_vfs_roundtrip(data_dir, cache_dir);

#if defined(LUNA_PLATFORM_WINDOWS)
        test_unconfigured_child_process();
#endif
    }
}

LUNA_TEST_EX(WindowAppDir, ApplicationDirectories, { .tags = "window", .runtime_policy = ::Luna::Test::RuntimePolicy::manual })
{
    lurequire_ok(Luna::init());
    run_tests();
    Luna::close();
}

int luna_main(int argc, const char* argv[])
{
    if(argc >= 2 && strcmp(argv[1], "--unconfigured") == 0)
    {
        lupanic_if_failed(Luna::init());
        run_unconfigured_test();
        Luna::close();
        return 0;
    }
    Test::RunConfig config;
    config.suite_name = "WindowAppDirTest";
    return Test::run_tests(argc, argv, config);
}
