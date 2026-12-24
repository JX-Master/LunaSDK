/*!
* This file is a portion of LunaSDK.
* For conditions of distribution and use, see the disclaimer
* and license in LICENSE.txt
* 
* @file Assert.cpp
* @author JXMaster
* @date 2020/9/22
 */
#include "../Assert.hpp"
#include "../../../Atomic.hpp"
#include <stdio.h>
#include <stdlib.h>

namespace Luna
{
    namespace Platform
    {
        static volatile u32 g_assert_dialog_enabled = 0;

        void set_assert_dialog_enabled(bool enabled)
        {
            atom_exchange_u32(&g_assert_dialog_enabled, enabled ? 1u : 0u);
        }

        bool is_assert_dialog_enabled()
        {
            return g_assert_dialog_enabled != 0;
        }

        void assert_fail(const c8* msg, const c8* file, u32 line)
        {
            fprintf(stderr, "Assertion Failed: %s\nFile: %s, Line: %u\n", msg ? msg : "", file ? file : "", line);
            fflush(stderr);
            abort();
        }

        void debug_break()
        {
#ifdef LUNA_DEBUG
            __builtin_debugtrap();
#endif
        }

    }
}