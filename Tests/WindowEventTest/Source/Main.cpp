/*!
* This file is a portion of LunaSDK.
* For conditions of distribution and use, see the disclaimer
* and license in LICENSE.txt
*
* @file Main.cpp
* @author JXMaster
* @date 2026/12/9
*/
#include "TestEvent.hpp"
#include "WindowEventTest.meta.generated.hpp"
#include <Luna/Runtime/Module.hpp>
#include <Luna/Runtime/Runtime.hpp>
#include <Luna/Runtime/Thread.hpp>
#include <Luna/Runtime/Time.hpp>
#include <Luna/Test/WindowMain.hpp>
#include <Luna/Window/Event.hpp>
#include <cstdio>

using namespace Luna;
using namespace Luna::WindowEventTest;

#define lutest luexpect_true

namespace
{
    volatile u32 g_destroyed = 0;

    struct HandlerState
    {
        u32 received = 0;
        u32 next_sequence[3] = {};
        u32 depth = 0;
    };

    void handle_event(object_t event, void* userdata)
    {
        auto posted = cast_object<TestEvent>(event);
        if(!posted) return;
        auto& state = *(HandlerState*)userdata;
        lutest(get_current_thread() == get_main_thread());
        lutest(++state.depth == 1);
        lutest(posted->producer < 3);
        lutest(posted->sequence == state.next_sequence[posted->producer]++);
        ++state.received;
        if(posted->follow_up)
        {
            auto follow_up = new_object<TestEvent>();
            follow_up->sequence = state.next_sequence[0];
            follow_up->destroyed = &g_destroyed;
            lupanic_if_failed(Window::post_event(follow_up.object()));
            lutest(state.depth == 1);
        }
        --state.depth;
    }

    void wait_for_count(HandlerState& state, u32 count)
    {
        u64 start = get_ticks();
        while(state.received < count)
        {
            lupanic_if_failed(Window::process_events(50));
            lutest((f64)(get_ticks() - start) / get_ticks_per_second() < 5.0);
        }
        lutest(state.received == count);
    }

    struct Producer
    {
        u32 id = 0;
        u32 count = 0;
        u32 delay_ms = 0;
        ResultCode error;
    };

    void produce_events(void* userdata)
    {
        auto& producer = *(Producer*)userdata;
        if(producer.delay_ms) sleep(producer.delay_ms);
        for(u32 i = 0; i < producer.count; ++i)
        {
            auto event = new_object<TestEvent>();
            event->producer = producer.id;
            event->sequence = i;
            event->destroyed = &g_destroyed;
            RV result = Window::post_event(event.object());
            if(failed(result)) { producer.error = result.errcode(); return; }
        }
    }

    void run_tests()
    {
        HandlerState state;
        Window::set_event_handler(handle_event, &state);
        lutest(Window::post_event(nullptr).errcode() == E_BAD_ARGUMENTS);

        // The native envelope retains the object after the sender drops its reference.
        auto event = new_object<TestEvent>();
        event->destroyed = &g_destroyed;
        WeakRef<TestEvent> weak(event);
        lupanic_if_failed(Window::post_event(event.object()));
        lutest(state.received == 0);
        event.reset();
        lutest(weak.valid());
        lupanic_if_failed(Window::process_events(U32_MAX)); // Already-pending work must prevent an indefinite wait.
        wait_for_count(state, 1);
        lutest(!weak.valid());
        weak.reset();
        lutest(g_destroyed == 1);

        // Main-thread posting from a handler is deferred rather than recursively dispatched.
        event = new_object<TestEvent>();
        event->sequence = 1;
        event->follow_up = true;
        event->destroyed = &g_destroyed;
        lupanic_if_failed(Window::post_event(event.object()));
        event.reset();
        wait_for_count(state, 3);
        lutest(g_destroyed == 3);

        // Selection of the handler happens at dispatch time.
        HandlerState replacement;
        event = new_object<TestEvent>();
        event->destroyed = &g_destroyed;
        lupanic_if_failed(Window::post_event(event.object()));
        event.reset();
        Window::set_event_handler(handle_event, &replacement);
        wait_for_count(replacement, 1);
        lutest(state.received == 3);

        // Multiple producers use native scheduling; only each producer's sequence is checked.
        HandlerState concurrent;
        Window::set_event_handler(handle_event, &concurrent);
        Producer producers[2];
        producers[0].id = 1;
        producers[1].id = 2;
        producers[0].count = producers[1].count = 64;
        Ref<IThread> threads[2];
        for(u32 i = 0; i < 2; ++i)
        {
            auto thread = new_thread(produce_events, &producers[i], "WindowEventProducer");
            lutest(thread.valid());
            threads[i] = move(thread.get());
        }
        wait_for_count(concurrent, 128);
        for(u32 i = 0; i < 2; ++i)
        {
            threads[i]->wait();
            lutest(succeeded(producers[i].error));
            threads[i].reset();
        }

        // A delayed producer must wake an otherwise indefinite native wait.
        HandlerState delayed;
        Window::set_event_handler(handle_event, &delayed);
        Producer producer;
        producer.count = 1;
        producer.delay_ms = 30;
        auto thread = new_thread(produce_events, &producer, "WindowEventWake");
        lutest(thread.valid());
        u64 start = get_ticks();
        while(!delayed.received)
        {
            lupanic_if_failed(Window::process_events(U32_MAX));
            lutest((f64)(get_ticks() - start) / get_ticks_per_second() < 5.0);
        }
        thread.get()->wait();
        lutest(succeeded(producer.error));
        thread.get().reset();

        // Default/nonblocking processing and finite timeouts must return without a posted event.
        lupanic_if_failed(Window::process_events(0));
        lupanic_if_failed(Window::process_events());
        start = get_ticks();
        lupanic_if_failed(Window::process_events(25));
        lutest((f64)(get_ticks() - start) / get_ticks_per_second() < 2.0);
        lupanic_if_failed(Window::process_events(0));

        Window::set_event_handler(nullptr, nullptr);
        u32 destroyed_before = g_destroyed;
        event = new_object<TestEvent>();
        event->destroyed = &g_destroyed;
        lupanic_if_failed(Window::post_event(event.object()));
        event.reset();
        lupanic_if_failed(Window::process_events(U32_MAX));
        lutest(g_destroyed == destroyed_before + 1);
    }
}

LUNA_TEST_EX(WindowEvent, LifecycleAndDispatch, { .tags = "window", .runtime_policy = ::Luna::Test::RuntimePolicy::manual })
{
    lurequire_ok(Luna::init());
    Meta::register_WindowEventTest_types();
    {
        auto event = new_object<TestEvent>();
        luexpect_status(Window::post_event(event.object()), E_BAD_CALLING_TIME);
        luexpect_status(Window::process_events(0), E_BAD_CALLING_TIME);
    }
    lurequire_ok(add_modules({module_window()}));
    lurequire_ok(init_modules());
    run_tests();

    // Unread native envelopes must be released before Runtime destroys type/allocator state.
    u32 destroyed_before = g_destroyed;
    {
        auto event = new_object<TestEvent>();
        event->destroyed = &g_destroyed;
        lurequire_ok(Window::post_event(event.object()));
    }
    Luna::close();
    luexpect_eq((u32)g_destroyed, destroyed_before + 1);
}

LUNA_WINDOW_TEST_MAIN()
