/*!
* This file is a portion of LunaSDK.
* For conditions of distribution and use, see the disclaimer
* and license in LICENSE.txt
* 
* @file main.cpp
* @author JXMaster
* @date 2020/2/16
*/
#include "TestCommon.hpp"
#include <Luna/Runtime/Memory.hpp>
#include <Luna/Runtime/Log.hpp>
using namespace Luna;

void run()
{
    set_log_to_platform_enabled(true);
    auto handle = register_profiler_callback(memory_profiler_callback);
    array_test();
    vector_test();
    open_hash_test();
    ring_deque_test();
    string_test();
    list_test();
    robin_hood_hash_test();
    hash_test();
    guid_test();
    tuple_test();
    name_test();
    path_test();
    error_test();
    variant_test();
    time_test();
    file_test();
    math_test();
    serialize_test();
    invoke_test();
    function_test();
    unicode_test();
    std_io_test();
    thread_test();
    fiber_test();
    diagnostics_test();
    environment_test();
    process_test();
    
    unregister_profiler_callback(handle);
}

int main(int argc, const char* argv[])
{
    if(argc >= 2 && strcmp(argv[1], "--process-child") == 0)
    {
        return run_process_child_mode(argc, argv);
    }
    lupanic_if_failed(init());
    auto repeated_init_result = init();
    luassert_always(repeated_init_result.errcode() == S_ALREADY_INITIALIZED);
    run();
    close();
    auto reinit_result = init();
    luassert_always(is_plain_success(reinit_result.errcode()));
    // Verify log subsystem resets cleanly across close()/init() cycles without crashing.
    set_log_to_platform_enabled(false);
    set_log_to_file_enabled(false);
    log_info("RuntimeTest", "Post-reinit log check.");
    module_test();
    close();
    return 0;
}
