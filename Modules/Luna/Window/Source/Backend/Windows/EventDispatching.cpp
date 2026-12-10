/*!
* This file is a portion of LunaSDK.
* For conditions of distribution and use, see the disclaimer
* and license in LICENSE.txt
* 
* @file EventDispatching.cpp
* @author JXMaster
* @date 2025/10/3
*/
#include <Luna/Runtime/PlatformDefines.hpp>
#define LUNA_WINDOW_API LUNA_EXPORT
#include "WindowsWindowImpl.hpp"
#include <windowsx.h>
#include <shellapi.h>
#include <Luna/Runtime/Unicode.hpp>
#include "../../../Event.hpp"
#include "../../Event.hpp"
#include <Luna/Runtime/TSAssert.hpp>
#include <Luna/Runtime/StackAllocator.hpp>

#pragma comment(lib, "Shell32.lib")

namespace Luna
{
    namespace Window
    {
        static KeyCode translate_virtual_key(int vk)
        {
            if (vk >= 0x30 && vk <= 0x39)
            {
                return (KeyCode)((u16)KeyCode::num0 + vk - 0x30);
            }
            if (vk >= 0x41 && vk <= 0x5A)
            {
                return (KeyCode)((u16)KeyCode::a + vk - 0x41);
            }
            if (vk >= VK_F1 && vk <= VK_F12)
            {
                return (KeyCode)((u16)KeyCode::f1 + vk - VK_F1);
            }
            if (vk >= VK_NUMPAD0 && vk <= VK_NUMPAD9)
            {
                return (KeyCode)((u16)KeyCode::numpad0 + vk - VK_NUMPAD0);
            }
            switch (vk)
            {
            case VK_ESCAPE:        return KeyCode::esc;
            case VK_OEM_3:        return KeyCode::grave;
            case VK_OEM_PLUS:    return KeyCode::equal;
            case VK_OEM_MINUS:    return KeyCode::minus;
            case VK_BACK:        return KeyCode::backspace;
            case VK_TAB:        return KeyCode::tab;
            case VK_CAPITAL:    return KeyCode::caps_lock;
            case VK_RETURN:        return KeyCode::enter;
            case VK_LCONTROL:    return KeyCode::l_ctrl;
            case VK_RCONTROL:    return KeyCode::r_ctrl;
            case VK_CONTROL:    return KeyCode::ctrl;
            case VK_LSHIFT:        return KeyCode::l_shift;
            case VK_RSHIFT:        return KeyCode::r_shift;
            case VK_SHIFT:        return KeyCode::shift;
            case VK_LMENU:        return KeyCode::l_menu;
            case VK_RMENU:        return KeyCode::r_menu;
            case VK_MENU:        return KeyCode::menu;
            case VK_LWIN:        return KeyCode::l_system;
            case VK_RWIN:        return KeyCode::r_system;
            case VK_APPS:        return KeyCode::apps;
            case VK_SPACE:        return KeyCode::spacebar;
            case VK_OEM_4:        return KeyCode::l_branket;
            case VK_OEM_6:        return KeyCode::r_branket;
            case VK_OEM_5:        return KeyCode::backslash;
            case VK_OEM_1:        return KeyCode::semicolon;
            case VK_OEM_7:        return KeyCode::quote;
            case VK_OEM_COMMA:    return KeyCode::comma;
            case VK_OEM_PERIOD:    return KeyCode::period;
            case VK_OEM_2:        return KeyCode::slash;
            case VK_SNAPSHOT:    return KeyCode::print_screen;
            case VK_SCROLL:        return KeyCode::scroll_lock;
            case VK_PAUSE:        return KeyCode::pause;
            case VK_INSERT:        return KeyCode::insert;
            case VK_HOME:        return KeyCode::home;
            case VK_PRIOR:        return KeyCode::page_up;
            case VK_NEXT:        return KeyCode::page_down;
            case VK_DELETE:        return KeyCode::del;
            case VK_END:        return KeyCode::end;
            case VK_LEFT:        return KeyCode::left;
            case VK_UP:            return KeyCode::up;
            case VK_RIGHT:        return KeyCode::right;
            case VK_DOWN:        return KeyCode::down;
            case VK_NUMLOCK:    return KeyCode::num_lock;
            case VK_DECIMAL:    return KeyCode::numpad_decimal;
            case VK_ADD:        return KeyCode::numpad_add;
            case VK_SUBTRACT:    return KeyCode::numpad_subtract;
            case VK_MULTIPLY:    return KeyCode::numpad_multiply;
            case VK_DIVIDE:        return KeyCode::numpad_divide;
            //case VK_CLEAR:        return KeyCode::clear;
            // Native messages can contain reserved keys or keys that KeyCode does not represent.
            default: return KeyCode::unknown;
            }
        }

