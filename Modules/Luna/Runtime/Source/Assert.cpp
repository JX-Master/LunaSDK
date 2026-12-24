/*!
* This file is a portion of LunaSDK.
* For conditions of distribution and use, see the disclaimer
* and license in LICENSE.txt
* 
* @file Assert.cpp
* @author JXMaster
* @date 2020/12/20
 */
#include "../PlatformDefines.hpp"
#define LUNA_RUNTIME_API LUNA_EXPORT
#include "Platform/Assert.hpp"
#include "../Assert.hpp"
#include "../SpinLock.hpp"

namespace Luna
{
    static SpinLock g_assert_handler_lock;
    static assert_handler_t* g_assert_handler = nullptr;
    static void* g_assert_handler_userdata = nullptr;

    LUNA_RUNTIME_API void assert_fail(const c8* msg, const c8* file, u32 line)
    {
        assert_handler_t* handler = nullptr;
        void* userdata = nullptr;
        {
            LockGuard guard(g_assert_handler_lock);
            handler = g_assert_handler;
            userdata = g_assert_handler_userdata;
        }
        if (handler)
        {
            handler(msg, file, line, userdata);
            return;
        }
        Platform::assert_fail(msg, file, line);
    }
    LUNA_RUNTIME_API void default_assert_fail(const c8* msg, const c8* file, u32 line)
    {
        Platform::assert_fail(msg, file, line);
    }
    LUNA_RUNTIME_API void set_assert_handler(assert_handler_t* handler, void* userdata)
    {
        LockGuard guard(g_assert_handler_lock);
        g_assert_handler = handler;
        g_assert_handler_userdata = handler ? userdata : nullptr;
    }
    LUNA_RUNTIME_API assert_handler_t* get_assert_handler(void** out_userdata)
    {
        LockGuard guard(g_assert_handler_lock);
        if (out_userdata)
        {
            *out_userdata = g_assert_handler ? g_assert_handler_userdata : nullptr;
        }
        return g_assert_handler;
    }
    LUNA_RUNTIME_API void set_assert_dialog_enabled(bool enabled)
    {
        Platform::set_assert_dialog_enabled(enabled);
    }
    LUNA_RUNTIME_API bool is_assert_dialog_enabled()
    {
        return Platform::is_assert_dialog_enabled();
    }
    LUNA_RUNTIME_API void debug_break()
    {
        Platform::debug_break();
    }
}
