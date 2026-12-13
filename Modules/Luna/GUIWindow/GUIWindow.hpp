/*!
* This file is a portion of LunaSDK.
* For conditions of distribution and use, see the disclaimer
* and license in LICENSE.txt
*
* @file GUIWindow.hpp
* @author JXMaster
* @date 2026/5/21
*/
#pragma once
#include <Luna/GUI/GUI.hpp>
#include <Luna/Runtime/Module.hpp>
#include <Luna/Window/Window.hpp>

#ifndef LUNA_GUI_WINDOW_API
#define LUNA_GUI_WINDOW_API
#endif

namespace Luna
{
    namespace GUIWindow
    {
        //! Translates one Window event and queues it directly in the specified GUI context.
        //! @param[in] event The original event received by the application's Window event handler.
        //! @param[in] window The target window. Events for other windows are ignored.
        //! @param[in] gui The context that receives translated input.
        //! @return Returns `true` if input was queued. The application can still process the original event.
        //! @remark The next @ref GUI::IContext::begin_frame takes the submitted input. This call also works
        //! inside a frame, in which case the event is processed in the following frame.
        //! The host can use the return value to schedule an update. Translation does not request a GUI redraw.
        LUNA_GUI_WINDOW_API bool handle_window_event(object_t event, Window::IWindow* window, GUI::IContext* gui);

        //! Converts the current GUI redraw request to an idle wait budget for `Window::process_events`.
        //! @param[in] gui The context whose request to query.
        //! @param[in] current_time Current monotonic time in seconds, using the same epoch as @ref GUI::FrameDesc::time.
        //! @return Returns `U32_MAX` for no request, zero for immediate or expired requests, or the remaining
        //! delay rounded up to milliseconds and capped at `U32_MAX - 1`.
        //! @remark This query preserves the request and performs no wait. Account for pending input, other windows
        //! and application work separately. Recompute the budget after each return from event processing.
        LUNA_GUI_WINDOW_API u32 get_redraw_timeout_ms(GUI::IContext* gui, f64 current_time);

        //! Synchronizes per-frame text input/IME state with GUI.
        //! @remark Call this after GUI elements have been built, laid out and routed for the frame.
        LUNA_GUI_WINDOW_API RV update_text_input(Window::IWindow* window, GUI::IContext* gui);

        //! Synchronizes per-frame pointer state and clipboard callbacks with GUI.
        //! @remark Call immediately before @ref GUI::IContext::begin_frame once an update is due.
        //! This submits a pointer sample. Window events already queued in the context need no flushing.
        LUNA_GUI_WINDOW_API void update_input(Window::IWindow* window, GUI::IContext* gui);

        //! Gets the GUIWindow module.
        LUNA_GUI_WINDOW_API Module* module_gui_window();
    }
}