        static HWND g_post_event_window = nullptr;
        static constexpr UINT POSTED_EVENT_MESSAGE = WM_APP + 0x31;
        static constexpr const wchar_t* POSTED_EVENT_CLASS = L"LunaPostedEventWindow";

        static LRESULT CALLBACK posted_event_window_proc(HWND window, UINT message, WPARAM wparam, LPARAM lparam)
        {
            if(message == POSTED_EVENT_MESSAGE)
            {
                ObjRef event;
                event.attach((object_t)lparam);
                if(g_event_dispatching_initialized && event) dispatch_event_to_handler(event.get());
                return 0;
            }
            return DefWindowProcW(window, message, wparam, lparam);
        }

        RV init_event_dispatching()
        {
            WNDCLASSEXW desc = {};
            desc.cbSize = sizeof(desc);
            desc.hInstance = GetModuleHandleW(nullptr);
            desc.lpfnWndProc = posted_event_window_proc;
            desc.lpszClassName = POSTED_EVENT_CLASS;
            if(!RegisterClassExW(&desc))
                return set_error(E_BAD_PLATFORM_CALL, "RegisterClassExW for posted events failed: %lu", GetLastError());
            g_post_event_window = CreateWindowExW(0, POSTED_EVENT_CLASS, L"", 0,
                0, 0, 0, 0, HWND_MESSAGE, nullptr, desc.hInstance, nullptr);
            if(!g_post_event_window)
            {
                DWORD error = GetLastError();
                UnregisterClassW(POSTED_EVENT_CLASS, desc.hInstance);
                return set_error(E_BAD_PLATFORM_CALL, "CreateWindowExW for posted events failed: %lu", error);
            }
            return ok;
        }

        void close_event_dispatching()
        {
            MSG message;
            while(PeekMessageW(&message, g_post_event_window,
                POSTED_EVENT_MESSAGE, POSTED_EVENT_MESSAGE, PM_REMOVE))
            {
                object_release((object_t)message.lParam);
            }
            DestroyWindow(g_post_event_window);
            g_post_event_window = nullptr;
            UnregisterClassW(POSTED_EVENT_CLASS, GetModuleHandleW(nullptr));
        }

        RV platform_post_event(object_t event)
        {
            object_retain(event);
            if(!PostMessageW(g_post_event_window, POSTED_EVENT_MESSAGE, 0, (LPARAM)event))
            {
                DWORD error = GetLastError();
                object_release(event);
                return set_error(error == ERROR_NOT_ENOUGH_QUOTA ? E_NOT_READY : E_BAD_PLATFORM_CALL,
                    "PostMessageW failed: %lu", error);
            }
            return ok;
        }

        static bool pump_windows_events()
        {
            MSG msg;
            bool processed = false;
            while (PeekMessageW(&msg, NULL, 0, 0, PM_REMOVE))
            {
                processed = true;
                TranslateMessage(&msg);
                DispatchMessageW(&msg);
            }
            return processed;
        }

        RV platform_process_events(u32 timeout_ms)
        {
            u64 generation = g_event_dispatch_generation;
            if(pump_windows_events() || generation != g_event_dispatch_generation || !timeout_ms) return ok;
            DWORD result = MsgWaitForMultipleObjectsEx(0, nullptr, timeout_ms,
                QS_ALLINPUT, MWMO_INPUTAVAILABLE);
            if(result == WAIT_FAILED)
                return set_error(E_BAD_PLATFORM_CALL, "MsgWaitForMultipleObjectsEx failed: %lu", GetLastError());
            pump_windows_events();
            return ok;
        }

