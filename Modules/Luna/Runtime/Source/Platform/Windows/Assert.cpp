/*!
* This file is a portion of LunaSDK.
* For conditions of distribution and use, see the disclaimer
* and license in LICENSE.txt
* 
* @file Assert.hpp
* @author JXMaster
* @date 2018/10/26
*/
#include "../../../Platform/Windows/MiniWin.hpp"
#include "../Assert.hpp"
#include "../../../Atomic.hpp"
#include "../../../Unicode.hpp"
#include "../Memory.hpp"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#ifdef _MSC_VER
#include <crtdbg.h>
#endif

namespace Luna
{
    namespace Platform
    {
        static volatile u32 g_assert_dialog_enabled = 1;

        void set_assert_dialog_enabled(bool enabled)
        {
            atom_exchange_u32(&g_assert_dialog_enabled, enabled ? 1u : 0u);
#ifdef _MSC_VER
            if (!enabled)
            {
                _set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT);
                _set_error_mode(_OUT_TO_STDERR);
#ifdef _DEBUG
                _CrtSetReportMode(_CRT_ASSERT, _CRTDBG_MODE_FILE);
                _CrtSetReportFile(_CRT_ASSERT, _CRTDBG_FILE_STDERR);
                _CrtSetReportMode(_CRT_ERROR, _CRTDBG_MODE_FILE);
                _CrtSetReportFile(_CRT_ERROR, _CRTDBG_FILE_STDERR);
#endif
            }
            else
            {
                _set_abort_behavior(_WRITE_ABORT_MSG | _CALL_REPORTFAULT, _WRITE_ABORT_MSG | _CALL_REPORTFAULT);
#ifdef _DEBUG
                _CrtSetReportMode(_CRT_ASSERT, _CRTDBG_MODE_WNDW);
                _CrtSetReportMode(_CRT_ERROR, _CRTDBG_MODE_WNDW);
#endif
            }
#endif
        }

        bool is_assert_dialog_enabled()
        {
            return g_assert_dialog_enabled != 0;
        }

        void assert_fail(const c8* msg, const c8* file, u32 line)
        {
            const c8* safe_msg = msg ? msg : "";
            const c8* safe_file = file ? file : "";
#ifdef LUNA_DEBUG
            if (is_assert_dialog_enabled())
            {
                usize msg_len = utf8_to_utf16_len(safe_msg);
                usize file_len = utf8_to_utf16_len(safe_file);
                c16* wbuf = (c16*)Platform::memalloc(sizeof(c16) * (msg_len + 1));
                c16* wfile = (c16*)Platform::memalloc(sizeof(c16) * (file_len + 1));
                utf8_to_utf16(wbuf, msg_len + 1, safe_msg);
                utf8_to_utf16(wfile, file_len + 1, safe_file);
                _wassert((wchar_t*)wbuf, (wchar_t*)wfile, line);
                Platform::memfree(wbuf);
                Platform::memfree(wfile);
                return;
            }
#endif
            fprintf(stderr, "Assertion Failed: %s\nFile: %s, Line: %u\n", safe_msg, safe_file, line);
            fflush(stderr);
            ::TerminateProcess(::GetCurrentProcess(), 3);
            abort();
        }

        void debug_break()
        {
#ifdef LUNA_DEBUG
            __debugbreak();
#endif
        }
    }

}