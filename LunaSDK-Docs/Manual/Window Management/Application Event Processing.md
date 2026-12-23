## Designed functionality

`Window::process_events` consumes native and posted application events and invokes the application handler. When no work is pending, it can also suspend the application event thread until native work arrives or a deadline expires. The name describes both consumption and dispatch, rather than only the optional wait. It supports event-driven tools without requiring an empty polling loop or a fixed sleep between iterations.

Waiting continues to service the platform's native event mechanism. The function belongs to Window, while ordinary thread-to-thread synchronization remains in Runtime. It does not schedule GUI frames, submit GPU work, present a swap chain, or move application services to a worker thread.

## Concepts

### Idle wait budget

`process_events(u32 timeout_ms = 0)` returns `RV`:

| Timeout | Behavior |
| --- | --- |
| `0` (default) | Consume and dispatch pending native work without an idle wait. |
| Finite value | Process pending work, otherwise request at most that many milliseconds of idle waiting. |
| `U32_MAX` | Allow an indefinite native wait. |

Timeout is a successful return, not `E_TIMEOUT`. Platform wakeups may return without a translated Luna event. Callback execution can add time beyond the requested idle budget; the API is not a real-time deadline guarantee.

### Event thread

Call waiting, polling, and handler installation on the application event thread, identified by Runtime as its main thread. With Android native app glue, this is the application thread running `luna_main`, distinct from the Activity's Java UI thread. The UIKit host runs the native RunLoop on its application thread.

### Native wait

Windows waits for native messages. macOS retrieves events with an expiration date. Android waits in `ALooper_pollOnce`. iOS advances the RunLoop in its native modes and uses a handled source to return after a posted block; it does not emulate idle waiting with repeated one-millisecond sleeps.

`post_event` is sufficient to notify and wake this wait. No separate public wake-only function is needed. See [[Application Event Posting]]. Mobile lifecycle restrictions still apply; this function does not resume a process suspended by the operating system.

## Programming guide

### Initialize

Initialize the Window module and install the application's handler as described in [[Application Main Function and Event Loop]]. Calls before initialization return `E_BAD_CALLING_TIME`. Calls must not overlap module shutdown.

### Process events in an application loop

```cpp
while(!window->is_closed())
{
    luexp(Window::process_events(250));
    if(window->is_closed()) break;
    // Process due application work and refresh visible state when necessary.
}
```

The call consumes and dispatches events before it returns. A handler can update application state or record a requested operation, which the outer loop then performs. In a continuously rendering application, use `process_events(0)` explicitly to preserve nonblocking frame iterations. The no-argument call is also nonblocking.

For several scheduled tasks, calculate the shortest remaining duration from a monotonic clock and pass that as the timeout. Use zero when immediate work remains. Use `U32_MAX` only when no task needs a timed iteration. Recompute deadlines after each return, including early native wakeups.

A poll-driven network server or another service that runs on this thread must remain in that schedule. An indefinite Window wait does not process a separate socket reactor automatically. The application's scheduling policy remains explicit.

### Migrate previous callers

`process_events` is the only public consuming/dispatching entry point. The previous `poll_events` and intermediate `wait_events` names have been removed; there are no compatibility aliases. External applications must update their source and rebuild.

| Previous call | Replacement with the same blocking behavior |
| --- | --- |
| `poll_events()` or `poll_events(false)` | `process_events(0)` |
| `poll_events(true)` | `process_events(U32_MAX)` |
| `poll_events(should_wait)` | `process_events(should_wait ? U32_MAX : 0)` |
| `wait_events()` | `process_events(U32_MAX)` |
| `wait_events(timeout_ms)` | `process_events(timeout_ms)` |

The return value is `RV` and must be checked. Repository callers migrated from the void interface use `lupanic_if_failed(Window::process_events(...))` to retain their previous fatal-error behavior. New result-returning code may propagate errors with `luexp` inside a `lutry` scope. Boolean values are not timeout modes: passing `true` directly means one millisecond.

### Stop

Closing a window and platform lifecycle notifications continue through the normal handler. Observe the application's exit state after waiting. On macOS, also observe `is_application_quit_requested()` when the application uses the SDK quit-request mechanism.

Stop and join background producers, clear the handler, release application objects, and close LunaSDK. Keep native callback reentrancy and userdata lifetime valid through the end of event processing.
