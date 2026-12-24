/*!
* This file is a portion of LunaSDK.
* For conditions of distribution and use, see the disclaimer
* and license in LICENSE.txt
*
* @file MemoryLeak.hpp
* @author JXMaster
* @date 2026/12/24
*/
#pragma once
#include "TestConfig.hpp"

namespace Luna
{
    namespace Test
    {
        //! @addtogroup Test
        //! @{

        //! Summary of allocations observed during a @ref ScopedMemoryLeakCheck scope.
        struct MemoryLeakStats
        {
            //! Number of allocations created during the scope that were not freed before inspection.
            usize leaked_allocations = 0;
            //! Total bytes still allocated from blocks created during the scope.
            usize leaked_bytes = 0;
            //! Total allocation events recorded during the scope.
            usize total_allocations = 0;
            //! Total deallocation events recorded during the scope.
            usize total_deallocations = 0;
        };

        //! Tracks @ref Luna::memalloc / @ref Luna::memfree events inside a scope when the memory profiler is enabled.
        //! @details Frees of blocks allocated before the scope began do not mask leaks created within the scope.
        class LUNA_TEST_API ScopedMemoryLeakCheck
        {
            void* m_tracker = nullptr;
            const c8* m_file = nullptr;
            u32 m_line = 0;
            bool m_fail_on_leak = true;
            bool m_finished = false;

        public:
            //! Begins tracking allocations for the lifetime of this guard.
            explicit ScopedMemoryLeakCheck(bool fail_on_leak = true, const c8* file = nullptr, u32 line = 0);
            ScopedMemoryLeakCheck(const ScopedMemoryLeakCheck&) = delete;
            ScopedMemoryLeakCheck(ScopedMemoryLeakCheck&&) = delete;
            ScopedMemoryLeakCheck& operator=(const ScopedMemoryLeakCheck&) = delete;
            ScopedMemoryLeakCheck& operator=(ScopedMemoryLeakCheck&&) = delete;
            ~ScopedMemoryLeakCheck();

            //! Returns `true` when the module was built with `LUNA_MEMORY_PROFILER_ENABLED`.
            static bool is_profiler_enabled();

            //! Returns current leak statistics without closing the tracker.
            MemoryLeakStats snapshot() const;

            //! Finalizes tracking, reports leaks if configured, and returns final statistics.
            MemoryLeakStats finish();

            //! Disables leak reporting and stops tracking without recording a failure.
            void dismiss();
        };

        //! @}
    }
}
