# Native application event posting and processing

## Status
Approved.

## Last updated
2026/12/9

## Background
Before this change, Window dispatched native input and lifecycle notifications through one application event handler. Applications had to maintain separate completion notifications for background work, and `poll_events(bool)` offered only nonblocking polling or an indefinite wait. A desktop tool could not efficiently wait for both a background completion and the next timed task using these interfaces alone.

The required foundation belongs to Window because it integrates with the platform event loop. Runtime synchronization objects remain independent of native window event processing. GUI frame scheduling and background-service integrations are separate work. The final API consolidation also migrates existing repository callers without changing their blocking or rendering behavior.

## Decision
1. Expose `RV post_event(object_t event)` and one consuming/dispatching entry point, `RV process_events(u32 timeout_ms = 0)`, on Windows, macOS, Android, and iOS. The processing name makes handler execution explicit. Remove `poll_events(bool)` and the intermediate `wait_events` name rather than maintain aliases. Default processing is nonblocking; finite idle waiting and indefinite waiting are explicit timeout arguments.
2. Posting is thread-safe while Window is initialized. Initialization and shutdown must not overlap posting. Null events are rejected. The event is retained for asynchronous delivery to the handler installed at dispatch time, then released. The sender must stop mutating the event and its referenced payload after successful posting. A failed post does not leave an accepted event behind.
3. Use each platform's native scheduling and storage. Do not introduce a Window-owned dispatch queue, result queue, or pending-work bitmask. Windows posts a private message to a module-owned message-only window. macOS posts an application-defined `NSEvent`. Android sends an object reference through a nonblocking local datagram socket pair registered with the application Looper. iOS schedules a block on the application RunLoop and wakes it.
4. Native callbacks enter the existing common event handler. Posting does not invoke the handler inline. Native modal or nested event loops may dispatch a posted event. Reentrancy and the relative order of application events, input, lifecycle callbacks, timers, and paint follow platform rules; no global cross-source FIFO or occurrence-time order is promised.
5. `process_events(0)` processes pending native work without waiting. Finite values bound the requested idle wait in milliseconds; `U32_MAX` permits an indefinite wait. Processing callbacks may take additional time. Existing pending events are processed before blocking. A posted event ends the wait, including on iOS where merely waking a RunLoop is insufficient to ensure return to the caller. Native wakeups without a translated event may also return successfully. Timeout is a successful return, not `E_TIMEOUT`.
6. Each native envelope owns the posted object's reference. Windows and Android discard and release unread envelopes during shutdown. Apple backends drain their native envelopes/blocks with application dispatch disabled before Runtime resources can be torn down. Only lifetime counters and native endpoints are maintained; they do not determine event ordering.
7. Producers must be stopped and joined before destroying handler userdata or closing Window. Clear the handler before releasing its userdata. Request exit inside callbacks and close the module only after event processing returns to the outer loop. Events with no handler are consumed and released. Posted objects are in-process data; posting a constructed system request event does not reproduce a native operation or its platform default action.
8. No new public wake-only API is required: posting an event supplies both the notification and the wakeup. Event types remain application-owned boxed objects; deriving from `ApplicationEvent` is optional.

## Impact
Applications can transport completed results directly in typed events and wait until native work or a timer deadline. Background services can receive an application-supplied notification callback when a direct Window dependency would be undesirable.

Native queues and socket buffers are finite. Windows posting and Android nonblocking sends can fail; callers must handle errors. A successful post is acceptance for processing during the active Window lifetime, not proof that a particular handler has executed. Event payload lifetime is retained, but arbitrary mutable payload data is not made thread-safe.

Removing the previous processing symbols is a source and binary compatibility break. Migrate legacy nonblocking calls to `process_events(0)` and blocking calls to `process_events(U32_MAX)`. Repository legacy callers retain their existing fatal-error handling by checking the new `RV` with `lupanic_if_failed`. Existing intermediate no-argument `wait_events()` calls migrate with an explicit `U32_MAX`. External applications must migrate and rebuild.

Apple and Android implementations require platform validation in addition to the Windows regression run. Existing synchronous close/quit decisions and native default behavior remain synchronous.

## Alternatives considered
* A Runtime Signal: does not process native window events or jointly wait for their arrival.
* A common SDK queue plus native wakeup: would impose SDK-defined merging policy and contradict the selected native scheduling model.
* A global FIFO covering native and posted events: is not provided by all supported operating systems and would alter synchronous native callback contracts.
* Desktop-only APIs: would unnecessarily split a common application-loop contract.
* Keeping `poll_events` and `wait_events` aliases: would leave multiple public names for the same implementation. `wait_events` also obscures the fact that the call consumes and dispatches events.

## Version history
* **2026/12/9** Approved for the standalone Window infrastructure implementation.
* **2026/12/9** Consolidated processing into `process_events`, removed the compatibility entry points, and approved repository-wide caller migration with explicit timeout behavior.
