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
#include <Luna/Runtime/Ref.hpp>
#include <Luna/Window/Window.hpp>

#ifndef LUNA_GUI_WINDOW_API
#define LUNA_GUI_WINDOW_API
#endif

namespace Luna
{
    namespace GUIWindow
    {
        //! Bridges Window events into one GUI context.
        struct GUIWindowInputAdapter
        {
            //! Window whose events should be routed.
            Ref<Window::IWindow> window;
            //! GUI context that receives translated events.
            Ref<GUI::IContext> gui;
            //! Event handler active before this adapter was installed.
            void(*next_event_handler)(object_t event, void* userdata) = nullptr;
            //! User data for @ref next_event_handler.
            void* next_event_userdata = nullptr;
            //! Whether to forward original events to @ref next_event_handler for application handling and scheduling.
            bool forward_events = true;
        };

        //! Translates one Window event and queues it directly in the specified GUI context.
        //! @return Returns `true` if the event is translated to a GUI input event.
        //! @remark The next @ref GUI::IContext::begin_frame takes the submitted input. This call also works
        //! inside a frame, in which case the event is processed in the following frame.
        //! The host can use the return value to schedule an update. Translation does not request a GUI redraw.
        LUNA_GUI_WINDOW_API bool handle_window_event(object_t event, Window::IWindow* window, GUI::IContext* gui);

        //! Installs a Window event handler that submits matching input directly through @ref handle_window_event.
        LUNA_GUI_WINDOW_API void install_window_event_handler(GUIWindowInputAdapter* adapter);

        //! Restores the event handler that was active before @ref install_window_event_handler.
        LUNA_GUI_WINDOW_API void uninstall_window_event_handler(GUIWindowInputAdapter* adapter);

        //! Synchronizes per-frame text input/IME state with GUI.
        //! @remark Call this after GUI elements have been built, laid out and routed for the frame.
        LUNA_GUI_WINDOW_API RV update_text_input(Window::IWindow* window, GUI::IContext* gui);

        //! Synchronizes per-frame adapter text input/IME state with GUI.
        //! @remark Call this after GUI elements have been built, laid out and routed for the frame.
        LUNA_GUI_WINDOW_API RV update_text_input(GUIWindowInputAdapter* adapter);

        //! Synchronizes per-frame pointer state and clipboard callbacks with GUI.
        //! @remark Call immediately before @ref GUI::IContext::begin_frame once an update is due.
        //! This submits a pointer sample. Window events already queued in the context need no flushing.
        LUNA_GUI_WINDOW_API void update_input(Window::IWindow* window, GUI::IContext* gui);

        //! Synchronizes pointer state and clipboard callbacks immediately before @ref GUI::IContext::begin_frame.
        LUNA_GUI_WINDOW_API void update_input(GUIWindowInputAdapter* adapter);

        LUNA_GUI_WINDOW_API Module* module_gui_window();
    }
}