        template <typename T>
        static void dispatch_touch(Window* window, const NativeTouchContact& contact)
        {
            auto event = new_object<T>();
            event->window = window;
            event->device_id = contact.device_id;
            event->id = contact.id;
            event->x = contact.position.x;
            event->y = contact.position.y;
            dispatch_event_to_handler(event.object());
        }

        static void cancel_native_touches(Window* window)
        {
            // Remove state before calling user code, which may close the window or reenter message handling.
            Vector<NativeTouchContact> contacts = move(window->m_touch_contacts);
            for(const NativeTouchContact& contact : contacts) dispatch_touch<WindowTouchCancelEvent>(window, contact);
        }

        static bool handle_native_touch(Window* window, UINT message, WPARAM wparam)
        {
            u32 id = GET_POINTERID_WPARAM(wparam);
            usize index = 0;
            while(index < window->m_touch_contacts.size() && window->m_touch_contacts[index].id != id) ++index;
            bool known = index < window->m_touch_contacts.size();
            POINTER_INFO info = {};
            bool have_info = GetPointerInfo(id, &info) != FALSE;
            POINTER_INPUT_TYPE type = PT_POINTER;
            if(have_info) type = info.pointerType;
            else GetPointerType(id, &type);
            if(type != PT_TOUCH && !known) return false;
            if(message == WM_POINTERCAPTURECHANGED || (have_info && (info.pointerFlags & POINTER_FLAG_CANCELED)))
            {
                if(known)
                {
                    NativeTouchContact contact = window->m_touch_contacts[index];
                    window->m_touch_contacts.erase(window->m_touch_contacts.begin() + index);
                    dispatch_touch<WindowTouchCancelEvent>(window, contact);
                }
                return true;
            }
            if(message != WM_POINTERDOWN && message != WM_POINTERUPDATE && message != WM_POINTERUP) return true;
            if(!have_info)
            {
                // An interrupted contact must not remain active when native position retrieval fails.
                if(known)
                {
                    NativeTouchContact contact = window->m_touch_contacts[index];
                    window->m_touch_contacts.erase(window->m_touch_contacts.begin() + index);
                    dispatch_touch<WindowTouchCancelEvent>(window, contact);
                }
                return true;
            }
            POINT position = info.ptPixelLocation;
            if(!ScreenToClient(window->m_hwnd, &position)) return true;
            NativeTouchContact contact;
            contact.id = id;
            contact.device_id = (u64)(usize)info.sourceDevice;
            contact.position = Float2U((f32)position.x, (f32)position.y);
            if(message == WM_POINTERDOWN)
            {
                if(known)
                {
                    NativeTouchContact previous = window->m_touch_contacts[index];
                    window->m_touch_contacts.erase(window->m_touch_contacts.begin() + index);
                    dispatch_touch<WindowTouchCancelEvent>(window, previous);
                    if(window->is_closed()) return true;
                }
                window->m_touch_contacts.push_back(contact);
                dispatch_touch<WindowTouchDownEvent>(window, contact);
            }
            else if(known)
            {
                // Keep the original device identity throughout the contact, including its terminal event.
                contact.device_id = window->m_touch_contacts[index].device_id;
                if(message == WM_POINTERUP)
                {
                    window->m_touch_contacts.erase(window->m_touch_contacts.begin() + index);
                    dispatch_touch<WindowTouchUpEvent>(window, contact);
                }
                else
                {
                    window->m_touch_contacts[index] = contact;
                    dispatch_touch<WindowTouchMoveEvent>(window, contact);
                }
            }
            return true;
        }

