/*!
* This file is a portion of LunaSDK.
* For conditions of distribution and use, see the disclaimer
* and license in LICENSE.txt
* 
* @file EventDispatching.mm
* @author JXMaster
* @date 2025/11/20
*/
#include <Luna/Runtime/PlatformDefines.hpp>
#define LUNA_WINDOW_API LUNA_EXPORT

#include "UIKitAppDelegate.h"
#include "../../Event.hpp"
#include <Luna/Runtime/Atomic.hpp>
#include <Luna/Runtime/Time.hpp>

namespace Luna
{
    namespace Window
    {
        static CFRunLoopRef g_application_run_loop = nullptr;
        static CFRunLoopSourceRef g_post_return_source = nullptr;
        static volatile u32 g_post_count = 0;

        static void posted_event_source_perform(void*) {}

        RV init_event_dispatching()
        {
            g_application_run_loop = CFRunLoopGetCurrent();
            CFRetain(g_application_run_loop);
            CFRunLoopSourceContext context = {};
            context.perform = posted_event_source_perform;
            g_post_return_source = CFRunLoopSourceCreate(kCFAllocatorDefault, 0, &context);
            if(!g_post_return_source)
            {
                CFRelease(g_application_run_loop);
                g_application_run_loop = nullptr;
                return E_OUT_OF_MEMORY;
            }
            CFRunLoopAddSource(g_application_run_loop, g_post_return_source, kCFRunLoopCommonModes);
            return ok;
        }

        void close_event_dispatching()
        {
            // RunLoop owns the pending blocks. Drain them before Runtime shutdown, without application callbacks.
            while(atom_add_u32(&g_post_count, 0))
            {
                @autoreleasepool
                {
                    CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.0, true);
                }
            }
            CFRunLoopSourceInvalidate(g_post_return_source);
            CFRelease(g_post_return_source);
            CFRelease(g_application_run_loop);
            g_post_return_source = nullptr;
            g_application_run_loop = nullptr;
        }

        RV platform_post_event(object_t event)
        {
            ObjRef retained(event);
            atom_inc_u32(&g_post_count);
            CFRunLoopPerformBlock(g_application_run_loop, kCFRunLoopCommonModes, ^{
                if(g_event_dispatching_initialized) dispatch_event_to_handler(retained.get());
                atom_dec_u32(&g_post_count);
                // A block alone is not a handled input source. Signal a source so a source-handling wait returns.
                CFRunLoopSourceSignal(g_post_return_source);
            });
            CFRunLoopWakeUp(g_application_run_loop);
            return ok;
        }

        // Process native work in both modes supported by the existing UIKit host.
        static bool pump_events()
        {
            if(!g_pump_events) return false;
            bool processed = false;

            // Pump most event types.
            SInt32 result;
            do 
            {
                result = CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.0, true);
                processed |= result == kCFRunLoopRunHandledSource;
            } while (result == kCFRunLoopRunHandledSource);

            // Make sure UIScrollView objects scroll properly.
            do 
            {
                result = CFRunLoopRunInMode((__bridge CFStringRef)UITrackingRunLoopMode, 0.0, true);
                processed |= result == kCFRunLoopRunHandledSource;
            } while (result == kCFRunLoopRunHandledSource);
            return processed;
        }

        RV platform_process_events(u32 timeout_ms)
        {
            if(!g_pump_events) return E_BAD_CALLING_TIME;
            @autoreleasepool
            {
                u64 start = get_ticks();
                u64 generation = g_event_dispatch_generation;
                if(pump_events() || generation != g_event_dispatch_generation || !timeout_ms) return ok;
                u32 remaining = remaining_event_wait_time(start, timeout_ms);
                if(!remaining) return ok;
                CFTimeInterval seconds = remaining == U32_MAX ? 1.0e10 : (CFTimeInterval)remaining / 1000.0;
                SInt32 result = CFRunLoopRunInMode(kCFRunLoopDefaultMode, seconds, true);
                if(result == kCFRunLoopRunFinished)
                    return set_error(E_BAD_PLATFORM_CALL, "The application RunLoop has no active event sources.");
                pump_events();
            }
            return ok;
        }
    }
}
