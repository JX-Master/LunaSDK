/*!
* This file is a portion of LunaSDK.
* For conditions of distribution and use, see the disclaimer
* and license in LICENSE.txt
* 
* @file Event.hpp
* @author JXMaster
* @date 2025/10/9
*/
#pragma once
#include "../Event.hpp"

namespace Luna
{
    namespace Window
    {
        void dispatch_event_to_handler(object_t event);
        //! Native endpoints are created/destroyed on the application event thread.
        RV init_event_dispatching();
        void close_event_dispatching();
        RV platform_post_event(object_t event);
        RV platform_process_events(u32 timeout_ms);
        //! Main-thread dispatch state. Lifecycle changes must not overlap posting.
        extern bool g_event_dispatching_initialized;
        extern u64 g_event_dispatch_generation;
        //! Computes the remaining native wait budget using Runtime's monotonic clock.
        u32 remaining_event_wait_time(u64 start_ticks, u32 timeout_ms);
#if defined(LUNA_PLATFORM_MACOS)
        // Dispatches one application-defined menu command through the Window event handler.
        void dispatch_application_menu_item_invoked(application_menu_item_id_t item_id);
        // Dispatches one cancelable quit request and returns whether it was accepted.
        bool dispatch_application_quit_request();
        // Clears the sticky accepted quit-request state.
        void reset_application_quit_request();
#endif
    }
}
