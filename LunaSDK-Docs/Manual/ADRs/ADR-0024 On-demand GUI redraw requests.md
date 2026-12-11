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
9. Both GUIWindow handler paths translate and submit input immediately to the context. GUIWindow keeps no input buffer. Hosts that sample the pointer with `update_input` do so just before beginning an actual update. GUIWindow scheduling and EditorGUI widget-specific timer submissions remain separate work.

## Impact
Static GUI frames can report `none`. Animations can request immediate updates and discrete effects can request a timed update. There is no fixed frame-rate requirement. A host that waits for events must account for external work after dispatch, including input received during an update. A host that checks only the GUI summary can leave pending input unprocessed.

Applications must supply `FrameDesc::time` for time-dependent GUI behavior, including when using continuous rendering. The default zero timestamp permits an initial or deliberately frozen update, but repeatedly supplying zero freezes the GUI clock. Existing higher-level packages still require a consistent `delta_time` until their timing APIs are migrated. Extending `FrameDesc` and `IContext` changes the binary ABI; clients must rebuild.

No internal traversal can detect arbitrary mutations in application-owned data. Package authors must submit requests for delayed behavior, incomplete animations and state changes that require rebuilding the element tree after its construction. A callback can submit a request without changing persistent widget data.

Input submitted by the application's event handler before an update now reaches that update. Callers that formerly submitted input after `begin_frame` must move those submissions before it to avoid one update of latency. Removing `GUIWindowInputAdapter::pending_events` changes the adapter layout and requires clients to rebuild.

## Alternatives considered
* Per-widget redraw flags: duplicate state and require an extra traversal instead of immediate aggregation.
* Treat every ordinary build-time invalidation as a future redraw: makes a static immediate-mode interface request updates forever.
* Clear requests after command generation: loses explicit animation/timer requests and contradicts frame-local aggregation.
* Use accumulated `f32 delta_time`: loses precision in long-running applications and permits clamped animation deltas to distort click timing after idle periods.
* Add waiting and presentation to GUI: couples a host-independent foundation to window and renderer scheduling policy.
* Buffer input in each host adapter. This duplicates storage policy, loses pre-frame input on the direct submission path and can reorder native input relative to other sources.
* Automatically request a redraw on input submission. This would turn every host pointer sample into an immediate GUI request and obscure the deadline chosen by GUI components.

## Version history
* **2026/12/11** Approved for the GUI foundation implementation, documentation and regression tests.
* **2026/12/13** Moved input batching into GUI and made the start of each update the input submission boundary.
* **2026/12/13** Clarified that GUI requests cover internal work. The application schedules frames for system events and application changes independently.
