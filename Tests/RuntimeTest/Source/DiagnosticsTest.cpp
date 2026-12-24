/*!
* This file is a portion of LunaSDK.
* For conditions of distribution and use, see the disclaimer
* and license in LICENSE.txt
*
* @file DiagnosticsTest.cpp
* @author JXMaster
* @date 2026/12/24
*/
#include "TestCommon.hpp"
#include <Luna/Runtime/Debug.hpp>
#include <Luna/Runtime/Memory.hpp>
#include <cstring>

namespace Luna
{
    namespace
    {
        struct AssertCapture
        {
            u32 calls = 0;
            u32 line = 0;
            String message;
            String file;
        };

        void capture_assert_handler(const c8* msg, const c8* file, u32 line, void* userdata)
        {
            auto& capture = *static_cast<AssertCapture*>(userdata);
            ++capture.calls;
            capture.line = line;
            capture.message = msg ? msg : "";
            capture.file = file ? file : "";
        }
    }

    void diagnostics_test()
    {
        // Assert handler install, invoke, query, and restore.
        void* prev_userdata = nullptr;
        assert_handler_t* prev_handler = get_assert_handler(&prev_userdata);

        set_assert_handler(nullptr);
        void* active_userdata = (void*)0x1;
        lutest(get_assert_handler(&active_userdata) == nullptr);
        lutest(active_userdata == nullptr);

        AssertCapture capture;
        set_assert_handler(capture_assert_handler, &capture);
        active_userdata = nullptr;
        lutest(get_assert_handler(&active_userdata) == capture_assert_handler);
        lutest(active_userdata == &capture);

        assert_fail("diagnostics test failure", "DiagnosticsTest.cpp", 123);
        lutest(capture.calls == 1);
        lutest(capture.line == 123);
        lutest(capture.message.compare("diagnostics test failure") == 0);
        lutest(capture.file.compare("DiagnosticsTest.cpp") == 0);

        set_assert_handler(nullptr);
        active_userdata = (void*)0x1;
        lutest(get_assert_handler(&active_userdata) == nullptr);
        lutest(active_userdata == nullptr);

        set_assert_handler(prev_handler, prev_userdata);

        // Assert dialog toggle round-trip.
        const bool original_dialog = is_assert_dialog_enabled();
        set_assert_dialog_enabled(false);
        lutest(!is_assert_dialog_enabled());
        set_assert_dialog_enabled(original_dialog);
        lutest(is_assert_dialog_enabled() == original_dialog);

        // Debugger detection should be callable cleanly.
        (void)is_debugger_present();

        // Backtrace symbolization must not trigger user memory profiler allocations.
        usize alloc_count_before = get_memory_allocate_count();
        usize free_count_before = get_memory_deallocate_count();
        opaque_t frames[16] = {};
        u32 num_frames = stack_backtrace({frames, 16});
        if(num_frames > 0)
        {
            const c8** symbols = stack_backtrace_symbols({frames, num_frames});
            lutest(symbols != nullptr);
            free_backtrace_symbols(symbols);
        }
        lutest(get_memory_allocate_count() == alloc_count_before);
        lutest(get_memory_deallocate_count() == free_count_before);

        // Over-aligned allocations must be accounted accurately by MemoryDeallocate::size.
        usize bytes_before = get_allocated_memory();
        alloc_count_before = get_memory_allocate_count();
        free_count_before = get_memory_deallocate_count();
        void* p64 = memalloc(37, 64);
        void* p256 = memalloc(1024, 256);
        lutest(((usize)p64 % 64) == 0);
        lutest(((usize)p256 % 256) == 0);
        memfree(p64, 64);
        memfree(p256, 256);
        lutest(get_allocated_memory() == bytes_before);
#ifdef LUNA_MEMORY_PROFILER_ENABLED
        constexpr usize expected_events = 2;
#else
        constexpr usize expected_events = 0;
#endif
        lutest(get_memory_allocate_count() == alloc_count_before + expected_events);
        lutest(get_memory_deallocate_count() == free_count_before + expected_events);
    }
}
