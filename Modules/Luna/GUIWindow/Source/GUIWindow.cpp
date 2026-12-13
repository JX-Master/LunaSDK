/*!
* This file is a portion of LunaSDK.
* For conditions of distribution and use, see the disclaimer
* and license in LICENSE.txt
*
* @file GUIWindow.cpp
* @author JXMaster
* @date 2026/5/21
*/
#include <Luna/Runtime/PlatformDefines.hpp>
#define LUNA_GUI_WINDOW_API LUNA_EXPORT
#include "../GUIWindow.hpp"
#include "GUIWindowShared.hpp"
#include <Luna/HID/HID.hpp>
#include <Luna/HID/Keyboard.hpp>
#include <Luna/Window/Event.hpp>

namespace Luna
{
    namespace GUIWindow
    {
        static GUI::PointerButton to_gui_button(HID::MouseButton button)
        {
            switch(button)
            {
            case HID::MouseButton::left: return GUI::PointerButton::left;
            case HID::MouseButton::right: return GUI::PointerButton::right;
            case HID::MouseButton::middle: return GUI::PointerButton::middle;
            case HID::MouseButton::function1: return GUI::PointerButton::extra1;
            case HID::MouseButton::function2: return GUI::PointerButton::extra2;
            default: return GUI::PointerButton::left;
            }
        }

        static GUI::KeyModifierFlag get_gui_modifiers()
        {
            u8 flags = 0;
            if(HID::get_key_state(KeyCode::ctrl)) flags |= (u8)GUI::KeyModifierFlag::ctrl;
            if(HID::get_key_state(KeyCode::shift)) flags |= (u8)GUI::KeyModifierFlag::shift;
            if(HID::get_key_state(KeyCode::menu)) flags |= (u8)GUI::KeyModifierFlag::alt;
            if(HID::get_key_state(KeyCode::system)) flags |= (u8)GUI::KeyModifierFlag::system;
            return (GUI::KeyModifierFlag)flags;
        }

        static bool translate_gui_window_event(object_t event, Window::IWindow* window, GUI::InputEvent& ge)
        {
            if(!window) return false;
            auto window_event = cast_object<Window::WindowEvent>(event);
            if(!window_event || window_event->window != window) return false;

            ge = GUI::InputEvent();
            if(cast_object<Window::WindowMouseEnterEvent>(event))
            {
                if(!get_client_mouse_pos(window, ge.position)) return false;
                ge.type = GUI::InputEventType::pointer_enter;
            }
            else if(cast_object<Window::WindowMouseLeaveEvent>(event))
            {
                ge.type = GUI::InputEventType::pointer_leave;
                ge.position = get_client_mouse_pos_unchecked(window);
            }
            else if(auto e = cast_object<Window::WindowMouseMoveEvent>(event))
            {
                ge.position = Float2U((f32)e->x, (f32)e->y);
                if(is_client_position_valid(window, ge.position) || get_client_mouse_pos(window, ge.position))
                {
                    ge.type = GUI::InputEventType::pointer_move;
                }
                else
                {
                    ge.type = GUI::InputEventType::pointer_leave;
                    ge.position = get_client_mouse_pos_unchecked(window);
                }
            }
            else if(auto e = cast_object<Window::WindowMouseDownEvent>(event))
            {
                if(!get_client_mouse_pos(window, ge.position)) return false;
                ge.type = GUI::InputEventType::pointer_down;
                ge.button = to_gui_button(e->button);
            }
            else if(auto e = cast_object<Window::WindowMouseUpEvent>(event))
            {
                ge.type = GUI::InputEventType::pointer_up;
                ge.position = get_client_mouse_pos_unchecked(window);
                ge.button = to_gui_button(e->button);
            }
            else if(auto e = cast_object<Window::WindowScrollEvent>(event))
            {
                if(!get_client_mouse_pos(window, ge.position)) return false;
                ge.type = GUI::InputEventType::pointer_wheel;
                ge.wheel_delta = Float2U(e->scroll_x, e->scroll_y);
            }
            else if(auto e = cast_object<Window::WindowTouchEvent>(event))
            {
                ge.position = Float2U(e->x, e->y);
                ge.device_id = e->device_id;
                ge.touch_id = e->id;
                if(cast_object<Window::WindowTouchDownEvent>(event))
                {
                    if(!is_client_position_valid(window, ge.position)) return false;
                    ge.type = GUI::InputEventType::touch_down;
                }
                else if(cast_object<Window::WindowTouchMoveEvent>(event)) ge.type = GUI::InputEventType::touch_move;
                else if(cast_object<Window::WindowTouchUpEvent>(event)) ge.type = GUI::InputEventType::touch_up;
                else if(cast_object<Window::WindowTouchCancelEvent>(event)) ge.type = GUI::InputEventType::touch_cancel;
                else return false;
            }
            else if(auto e = cast_object<Window::WindowKeyDownEvent>(event))
            {
                ge.type = GUI::InputEventType::key_down;
                ge.key = e->key;
                ge.modifiers = get_gui_modifiers();
            }
            else if(auto e = cast_object<Window::WindowKeyUpEvent>(event))
            {
                ge.type = GUI::InputEventType::key_up;
                ge.key = e->key;
                ge.modifiers = get_gui_modifiers();
            }
            else if(auto e = cast_object<Window::WindowInputTextEvent>(event))
            {
                ge.type = GUI::InputEventType::text_utf8;
                ge.text = e->text;
            }
            else if(cast_object<Window::WindowInputFocusEvent>(event))
            {
                ge.type = GUI::InputEventType::focus;
            }
            else if(cast_object<Window::WindowLoseInputFocusEvent>(event))
            {
                ge.type = GUI::InputEventType::blur;
            }
            else
            {
                return false;
            }
            return true;
        }

