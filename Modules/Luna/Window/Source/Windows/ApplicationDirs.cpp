/*!
* This file is a portion of LunaSDK.
* For conditions of distribution and use, see the disclaimer
* and license in LICENSE.txt
*
* @file ApplicationDirs.cpp
* @author JXMaster
* @date 2026/12/24
*/
#include <Luna/Runtime/PlatformDefines.hpp>
#define LUNA_WINDOW_API LUNA_EXPORT
#include "../Window.hpp"
#include <Luna/Runtime/String.hpp>
#include <Luna/Runtime/Unicode.hpp>
#include <Luna/Runtime/Vector.hpp>
#include <Luna/Runtime/Platform/Windows/MiniWin.hpp>
#include <ShlObj.h>
#include <KnownFolders.h>

#pragma comment(lib, "Shell32.lib")
#pragma comment(lib, "Ole32.lib")

namespace Luna
{
    namespace Window
    {
        static R<Path> make_absolute_path_from_utf16(const wchar_t* wpath, const c8* api_name)
        {
            if(!wpath || !wpath[0])
            {
                return set_error(E_BAD_PLATFORM_CALL, "%s returned an empty path.", api_name);
            }
            String utf8;
            utf16_to_utf8_str(utf8, reinterpret_cast<const c16*>(wpath));
            if(utf8.empty())
            {
                return set_error(E_BAD_PLATFORM_CALL, "%s returned an invalid path string.", api_name);
            }
            Path result(utf8);
            if(!test_flags(result.flags(), PathFlag::absolute))
            {
                return set_error(E_BAD_PLATFORM_CALL, "%s did not return an absolute path.", api_name);
            }
            return result;
        }

        static R<Path> normalize_windows_full_path(const wchar_t* raw_path)
        {
            if(!raw_path || !raw_path[0])
            {
                return set_error(E_BAD_PLATFORM_CALL, "GetTempPathW returned an empty path.");
            }
            Vector<wchar_t> full_buf(MAX_PATH + 1, 0);
            for(;;)
            {
                DWORD written = ::GetFullPathNameW(raw_path, static_cast<DWORD>(full_buf.size()), full_buf.data(), nullptr);
                if(written == 0)
                {
                    DWORD err = ::GetLastError();
                    return set_error(E_BAD_PLATFORM_CALL, "GetFullPathNameW failed with error %lu.", static_cast<unsigned long>(err));
                }
                if(written >= static_cast<DWORD>(full_buf.size()))
                {
                    full_buf.resize(static_cast<usize>(written) + 1, 0);
                    continue;
                }
                break;
            }
            return make_absolute_path_from_utf16(full_buf.data(), "GetFullPathNameW");
        }

        R<Path> platform_get_application_data_dir()
        {
            PWSTR wpath = nullptr;
            HRESULT hr = ::SHGetKnownFolderPath(FOLDERID_LocalAppData, KF_FLAG_DONT_VERIFY, nullptr, &wpath);
            if(FAILED(hr) || !wpath)
            {
                if(wpath) ::CoTaskMemFree(wpath);
                return set_error(E_BAD_PLATFORM_CALL,
                    "SHGetKnownFolderPath(FOLDERID_LocalAppData) failed with HRESULT 0x%08lX.",
                    static_cast<unsigned long>(hr));
            }
            auto result = make_absolute_path_from_utf16(wpath, "SHGetKnownFolderPath(FOLDERID_LocalAppData)");
            ::CoTaskMemFree(wpath);
            return result;
        }

        R<Path> platform_get_application_cache_dir()
        {
            Vector<wchar_t> temp_buf(MAX_PATH + 1, 0);
            for(;;)
            {
                DWORD written = ::GetTempPathW(static_cast<DWORD>(temp_buf.size()), temp_buf.data());
                if(written == 0)
                {
                    DWORD err = ::GetLastError();
                    return set_error(E_BAD_PLATFORM_CALL, "GetTempPathW failed with error %lu.", static_cast<unsigned long>(err));
                }
                if(written >= static_cast<DWORD>(temp_buf.size()))
                {
                    temp_buf.resize(static_cast<usize>(written) + 1, 0);
                    continue;
                }
                break;
            }
            return normalize_windows_full_path(temp_buf.data());
        }
    }
}
