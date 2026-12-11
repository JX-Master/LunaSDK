## Designed functionality
GUI supports arbitrary intervals between updates. A host can redraw continuously, wait for a timer, or remain idle until input or application work arrives. GUI reports its own need for another update through one context-wide summary, without owning an event loop, timer, render submission or presentation.

GUI components submit redraw requirements directly to `IContext`. The context merges each submission immediately into its current frame state. There are no per-element redraw flags and no traversal to collect them. The host combines `get_redraw_request()` with window events and application work when deciding whether to start a frame.

This API provides the GUI foundation. GUIWindow event-loop scheduling and EditorGUI widget-specific animation and timer submissions require separate integration before those packages can idle automatically.

## Concepts
### Who schedules a frame
The application can call `begin_frame` at any time. A result of `none` means GUI components have requested no further work. Input can still be pending, and an application can redraw before a GUI timer expires.

| Source | Example | How the application learns about it |
| --- | --- | --- |
| GUI component | A caret blink or unfinished animation | The component calls `request_redraw` and the host reads `get_redraw_request` |
| Window system | Keyboard input, pointer movement or a resized surface | The application handles the window event and schedules an update |
| Application | An asynchronous load changes the visible document | The application applies the result and schedules an update |

Only the first row contributes to the GUI summary. Several reasons to redraw can be satisfied by one update.

### Update time
`FrameDesc::time` is a finite, nonnegative `f64` time in seconds from a host-chosen monotonic epoch. Use the same epoch for the lifetime of a context, and never move backward. Equal timestamps deliberately freeze time. Advance it by the actual elapsed duration after idle periods; do not clamp it to a target frame interval.

GUI uses this timestamp as its sole behavioral clock, including mouse double-click and touch double-tap intervals. It does not accumulate `delta_time` or obtain system time for these decisions. `delta_time` remains host-supplied metadata used by existing higher-level packages. Keep it consistent with successive timestamps unless a package explicitly uses a clamped animation step. Supplying only `delta_time` leaves the GUI clock at its default zero.

Operational performance counters still measure system-clock durations of state cleanup, input routing, command generation and rendering. Those measurements do not affect GUI behavior or scheduling. See [[GUI Performance and Inspection]].

### Redraw request
`RedrawRequest` contains a `type` and `delay`:

| Type | Meaning | Priority |
| --- | --- | --- |
| `none` | GUI requests no further update. External events can still require one. | Lowest |
| `timed` | Update at the current frame's `time + delay`, in seconds. | Smaller delay wins |
| `immediate` | Update again without an idle wait. | Highest |

Call `request_redraw()` for an immediate request, or `request_redraw(delay)` with a positive finite number of seconds for a timed request. Nonpositive finite delays are immediate. A submission cannot downgrade an existing request. Only `begin_frame` resets the aggregate to `none`; querying, generating commands and rendering do not consume it.

The timed delay is relative to the frame timestamp, even when submitted late in a callback. It is not a new delay starting at query time. The host must subtract time spent building, rendering and presenting before it waits. An expired deadline requires immediate work.

### Draw-command invalidation
Ordinary element construction, layout and input routing before the first command generation are work for the current update. They do not request a second update on their own. A static completed frame can therefore return `none`.

When a GUI operation invalidates a generated command stream, GUI submits an immediate redraw request. Invalidating during generation also requests another update. Regenerating the commands preserves that request. Generation failures submit an immediate retry requirement and return the error for the host to handle.

GUI cannot observe arbitrary writes through callback data, bound values or boxed state pointers. A control that needs another build after changing its own state should call `request_redraw`. When application data changes independently, the application schedules a frame directly.

### Frame generations
Generation numbers count `begin_frame` calls. Frame-local handle validation, state lifetime and previous-update layout history retain their update-based meaning. Waiting for an hour does not advance generations or expire `next_frame` state. Frame-local trees and commands remain available until the next update or a documented mutation invalidates them.

## Programming guide
### Initialize and build
Initialize GUI and create a context as described in [[GUI Overview]]. At each actual update, supply logical size, render-target size and a monotonic timestamp. A continuously running host should supply the timestamp too.

```cpp
GUI::FrameDesc frame;
frame.logical_size = logical_size;
frame.render_size = render_size;
frame.time = monotonic_seconds;
frame.delta_time = (f32)(monotonic_seconds - previous_update_seconds);
context->add_input_events(input_events);
context->begin_frame(frame);
```

The example submits one batch. A window handler can instead call `add_input_event` as each event arrives. GUIWindow already does this for translated input. Both APIs only queue input. They preserve the current GUI request, including a pending timer. `begin_frame` takes all pending input for this update and resets the GUI request. If an event arrives during the update, the application must account for it when scheduling the following frame.

Once the host decides to draw, window-backed code can call `GUIWindow::update_input` just before `begin_frame` to sample the pointer. Build elements, run layout and route this frame's batch as described in [[GUI Input and Interaction]]. No placeholder updates are required while idle.

### Submit from controls
All context access remains on the owning thread. Update code and draw callbacks may submit requests. A draw callback may submit a request without mutating the element tree or application data.

```cpp
// An animation has not yet reached its target.
if(animation_running) context->request_redraw();

// A discrete visual change is due at a known time in the same epoch as frame.time.
if(blink_active) context->request_redraw(next_blink_time - context->get_frame_desc().time);
```

Each update must resubmit ongoing animation and timer needs. Once a control becomes static or disappears, simply stop submitting; there is nothing to clear in the element or state object. Do not use an immediate request merely because a pointer is held down or a text field is focused when no visual or behavioral work is due.

### Handle external work
`request_redraw` only updates the context's summary. It cannot wake a sleeping event thread. A worker can use `Window::post_event` to deliver a background result to that thread. The application handler applies the result and schedules a frame if visible data changed. Window input and background completions need no call to `request_redraw`. See [[Application Event Posting]].

### Read and schedule
Read the summary after all GUI update code and draw callbacks, including callbacks invoked lazily by `IRenderer::render`. Use the earliest GUI or application deadline to bound the event wait. Skip waiting when work is already due. After dispatch, check all sources again before deciding whether to draw.

```cpp
GUI::RedrawRequest request = context->get_redraw_request();
bool gui_due = request.type == GUI::RedrawRequestType::immediate;
if(request.type == GUI::RedrawRequestType::timed)
{
    gui_due = now >= context->get_frame_desc().time + request.delay;
}
if(window_needs_frame || application_needs_frame || gui_due)
{
    // Consume the host's reasons before updating so new events can schedule another frame.
    window_needs_frame = false;
    application_needs_frame = false;
    frame.delta_time = (f32)(now - frame.time);
    frame.time = now;
    context->begin_frame(frame);
    // Build, route input, render and present.
}
```

`now` is the current host monotonic time. The example uses two application-owned conditions to illustrate the decision after the first frame. Schedule that first frame when the surface becomes ready. Preserve the absolute deadline across unrelated wakeups. If the host redraws early, active components should submit their remaining delay again relative to the new frame time.

When no source requires an update, the host can skip GUI updates, rendering and presentation. An unrelated event can wake the host without requiring a frame.

### Shutdown
Stop host callbacks and background producers that access the context before releasing it. Release the context and renderer before closing the modules they use. GUI owns no redraw timer or waiting thread to cancel.
