# EditorGUI On-demand Redrawing

## Designed functionality

EditorGUI controls can run with arbitrary intervals between updates. A static interface can wait indefinitely for the next input or application event. A moving tab indicator needs successive updates. A blinking caret needs an update only at its next change of visibility.

EditorGUI submits its internal work to the same GUI context as custom controls. The application reads one combined request after drawing. See [[GUI On-demand Redrawing]] for the request priorities, time units and window wait conversion.

## Concepts

### Animation and time

Every update uses the host's monotonic `GUI::FrameDesc::time` in seconds. This applies to continuously rendered interfaces as well. A new transition starts when its target changes. A reversal starts from the interpolated value at that time. Sleeping before an input does not advance an animation triggered by that input. Equal timestamps keep the animation at the same position.

Buttons animate hover and press states. Selectables, checkboxes, radio buttons and switches animate their visual selection. Single-selection button groups, tab bars and docked panels animate selection indicators. An unfinished transition requests an immediate update. A completed transition uses its exact target and stops requesting updates. A button group with a zero animation duration switches directly to the new position.

### Discrete changes

| Control | Next update | When the control stops requesting updates |
| --- | --- | --- |
| Editable text field | Show the caret for 0.55 seconds and hide it for 0.45 seconds each cycle. Editing or moving the caret restarts the cycle. | Focus leaves, the field becomes read-only or disabled, or the field disappears. |
| Tooltip | Request the time remaining until continuous hover reaches `TooltipDesc::delay` (0.35 seconds by default). | The owner loses hover or the tooltip is visible and stationary. Removing a visible tooltip takes one rebuild. |
| Dynamic overlay scrollbar | Animate the fade in, wait until 0.85 seconds after activity and animate the fade out. | A fully visible bar stays still during hover or capture. A hidden bar, a view without overflow and a fixed scrollbar need no timer. |

An early frame resubmits the time remaining to the original deadline. A late frame samples the current phase. The application does not have to replay missed changes. The same caret rules apply to scalar drag controls in text entry mode.

### Tree rebuilds

Construction precedes input routing. A click on a collapsed tree node can change its open state after the application has already skipped the children. The control requests an immediate update so the application submits those children on the next build. This applies even with animations disabled.

Other examples include switching a tab or dock panel, opening or dismissing a popup, navigating menus, opening a color picker and entering or leaving direct numeric editing. Fixed-height virtual tables request a rebuild if the final viewport exposes omitted rows. A same-frame relayout can reposition existing elements but cannot supply missing children.

## Programming guide

### Initialize and update

Initialize the EditorGUI module, context, font and style as in [[GUI Overview]]. Queue input before `begin_frame` as described in [[GUI Input and Interaction]]. Supply a fresh timestamp for each actual update. Reuse the same context and stable widget IDs across updates.

1. Build the visible controls, including tooltip declarations for owners that are currently visible. Call `begin_tooltip` or `set_item_tooltip` even while the tooltip itself is hidden.
2. Apply layout and call `route_input()` once. Call `EditorGUI::resolve_interactions` once to consume the current actions. Query click handles after routing. A query during construction reads the previous routing pass.
3. If `relayout_requested` is true, apply layout again before drawing. Apply application changes and schedule any application-owned rebuilds. Neither `value_changed` nor `relayout_requested` by itself specifies a future update.
4. Generate draw commands or render, then read `get_redraw_request()`. Combine it with application deadlines, pending work and system events. Input and changes to application data can schedule an earlier frame directly.

For example, this control is submitted during construction. Its owner and hint use stable IDs.

```cpp
auto button = EditorGUI::text_button(context, context->make_id("save"), "Save");
EditorGUI::set_item_tooltip(context, context->make_id("save_hint"), button, "Save the document");
```

After finishing the rest of the tree, resolve the current click and read the combined request. Here `root` and `bounds` describe the completed layer.

```cpp
luexp(EditorGUI::layout_tree(context, root, bounds));
context->route_input();
EditorGUI::ResolveResult resolved = EditorGUI::resolve_interactions(context);
if(EditorGUI::is_item_clicked(context, button)) save_document();
if(resolved.relayout_requested) luexp(EditorGUI::layout_tree(context, root, bounds));
luexp(context->generate_draw_commands());
GUI::RedrawRequest next = context->get_redraw_request();
```

Moving over the button starts the hover transition and the tooltip interval together. Immediate updates take priority until the button settles. The remaining tooltip delay then becomes the next request. A stationary pointer needs no additional input to display the hint.

### Bind values and handle commands

Keep bound values alive through resolution and command generation unless the control documents a shorter lifetime. A checkable menu item toggles its boolean during interaction resolution. Normal menu commands can use the returned handle after routing. For callers that query a menu item during construction, EditorGUI keeps the menu available for the next build so the click can still be read. Use one query phase per command to avoid processing it twice.

A combo can use a build-local integer. Resolution records the selected index and closes the popup. The next call to `combo` with the same ID applies the index to that call's binding before returning. This lets the caller convert between an enum and an index without retaining a pointer to a local variable.

### Shutdown

Stop sending input and application callbacks to the context before releasing it. No EditorGUI timer needs cancellation. Release the context and renderer before shutting down their modules.