        static bool make_navigation_event(const GUI::InputEvent& key_event, GUI::InputEvent& nav_event)
        {
            if(key_event.type != GUI::InputEventType::key_down)
            {
                return false;
            }
            nav_event = GUI::InputEvent();
            nav_event.device_id = key_event.device_id;
            nav_event.modifiers = key_event.modifiers;
            switch(key_event.key)
            {
            case KeyCode::left:
                nav_event.type = GUI::InputEventType::navigation_dpad;
                nav_event.navigation_direction = GUI::NavigationDirection::left;
                return true;
            case KeyCode::right:
                nav_event.type = GUI::InputEventType::navigation_dpad;
                nav_event.navigation_direction = GUI::NavigationDirection::right;
                return true;
            case KeyCode::up:
                nav_event.type = GUI::InputEventType::navigation_dpad;
                nav_event.navigation_direction = GUI::NavigationDirection::up;
                return true;
            case KeyCode::down:
                nav_event.type = GUI::InputEventType::navigation_dpad;
                nav_event.navigation_direction = GUI::NavigationDirection::down;
                return true;
            case KeyCode::tab:
                nav_event.type = GUI::InputEventType::navigation_move;
                nav_event.navigation_move = ((u8)key_event.modifiers & (u8)GUI::KeyModifierFlag::shift) ?
                    GUI::NavigationMove::backward : GUI::NavigationMove::forward;
                return true;
            case KeyCode::enter:
                nav_event.type = GUI::InputEventType::navigation_confirm;
                return true;
            case KeyCode::esc:
                nav_event.type = GUI::InputEventType::navigation_back;
                return true;
            default:
                return false;
            }
        }

        LUNA_GUI_WINDOW_API bool handle_window_event(object_t event, Window::IWindow* window, GUI::IContext* gui)
        {
            if(!window || !gui) return false;
            GUI::InputEvent ge;
            if(!translate_gui_window_event(event, window, ge)) return false;
            gui->add_input_event(ge);
            GUI::InputEvent nav_event;
            if(make_navigation_event(ge, nav_event))
            {
                gui->add_input_event(nav_event);
            }
            return true;
        }

        LUNA_GUI_WINDOW_API u32 get_redraw_timeout_ms(GUI::IContext* gui, f64 current_time)
        {
            lucheck(gui && current_time >= 0.0 && current_time <= F64_MAX);
            GUI::RedrawRequest request = gui->get_redraw_request();
            if(request.type == GUI::RedrawRequestType::none) return U32_MAX;
            if(request.type == GUI::RedrawRequestType::immediate) return 0;

            f64 deadline = gui->get_frame_desc().time + request.delay;
            if(current_time >= deadline) return 0;
            f64 remaining = deadline - current_time;
            if(remaining >= (f64)(U32_MAX - 1) / 1000.0) return U32_MAX - 1;
            // Check the whole-millisecond wait in the frame clock's epoch. Subtracting large
            // timestamps can otherwise make an exact millisecond boundary round up twice.
            u32 ms = (u32)(remaining * 1000.0);
            return current_time + (f64)ms / 1000.0 < deadline ? ms + 1 : ms;
        }

        static void update_pointer_state(Window::IWindow* window, GUI::IContext* gui)
        {
            GUI::InputEvent event;
            if(get_client_mouse_pos(window, event.position))
            {
                event.type = GUI::InputEventType::pointer_move;
            }
            else
            {
                event.type = GUI::InputEventType::pointer_leave;
                event.position = get_client_mouse_pos_unchecked(window);
            }
            gui->add_input_event(event);
        }

        LUNA_GUI_WINDOW_API void update_input(Window::IWindow* window, GUI::IContext* gui)
        {
            if(!window || !gui) return;
            GUI::ClipboardIO clipboard_io;
            clipboard_io.get_text = get_window_clipboard_text;
            clipboard_io.set_text = set_window_clipboard_text;
            gui->set_clipboard_io(clipboard_io);
            update_pointer_state(window, gui);
        }

        LUNA_GUI_WINDOW_API RV update_text_input(Window::IWindow* window, GUI::IContext* gui)
        {
            if(!window || !gui) return ok;
            lutry
            {
                GUI::ClipboardIO clipboard_io;
                clipboard_io.get_text = get_window_clipboard_text;
                clipboard_io.set_text = set_window_clipboard_text;
                gui->set_clipboard_io(clipboard_io);

                GUI::TextInputState state = gui->get_text_input_state();
                if(state.active)
                {
                    if(!window->is_text_input_active())
                    {
                        luexp(window->begin_text_input());
                    }
                    luexp(window->set_text_input_area(to_window_text_input_rect(state.rect), state.cursor));
                }
                else if(window->is_text_input_active())
                {
                    luexp(window->end_text_input());
                }
            }
            lucatchret;
            return ok;
        }
    }
}
