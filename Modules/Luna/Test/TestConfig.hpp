/*!
* This file is a portion of LunaSDK.
* For conditions of distribution and use, see the disclaimer
* and license in LICENSE.txt
*
* @file TestConfig.hpp
* @author JXMaster
* @date 2026/12/24
*/
#pragma once
#include <Luna/Runtime/Base.hpp>
#include <Luna/Runtime/Span.hpp>
#include <Luna/Runtime/String.hpp>
#include <Luna/Runtime/Vector.hpp>
#include <cstddef>
#include <cstdlib>

#ifndef LUNA_TEST_API
#define LUNA_TEST_API
#endif

namespace Luna
{
    struct Module;

    //! @addtogroup Test Test
    //! The Test module provides a self-hosted unit and integration testing framework for LunaSDK.
    //! @{

    namespace Test
    {
        //! Allocator backed directly by the C runtime heap (`malloc` / `free`).
        //! @details All internal test framework containers use this allocator so test infrastructure
        //! works before @ref Luna::init and after @ref Luna::close and never interferes with
        //! @ref Luna::memalloc memory profiling or leak detection.
        class SystemAllocator
        {
        public:
            template <typename _Ty>
            _Ty* allocate(usize n = 1)
            {
                static_assert(alignof(_Ty) <= alignof(std::max_align_t), "SystemAllocator supports up to max_align_t alignment.");
                if(n == 0) return nullptr;
                void* ptr = std::malloc(sizeof(_Ty) * n);
                return static_cast<_Ty*>(ptr);
            }

            template <typename _Ty>
            void deallocate(_Ty* ptr, usize n = 1)
            {
                (void)n;
                if(ptr) std::free(ptr);
            }

            bool operator==(const SystemAllocator&) const { return true; }
            bool operator!=(const SystemAllocator&) const { return false; }
        };

        //! UTF-8 string allocated from the system heap rather than @ref Luna::memalloc.
        using TestString = BasicString<c8, SystemAllocator>;

        //! Dynamic array allocated from the system heap rather than @ref Luna::memalloc.
        template <typename _Ty>
        using TestVector = Vector<_Ty, SystemAllocator>;

        //! Specifies whether the test runner manages @ref Luna::init and @ref Luna::close for a test.
        enum class RuntimePolicy : u8
        {
            //! The runner ensures Luna Runtime and configured modules are initialized before running the test.
            auto_init = 0,
            //! The runner ensures Luna Runtime is closed before running the test so the test can control lifecycle directly.
            manual = 1,
        };

        //! Specifies the report output format.
        enum class ReporterKind : u8
        {
            //! Human-readable console output.
            text = 0,
            //! Structured JSON report.
            json = 1,
            //! JUnit XML report.
            junit = 2,
        };

        //! Specifies ANSI color output policy for the text reporter.
        enum class ColorMode : u8
        {
            //! Enable color only when stdout is a TTY and `NO_COLOR` is not set.
            auto_detect = 0,
            //! Always emit ANSI color sequences.
            always = 1,
            //! Never emit ANSI color sequences.
            never = 2,
        };

        //! Per-test registration options passed to @ref LUNA_TEST_EX or @ref LUNA_TEST_F_EX.
        struct TestOptions
        {
            //! Optional comma-separated list of tags (for example, `"unit,slow"`).
            const c8* tags = nullptr;
            //! Runtime lifecycle policy for this test case.
            RuntimePolicy runtime_policy = RuntimePolicy::auto_init;
            //! Enables automatic memory leak checking for this test when leak checking is active.
            bool check_memory_leaks = true;
            //! Excludes the test from normal runs unless `--run-disabled` is passed.
            bool disabled = false;
        };

        //! Configuration supplied to @ref run_tests by a test executable entry point.
        struct RunConfig
        {
            //! Optional logical suite/target name shown in reports. Defaults to the executable stem if `nullptr`.
            const c8* suite_name = nullptr;
            //! Default runtime policy when a test does not override it.
            RuntimePolicy default_runtime_policy = RuntimePolicy::auto_init;
            //! Enables memory leak checks by default (can also be enabled via `--check-leaks`).
            bool check_memory_leaks = false;
            //! Optional modules to add and initialize when bringing up Luna Runtime for `auto_init` tests.
            Span<Module* const> modules;
            //! Optional callback invoked after @ref Luna::init and @ref add_modules, before @ref init_modules.
            void (*before_module_init)() = nullptr;
            //! Optional callback invoked after Luna Runtime and configured modules finish initialization.
            void (*after_runtime_init)() = nullptr;
            //! Optional callback invoked immediately before @ref Luna::close.
            void (*before_runtime_close)() = nullptr;
        };
    }

    //! @}
}
