/*!
* This file is a portion of LunaSDK.
* For conditions of distribution and use, see the disclaimer
* and license in LICENSE.txt
*
* @file TestMain.cpp
* @author JXMaster
* @date 2020/2/16
*/
#include "TestCommon.hpp"
#include <Luna/Runtime/Log.hpp>
#include <Luna/Runtime/Memory.hpp>
#include <Luna/Test/Test.hpp>
#include <cstring>

using namespace Luna;

namespace
{
    usize g_profiler_handle = 0;

    void on_runtime_init()
    {
        set_log_to_platform_enabled(true);
        g_profiler_handle = register_profiler_callback(memory_profiler_callback);
    }

    void on_runtime_close()
    {
        unregister_profiler_callback(g_profiler_handle);
        g_profiler_handle = 0;
    }
}

LUNA_TEST(Runtime, Array) { array_test(); }
LUNA_TEST(Runtime, Vector) { vector_test(); }
LUNA_TEST(Runtime, OpenHash) { open_hash_test(); }
LUNA_TEST(Runtime, RingDeque) { ring_deque_test(); }
LUNA_TEST(Runtime, String) { string_test(); }
LUNA_TEST(Runtime, List) { list_test(); }
LUNA_TEST(Runtime, RobinHoodHash) { robin_hood_hash_test(); }
LUNA_TEST(Runtime, Hash) { hash_test(); }
LUNA_TEST(Runtime, Guid) { guid_test(); }
LUNA_TEST(Runtime, Tuple) { tuple_test(); }
LUNA_TEST(Runtime, Name) { name_test(); }
LUNA_TEST(Runtime, Path) { path_test(); }
LUNA_TEST(Runtime, Error) { error_test(); }
LUNA_TEST(Runtime, Variant) { variant_test(); }
LUNA_TEST(Runtime, Time) { time_test(); }
LUNA_TEST(Runtime, File) { file_test(); }
LUNA_TEST(Runtime, Math) { math_test(); }
LUNA_TEST(Runtime, Serialize) { serialize_test(); }
LUNA_TEST(Runtime, Invoke) { invoke_test(); }
LUNA_TEST(Runtime, Function) { function_test(); }
LUNA_TEST(Runtime, Unicode) { unicode_test(); }
LUNA_TEST(Runtime, StdIO) { std_io_test(); }
LUNA_TEST(Runtime, Thread) { thread_test(); }
LUNA_TEST(Runtime, Fiber) { fiber_test(); }
LUNA_TEST(Runtime, Diagnostics) { diagnostics_test(); }
LUNA_TEST(Runtime, Environment) { environment_test(); }
LUNA_TEST(Runtime, Process) { process_test(); }

LUNA_TEST_EX(Runtime, LifecycleReinitAndModules, { .tags = "lifecycle", .runtime_policy = ::Luna::Test::RuntimePolicy::manual })
{
    lurequire_ok(init());
    auto repeated_init_result = init();
    luexpect_status(repeated_init_result, S_ALREADY_INITIALIZED);
    close();

    auto reinit_result = init();
    lurequire_true(is_plain_success(reinit_result.errcode()));
    // Verify log subsystem resets cleanly across close()/init() cycles without crashing.
    set_log_to_platform_enabled(false);
    set_log_to_file_enabled(false);
    log_info("RuntimeTest", "Post-reinit log check.");
    module_test();
    close();
}

int main(int argc, const char* argv[])
{
    if(argc >= 2 && strcmp(argv[1], "--process-child") == 0)
    {
        return run_process_child_mode(argc, argv);
    }
    Test::RunConfig config;
    config.suite_name = "RuntimeTest";
    config.after_runtime_init = &on_runtime_init;
    config.before_runtime_close = &on_runtime_close;
    return Test::run_tests(argc, argv, config);
}
