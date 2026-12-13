# On-demand GUI redraw requests

## Status
Approved.

## Last updated
2026/12/13

## Background
Continuously rebuilding and presenting an unchanged interface wastes power. Hosts need to know when GUI components require another update. They also receive window events and application results that can require an earlier update, even when the GUI has no pending request.

The GUI foundation must remain independent of Window, native event loops, widget policy and presentation. Its existing generation counters describe submitted updates, handle validity and state/cache lifetimes; they must not become clocks.

## Decision
1. Add `FrameDesc::time`, a finite, nonnegative, monotonically nondecreasing `f64` timestamp in seconds, using one host-chosen epoch throughout a context's lifetime. Mouse double-click and touch double-tap detection compare these timestamps directly. Do not accumulate `delta_time` or count frames to measure elapsed time. `delta_time` remains host-supplied metadata for existing higher-level packages; GUI itself does not use it as a clock. Performance-counter system-clock samples measure operation cost only and never determine GUI behavior or redraw requests.
2. Add `RedrawRequestType` (`none`, `immediate`, `timed`) and `RedrawRequest`. A timed request contains a delay in seconds relative to the current frame's `time`, not the time the result is queried. Hosts subtract time already spent updating/rendering when converting the result into a wait.
3. Expose `IContext::request_redraw(f64 delay = 0.0)` and `get_redraw_request()`. A nonpositive finite delay requests immediate redraw. A positive finite delay requests timed redraw. Merge submissions immediately into one context-owned frame-local record: immediate dominates timed; the shortest timed delay dominates longer delays; no submission means none. Querying does not consume or downgrade the result. Only `begin_frame` resets the record to none. No element or widget record stores redraw requirements.
4. GUI components report their internal need for a future update through `request_redraw`. Ordinary construction and layout before the first draw-command generation are covered by the current update. Invalidating an already generated stream or invalidating during generation submits an immediate request. Regenerating commands preserves this request. Generation failure also requests an immediate retry while still returning the error for the host to handle.
5. The application decides when to start each frame. It combines `get_redraw_request()` with window events and application work. It can call `begin_frame` at any time, including when the result is `none` or a GUI deadline is still in the future. The application's event handler schedules updates for input, surface changes and background results directly. These external triggers do not go through `request_redraw`.
6. State lifetimes and previous-update layout caches remain generation-based. Sleeping does not advance generations or expire state. The host owns waiting, wakeups, command submission and presentation. GUI has no timer, worker thread or dependency on an event loop.
7. Each context owns a pending input buffer and a stable current-frame batch. Both input submission APIs append to the pending buffer in call order. Enqueuing input leaves the GUI redraw summary and current draw stream intact. At the start of `begin_frame`, reset the previous redraw requirement, exchange the two buffers and clear the old batch for reuse. Submissions from then on belong to the following update, including submissions from callbacks during input routing or drawing.
8. `get_input_events()` and performance counters expose the batch selected at frame start. `route_input()` processes that batch after the new element tree has been laid out, when hit testing has the correct geometry. The batch remains available for package interaction resolution until the next `begin_frame`. This boundary works without a separate end-frame operation.
9. The application owns the Window event handler. It passes events to `GUIWindow::handle_window_event` for the selected window and context. The function queues translated input directly and returns whether it submitted any input. The host can use this result to schedule a frame and still handle the original event. GUIWindow keeps no input buffer or handler chain. Call `update_input(window, gui)` immediately before a real update and `update_text_input(window, gui)` after interaction resolution.
10. `GUIWindow::get_redraw_timeout_ms(gui, current_time)` converts one context's request into an idle wait budget for `Window::process_events`. The host supplies monotonic seconds in the frame's epoch. Return `U32_MAX` for no request and zero for immediate or due work. Round positive remaining time up to milliseconds and saturate at `U32_MAX - 1` to reserve the indefinite wait value. The function reads no clock, consumes no request and performs no wait. The application combines this budget with other deadlines and rechecks work after dispatch.
11. EditorGUI resolves input against the current layout. Widgets submit immediate requests for unfinished visible transitions and for changes that require a new element tree, such as switching tabs or opening a popup. A value change or same-frame relayout alone does not imply another update. Draw callbacks must tolerate repeated command generation at the same timestamp.
12. EditorGUI measures transitions and discrete changes from absolute frame timestamps. A newly triggered animation starts at the triggering update, even after a long idle interval. Each active caret, pending tooltip and idle overlay scrollbar requests its next transition on every intervening update. The widget keeps the time origin and visual state. Only the GUI context stores the merged request.

## Impact
Static GUI frames can report `none`. Animations can request immediate updates and discrete effects can request a timed update. There is no fixed frame-rate requirement. A host that waits for events must account for external work after dispatch, including input received during an update. A host that checks only the GUI summary can leave pending input unprocessed.

Applications must supply `FrameDesc::time` for time-dependent GUI behavior, including when using continuous rendering. The default zero timestamp permits an initial or deliberately frozen update, but repeatedly supplying zero freezes the GUI clock. Other packages that still consume `delta_time` may require a consistent value. Extending `FrameDesc` and `IContext` changes the binary ABI; clients must rebuild.

No internal traversal can detect arbitrary mutations in application-owned data. Package authors must submit requests for delayed behavior, incomplete animations and state changes that require rebuilding the element tree after its construction. A callback can submit a request without changing persistent widget data.

Input submitted by the application's event handler before an update now reaches that update. Callers that formerly submitted input after `begin_frame` must move those submissions before it to avoid one update of latency. Removing `GUIWindowInputAdapter`, the install and uninstall functions and the adapter overloads requires callers to migrate and rebuild. Hosts must keep handler data alive until the handler is cleared or replaced. Continuous rendering can still use nonblocking event processing. EditorGUI timers and animations require a progressing frame timestamp even in continuously rendered applications.

Combo selections are resolved during input processing and applied when the next build supplies the binding. This keeps build-local enum conversions safe. Checkable menu items update their bound value during interaction resolution. A menu item queried during construction keeps its menu available through the next build to preserve access to the click.

## Alternatives considered
* Per-widget redraw flags: duplicate state and require an extra traversal instead of immediate aggregation.
* Treat every ordinary build-time invalidation as a future redraw: makes a static immediate-mode interface request updates forever.
* Clear requests after command generation: loses explicit animation/timer requests and contradicts frame-local aggregation.
* Use accumulated `f32 delta_time`: loses precision in long-running applications and permits clamped animation deltas to distort click timing after idle periods.
* Add waiting and presentation to GUI: couples a host-independent foundation to window and renderer scheduling policy.
* Buffer input in each host adapter. This duplicates storage policy, loses pre-frame input on the direct submission path and can reorder native input relative to other sources.
* Automatically request a redraw on input submission. This would turn every host pointer sample into an immediate GUI request and obscure the deadline chosen by GUI components.
* Keep an automatically installed adapter with an input callback. This duplicates the translation result and requires a second handler lifetime and ordering policy for applications with several windows.
* Schedule another frame for every resolved value or layout change. Repeated pointer samples and same-frame relayout can keep a stationary interface awake indefinitely.

## Version history
* **2026/12/11** Approved for the GUI foundation implementation, documentation and regression tests.
* **2026/12/13** Moved input batching into GUI and made the start of each update the input submission boundary.
* **2026/12/13** Clarified that GUI requests cover internal work. The application schedules frames for system events and application changes independently.
* **2026/12/13** Unified GUIWindow input forwarding under the application handler and specified conversion of GUI deadlines to Window wait budgets.
* **2026/12/13** Extended the decision to EditorGUI animation, deadlines and interaction-driven tree rebuilds.
