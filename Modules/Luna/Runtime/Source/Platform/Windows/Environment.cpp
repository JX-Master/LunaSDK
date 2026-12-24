/*!
* This file is a portion of LunaSDK.
* For conditions of distribution and use, see the disclaimer
* and license in LICENSE.txt
*
* @file Environment.cpp
* @author JXMaster
* @date 2026/12/24
*/
#include "../../../Platform/Windows/MiniWin.hpp"
#include "../Environment.hpp"
#include "../Memory.hpp"
#include <Luna/Runtime/Unicode.hpp>
#include "ErrCode.hpp"

namespace Luna
{
    namespace Platform
    {
        static wchar_t* env_utf8_to_wchar(const c8* src)
        {
            usize len = utf8_to_utf16_len(src) + 1;
            wchar_t* buf = (wchar_t*)Platform::memalloc(sizeof(wchar_t) * len);
            utf8_to_utf16(reinterpret_cast<c16*>(buf), len, src);
            return buf;
        }

        const c8* get_environment_variable(const c8* name)
        {
            wchar_t* wname = env_utf8_to_wchar(name);
            DWORD capacity = 0;
            wchar_t* buffer = nullptr;
            c8* ret = nullptr;
            for(;;)
            {
                ::SetLastError(ERROR_SUCCESS);
                DWORD returned = ::GetEnvironmentVariableW(wname, buffer, capacity);
                if(returned == 0)
                {
                    DWORD err = ::GetLastError();
                    if(err == ERROR_SUCCESS)
                    {
                        ret = (c8*)Platform::memalloc(sizeof(c8));
                        ret[0] = '\0';
                    }
                    break;
                }
                if(!buffer || returned >= capacity)
                {
                    capacity = returned + 1;
                    if(buffer) Platform::memfree(buffer);
                    buffer = (wchar_t*)Platform::memalloc(sizeof(wchar_t) * capacity);
                    continue;
                }
                usize len = utf16_to_utf8_len(reinterpret_cast<const c16*>(buffer), returned) + 1;
                ret = (c8*)Platform::memalloc(sizeof(c8) * len);
                utf16_to_utf8(ret, len, reinterpret_cast<const c16*>(buffer), returned);
                break;
            }
            if(buffer) Platform::memfree(buffer);
            Platform::memfree(wname);
            return ret;
        }

        void release_environment_variable_string(const c8* value)
        {
            Platform::memfree((void*)value);
        }

        Result set_environment_variable(const c8* name, const c8* value)
        {
            wchar_t* wname = env_utf8_to_wchar(name);
            wchar_t* wvalue = env_utf8_to_wchar(value);
            BOOL ok_set = ::SetEnvironmentVariableW(wname, wvalue);
            DWORD err = ok_set ? ERROR_SUCCESS : ::GetLastError();
            Platform::memfree(wvalue);
            Platform::memfree(wname);
            return ok_set ? Result::success : translate_last_error(err);
        }

        Result remove_environment_variable(const c8* name)
        {
            wchar_t* wname = env_utf8_to_wchar(name);
            BOOL ok_remove = ::SetEnvironmentVariableW(wname, nullptr);
            DWORD err = ok_remove ? ERROR_SUCCESS : ::GetLastError();
            Platform::memfree(wname);
            if(ok_remove || err == ERROR_ENVVAR_NOT_FOUND) return Result::success;
            return translate_last_error(err);
        }
    }
}
