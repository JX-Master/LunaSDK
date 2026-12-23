## Designed functionality

`Window::post_event` transfers an application-defined boxed event to the application event thread. It uses the same handler installed by `Window::set_event_handler` for native input and lifecycle notifications. A background task can carry its completed result in an event instead of maintaining a separate application notification queue.

Window delegates scheduling and pending-message storage to each platform. It does not maintain a common SDK dispatch queue. Native ordering, event-loop modes, modal loops, priorities, and coalescing continue to apply. No occurrence-time order or global FIFO is promised between posted events and native input, timers, or lifecycle callbacks.

## Concepts

### Posted event

An event is a non-null Runtime boxed object (`object_t`). It may derive from `Window::ApplicationEvent`, but that base is optional. Define payload-bearing event types with LunaMetaTool attributes, list their headers in the owning target's `MetaHeaders`, and register the generated types before creating the objects.

Posting retains the object. A successful post transfers responsibility for that retained reference to the native envelope or callback. The sender can release its own reference immediately. The sender must stop modifying the object and any payload that the receiver will access. Reference counting preserves lifetime; it does not synchronize mutable data reached through raw pointers or shared objects.

The receiver borrows the event during the handler call. Retain it explicitly if it must outlive that call. An event can own strings, decoded image bytes, result codes, and other transferable data. Platform/UI resources with thread-specific ownership should be created or applied on their owner thread.

### Application handler

`set_event_handler` installs one application-wide function and unretained userdata. Delivery selects the handler active at dispatch time. If no handler is installed, the event is consumed and released.

`post_event` never invokes the handler inline on its own call stack, including when posting from the application thread. The application thread can nevertheless process a worker's event before that worker returns from `post_event`. Native modal or nested loops may dispatch callbacks; application code must retain the same reentrancy discipline used for native events.

Posting a constructed `WindowRequestCloseEvent` merely delivers an object to the handler. It does not close a native window or execute the native backend's default action. Synchronous native close and quit callbacks retain their existing behavior.

### Native envelopes

| Platform | Pending storage and dispatch |
| --- | --- |
| Windows | A private message posted to a module-owned message-only window; the native message carries one retained object reference. |
| macOS | An application-defined `NSEvent` with an associated payload owner; AppKit owns the queued event. |
| Android | One fixed-size object-reference record per datagram in a nonblocking local socket pair; the application Looper monitors the receiving socket. |
| iOS | A RunLoop block captures the retained event; the RunLoop owns scheduling and the block. |

These are in-process mechanisms. Object pointers are not serialized for another process. Android uses the kernel socket buffer because `ALooper` monitors readiness rather than storing arbitrary application messages.

## Programming guide

### Initialize and install a handler

Initialize Runtime, add `module_window()`, set any application startup parameters, and call `init_modules`. Install the handler on the application event thread before starting producers.

```cpp
lupanic_if_failed(Luna::init());
lupanic_if_failed(add_modules({module_window()}));
Window::StartupParams params;
params.name = "Background work example";
Window::set_startup_params(params);
lupanic_if_failed(init_modules());
Window::set_event_handler(handle_event, &application_state);
```

For a native entry point supplied by the host, the host must also initialize the platform application as described in [[Application Main Function and Event Loop]]. Desktop posting does not require an application-created visible window. Mobile Window initialization still acquires its system window as usual.

### Post and receive a result

Pass the boxed pointer, rather than a pointer to an interface subobject:

```cpp
// CompletionEvent is an application-owned, registered reflected structure.
auto event = new_object<CompletionEvent>();
event->request_id = request_id;
event->result = move(result);
RV posted = Window::post_event(event.object());
if(failed(posted))
{
    // Handle rejection in the producer's owner; this event was not accepted.
}
```

The existing handler can inspect application types alongside native types:

```cpp
void handle_event(object_t event, void* userdata)
{
    auto& app = *(ApplicationState*)userdata;
    if(auto completed = cast_object<CompletionEvent>(event))
    {
        if(completed->request_id == app.current_request_id)
        {
            app.apply_result(completed->result);
            app.needs_refresh = true;
        }
    }
}
```

An application-level request ID or generation can reject results from a canceled task or an obsolete data source. Queue delivery does not imply that the original task's target still exists.

### Pump or wait

Call `process_events(0)` to consume and dispatch pending events without blocking, or pass a finite timeout or `U32_MAX` when the application has no immediate work. Posting wakes native event processing. Receiving a result does not inherently require rendering; the handler decides whether visible state changed. See [[Application Event Processing]].

### Handle rejection

Null events return `E_BAD_ARGUMENTS`. Calls outside the active Window lifetime return `E_BAD_CALLING_TIME`. A native capacity failure returns `E_NOT_READY` where it can be identified; other native posting failures return `E_BAD_PLATFORM_CALL`. The operating system can impose queue or socket-buffer capacity limits. No SDK overflow queue is used.

A rejected post leaves the caller's reference valid and does not keep an extra reference for future dispatch. A successful return confirms native acceptance, not handler completion. Retry, cancellation, and reporting policy belong to the producer's owner; avoid spinning while the application thread needs to drain native work.

### Shut down

1. Stop and join every producer that can call `post_event`.
2. Clear the handler before destroying its userdata and application-owned services.
3. Release remaining application objects and close LunaSDK.

Window releases unread posted payloads during its shutdown without invoking the application handler. Apple backends may advance their native event loop to release native envelopes or blocks, so native framework work can still run during teardown. Event payloads must not rely on already-destroyed application objects.

Do not race Window initialization or shutdown against posting. A service that should remain independent of Window can receive an application-provided notification callback rather than add a Window dependency.

An event handler should request application exit and return. Close Window only after event processing returns to the outer application loop; closing the module inside its own callback can invalidate native envelopes and active waits.