        static bool is_touch_compatibility_mouse(UINT message)
        {
            switch(message)
            {
            case WM_MOUSEMOVE:
            case WM_LBUTTONDOWN: case WM_LBUTTONUP:
            case WM_RBUTTONDOWN: case WM_RBUTTONUP:
            case WM_MBUTTONDOWN: case WM_MBUTTONUP:
            case WM_XBUTTONDOWN: case WM_XBUTTONUP:
            case WM_MOUSEWHEEL: case WM_MOUSEHWHEEL:
                // Windows marks compatibility mouse input from touch with MI_WP_SIGNATURE and its touch bit.
                return ((ULONG_PTR)GetMessageExtraInfo() & 0xFFFFFF80) == 0xFF515780;
            default: return false;
            }
        }

        static void dispatch_text_input(Window* window, c32 character)
        {
            c8 buf[4];
            R<usize> size = utf8_encode_char(buf, sizeof(buf), character);
            if(failed(size)) return;
            auto event = new_object<WindowInputTextEvent>();
            event->window = window;
            event->text.append(buf, size.get());
            dispatch_event_to_handler(event.object());
        }
    }
}

LRESULT CALLBACK luna_window_win_proc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
    using namespace Luna;
    using namespace Luna::Window;
    Luna::Window::Window* pw = (Luna::Window::Window*)::GetWindowLongPtrW(hWnd, GWLP_USERDATA);
    if (!pw || pw->m_destructing)
    {
        // If the window object is not ready, we simply do not handle all messages.
        return DefWindowProcW(hWnd, msg, wParam, lParam);
    }
    if(is_touch_compatibility_mouse(msg)) return 0;
    switch (msg)
    {
    case WM_POINTERDOWN:
    case WM_POINTERUPDATE:
    case WM_POINTERUP:
    case WM_POINTERENTER:
    case WM_POINTERLEAVE:
    case WM_POINTERCAPTURECHANGED:
        if(handle_native_touch(pw, msg, wParam)) return 0;
        break;
    case WM_CLOSE:
        {
            auto event = new_object<WindowRequestCloseEvent>();
            event->window = pw;
            event->do_close = true;
            dispatch_event_to_handler(event.object());
            if(event->do_close)
            {
                return DefWindowProcW(hWnd, msg, wParam, lParam);
            }
        }
        return 0;
    case WM_DESTROY:
        {
            cancel_native_touches(pw);
            if(!pw->m_destructing)
            {
                auto event = new_object<WindowClosedEvent>();
                event->window = pw;
                dispatch_event_to_handler(event.object());
            }
        }
        if(pw->m_hwnd)
        {
            pw->m_hwnd = nullptr;
        }
        return 0;
    case WM_SETFOCUS:
        {
            auto event = new_object<WindowInputFocusEvent>();
            event->window = pw;
            dispatch_event_to_handler(event.object());
        }
        return 0;
    case WM_KILLFOCUS:
        {
            cancel_native_touches(pw);
            auto event = new_object<WindowLoseInputFocusEvent>();
            event->window = pw;
            dispatch_event_to_handler(event.object());
        }
        return 0;
    case WM_SHOWWINDOW:
        if (wParam == TRUE)
        {
            auto event = new_object<WindowShowEvent>();
            event->window = pw;
            dispatch_event_to_handler(event.object());
        }
        else
        {
            auto event = new_object<WindowHideEvent>();
            event->window = pw;
            dispatch_event_to_handler(event.object());
        }
        return DefWindowProcW(hWnd, msg, wParam, lParam);
    case WM_SIZE:
    {
        u32 width = LOWORD(lParam);
        u32 height = HIWORD(lParam);
        {
            auto event = new_object<WindowResizeEvent>();
            event->window = pw;
            event->width = width;
            event->height = height;
            dispatch_event_to_handler(event.object());
        }
        {
            auto event = new_object<WindowFramebufferResizeEvent>();
            event->window = pw;
            event->width = width;
            event->height = height;
            dispatch_event_to_handler(event.object());
        }
        return 0;
    }
    case WM_MOVE:
    {
        i32 x = (int)(short)LOWORD(lParam);
        i32 y = (int)(short)HIWORD(lParam);
        auto event = new_object<WindowMoveEvent>();
        event->window = pw;
        event->x = x;
        event->y = y;
        dispatch_event_to_handler(event.object());
        return 0;
    }
    // case WM_ENTERSIZEMOVE:
    //     //pw->m_events.begin_resize_move(pw);
    //     return 0;
    // case WM_EXITSIZEMOVE:
    //     //pw->m_events.end_resize_move(pw);
    //     return 0;
    case WM_DPICHANGED:
    {
        auto event = new_object<WindowDPIScaleChangedEvent>();
        event->window = pw;
        dispatch_event_to_handler(event.object());
        return 0;
    }
    case WM_KEYDOWN:
    {
        int key = (int)wParam;
        if (key == VK_PROCESSKEY)
        {
            return 0;
        }
        KeyCode translated_key = translate_virtual_key(key);
        if(translated_key == KeyCode::unknown) return 0;
        auto event = new_object<WindowKeyDownEvent>();
        event->window = pw;
        event->key = translated_key;
        dispatch_event_to_handler(event.object());
        return 0;
    }
    case WM_KEYUP:
    {
        int key = (int)wParam;
        if (key == VK_PROCESSKEY)
        {
            return 0;
        }
        KeyCode translated_key = translate_virtual_key(key);
        if(translated_key == KeyCode::unknown) return 0;
        auto event = new_object<WindowKeyUpEvent>();
        event->window = pw;
        event->key = translated_key;
        dispatch_event_to_handler(event.object());
        return 0;
    }
    case WM_CHAR:
    {
        if(pw->m_text_input_active)
        {
            u16 code_unit = (u16)wParam;
            if(code_unit >= 0xD800 && code_unit <= 0xDBFF)
            {
                pw->m_text_input_high_surrogate = (c16)code_unit;
                return 0;
            }
            c32 character = (c32)code_unit;
            if(code_unit >= 0xDC00 && code_unit <= 0xDFFF)
            {
                if(!pw->m_text_input_high_surrogate) return 0;
                character = (c32)(0x10000 +
                    (((u32)pw->m_text_input_high_surrogate - 0xD800) << 10) +
                    ((u32)code_unit - 0xDC00));
            }
            pw->m_text_input_high_surrogate = 0;
            dispatch_text_input(pw, character);
        }
        return 0;
    }
    case WM_UNICHAR:
    {
        if (wParam == UNICODE_NOCHAR)
        {
            return TRUE; // We support WM_UNICHAR
        }
        if (pw->m_text_input_active)
        {
            c32 character = (c32)wParam;
            pw->m_text_input_high_surrogate = 0;
            dispatch_text_input(pw, character);
            return FALSE;
        }
        return FALSE;
    }
    case WM_MOUSEHOVER:
    {
        auto event = new_object<WindowMouseEnterEvent>();
        event->window = pw;
        dispatch_event_to_handler(event.object());
        return 0;
    }
    case WM_MOUSELEAVE:
    {
        auto event = new_object<WindowMouseLeaveEvent>();
        event->window = pw;
        dispatch_event_to_handler(event.object());
        return 0;
    }
    case WM_MOUSEMOVE:
    {
        i32 x = GET_X_LPARAM(lParam);
        i32 y = GET_Y_LPARAM(lParam);
        auto event = new_object<WindowMouseMoveEvent>();
        event->window = pw;
        event->x = x;
        event->y = y;
        dispatch_event_to_handler(event.object());
        return 0;
    }
    case WM_LBUTTONDOWN:
    case WM_RBUTTONDOWN:
    case WM_MBUTTONDOWN:
    {
        HID::MouseButton btn;
        if (msg == WM_LBUTTONDOWN) btn = HID::MouseButton::left;
        else if (msg == WM_RBUTTONDOWN) btn = HID::MouseButton::right;
        else btn = HID::MouseButton::middle;
        auto event = new_object<WindowMouseDownEvent>();
        event->window = pw;
        event->button = btn;
        dispatch_event_to_handler(event.object());
        return 0;
    }
    case WM_XBUTTONDOWN:
    {
        short x = HIWORD(wParam);
        auto button = x & XBUTTON1 ? HID::MouseButton::function1 : HID::MouseButton::function2;
        auto event = new_object<WindowMouseDownEvent>();
        event->window = pw;
        event->button = button;
        dispatch_event_to_handler(event.object());
        return TRUE;
    }
    case WM_LBUTTONUP:
    case WM_RBUTTONUP:
    case WM_MBUTTONUP:
    {
        HID::MouseButton button;
        if (msg == WM_LBUTTONUP) button = HID::MouseButton::left;
        else if (msg == WM_RBUTTONUP) button = HID::MouseButton::right;
        else button = HID::MouseButton::middle;
        auto event = new_object<WindowMouseUpEvent>();
        event->window = pw;
        event->button = button;
        dispatch_event_to_handler(event.object());
        return 0;
    }
    case WM_XBUTTONUP:
    {
        short x = HIWORD(wParam);
        auto button = x & XBUTTON1 ? HID::MouseButton::function1 : HID::MouseButton::function2;
        auto event = new_object<WindowMouseUpEvent>();
        event->window = pw;
        event->button = button;
        dispatch_event_to_handler(event.object());
        return TRUE;
    }
    /*case WM_LBUTTONDBLCLK:
    case WM_RBUTTONDBLCLK:
    case WM_MBUTTONDBLCLK:
    {
        short modifiers = LOWORD(wParam);
        WindowEventMouseButton e;
        e.modifier_flags = set_modifier_flags(modifiers);
        if (msg == WM_LBUTTONDBLCLK) e.button = HID::MouseButton::left;
        else if (msg == WM_RBUTTONDBLCLK) e.button = HID::MouseButton::right;
        else e.button = HID::MouseButton::middle;
        pw->broadcast_event(WindowEventType::mouse_dbclk, &e, sizeof(e));
        return 0;
    }*/
    case WM_MOUSEWHEEL:
    {
        short modifiers = LOWORD(wParam);
        auto x_wheel_delta = 0.0f;
        auto y_wheel_delta = (f32)GET_WHEEL_DELTA_WPARAM(wParam) / WHEEL_DELTA;
        //e.modifier_flags = set_modifier_flags(modifiers);
        auto event = new_object<WindowScrollEvent>();
        event->window = pw;
        event->scroll_x = x_wheel_delta;
        event->scroll_y = y_wheel_delta;
        dispatch_event_to_handler(event.object());
        return 0;
    }
    case WM_MOUSEHWHEEL:
    {
        short modifiers = LOWORD(wParam);
        auto x_wheel_delta = (f32)GET_WHEEL_DELTA_WPARAM(wParam) / WHEEL_DELTA;
        auto y_wheel_delta = 0.0f;
        //e.modifier_flags = set_modifier_flags(modifiers);
        auto event = new_object<WindowScrollEvent>();
        event->window = pw;
        event->scroll_x = x_wheel_delta;
        event->scroll_y = y_wheel_delta;
        dispatch_event_to_handler(event.object());
        return 0;
    }
    case WM_DROPFILES:
    {
        HDROP hdrop = (HDROP)wParam;
        UINT file_count = DragQueryFileW(hdrop, 0xFFFFFFFF, NULL, 0);

        StackAllocator alloc;
        Array<String> files(file_count);
        
        for (UINT i = 0; i < file_count; ++i)
        {
            UINT path_len = DragQueryFileW(hdrop, i, NULL, 0);
            WCHAR* buf = (WCHAR*)alloc.allocate(sizeof(WCHAR) * (path_len + 1));
            DragQueryFileW(hdrop, i, buf, path_len + 1);
            usize utf8_len = utf16_to_utf8_len((const c16*)buf);
            c8* buf_2 = (c8*)alloc.allocate(sizeof(c8) * (utf8_len + 1));
            utf16_to_utf8(buf_2, utf8_len + 1, (const c16*)buf);
            files[i] = buf_2;
        }

        POINT pt = {0, 0};
        DragQueryPoint(hdrop, &pt);
        auto event = new_object<WindowDropFilesEvent>();
        event->window = pw;
        event->files = move(files);
        event->x = pt.x;
        event->y = pt.y;
        dispatch_event_to_handler(event.object());

        DragFinish(hdrop);
        return 0;
    }
    default: break;
    }
    return DefWindowProcW(hWnd, msg, wParam, lParam);
}
