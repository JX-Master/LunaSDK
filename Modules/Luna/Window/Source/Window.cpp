/*!
* This file is a portion of LunaSDK.
* For conditions of distribution and use, see the disclaimer
* and license in LICENSE.txt
* 
* @file Window.cpp
* @author JXMaster
* @date 2022/10/31
*/
#include <Luna/Runtime/PlatformDefines.hpp>
#define LUNA_WINDOW_API LUNA_EXPORT
#include "Window.hpp"
#include <Luna/Runtime/Module.hpp>
#include <Luna/Runtime/String.hpp>
#include <Luna/Runtime/Unicode.hpp>
#include "../Window.hpp"
#include "Event.hpp"
#include "Window.meta.generated.hpp"
namespace Luna
{
    namespace Window
    {
        extern StartupParams g_startup_params;
        bool g_window_initialized = false;
        String g_name;
        String g_identifier;
        Version g_version = Version(0, 0, 0);

        static bool is_ascii_whitespace(c8 ch)
        {
            return ch == ' ' || ch == '\t' || ch == '\n' || ch == '\v' || ch == '\f' || ch == '\r';
        }

        static c8 to_ascii_lower(c8 ch)
        {
            return (ch >= 'A' && ch <= 'Z') ? static_cast<c8>(ch + ('a' - 'A')) : ch;
        }

        static bool equals_ascii_ci(const c8* str, usize len, const c8* lower_literal)
        {
            usize lit_len = strlen(lower_literal);
            if(len != lit_len) return false;
            for(usize i = 0; i < len; ++i)
            {
                if(to_ascii_lower(str[i]) != lower_literal[i]) return false;
            }
            return true;
        }

        static bool is_windows_reserved_device_name(const c8* str, usize stem_len)
        {
            if(equals_ascii_ci(str, stem_len, "con") ||
                equals_ascii_ci(str, stem_len, "prn") ||
                equals_ascii_ci(str, stem_len, "aux") ||
                equals_ascii_ci(str, stem_len, "nul"))
            {
                return true;
            }
            if(stem_len == 4)
            {
                c8 digit = str[3];
                if(digit >= '1' && digit <= '9')
                {
                    if(equals_ascii_ci(str, 3, "com") || equals_ascii_ci(str, 3, "lpt"))
                    {
                        return true;
                    }
                }
            }
            return false;
        }

        static bool is_valid_app_identifier(const c8* identifier)
        {
            if(!identifier || !identifier[0]) return false;
            usize len = strlen(identifier);
            if(len > 255) return false;
            if((len == 1 && identifier[0] == '.') ||
                (len == 2 && identifier[0] == '.' && identifier[1] == '.'))
            {
                return false;
            }
            if(is_ascii_whitespace(identifier[0])) return false;
            if(identifier[len - 1] == ' ' || identifier[len - 1] == '.') return false;

            const c8* cur = identifier;
            const c8* end = identifier + len;
            usize stem_len = len;
            bool found_dot = false;
            while(cur < end)
            {
                usize num_bytes = 0;
                R<c32> ch = utf8_decode_char(cur, static_cast<usize>(end - cur), &num_bytes);
                if(failed(ch) || !num_bytes) return false;
                c32 codepoint = ch.get();
                if(codepoint < 0x20 || codepoint == 0x7F ||
                    codepoint == '/' || codepoint == '\\' ||
                    codepoint == '<' || codepoint == '>' ||
                    codepoint == ':' || codepoint == '"' ||
                    codepoint == '|' || codepoint == '?' ||
                    codepoint == '*')
                {
                    return false;
                }
                if(!found_dot && codepoint == '.')
                {
                    stem_len = static_cast<usize>(cur - identifier);
                    found_dot = true;
                }
                cur += num_bytes;
            }
            if(is_windows_reserved_device_name(identifier, stem_len)) return false;
            return true;
        }

        struct WindowModule : public Module
        {
            virtual const c8* get_name() override { return "Window"; }
            virtual RV on_init() override
            {
                if (g_startup_params.identifier && g_startup_params.identifier[0])
                {
                    if (!is_valid_app_identifier(g_startup_params.identifier))
                    {
                        return set_error(E_BAD_ARGUMENTS, "Invalid application identifier in Window::StartupParams.");
                    }
                    g_identifier = g_startup_params.identifier;
                }
                else
                {
                    g_identifier.clear();
                }
                if (g_startup_params.name)
                {
                    g_name = g_startup_params.name;
                }
                else
                {
                    g_name.clear();
                }
                g_version = g_startup_params.version;
#if defined(LUNA_PLATFORM_MACOS)
                reset_application_quit_request();
#endif
                Meta::register_Window_types();
                RV result = platform_init();
                if(succeeded(result))
                {
                    result = init_event_dispatching();
                    if(failed(result)) platform_close();
                    else
                    {
                        g_event_dispatching_initialized = true;
                        g_window_initialized = true;
                    }
                }
                if(failed(result))
                {
                    g_name.clear();
                    g_name.shrink_to_fit();
                    g_identifier.clear();
                    g_identifier.shrink_to_fit();
                }
                return result;
            }
            virtual void on_close() override
            {
                g_window_initialized = false;
                g_event_dispatching_initialized = false;
                set_event_handler(nullptr, nullptr);
                close_event_dispatching();
                platform_close();
                g_name.clear();
                g_name.shrink_to_fit();
                g_identifier.clear();
                g_identifier.shrink_to_fit();
            }
        };

        LUNA_WINDOW_API const c8* get_app_name()
        {
            return g_name.c_str();
        }

        LUNA_WINDOW_API Version get_app_version()
        {
            return g_version;
        }

        LUNA_WINDOW_API const c8* get_app_identifier()
        {
            return g_identifier.c_str();
        }

        LUNA_WINDOW_API R<Path> get_application_data_dir()
        {
            if(!g_window_initialized) return E_BAD_CALLING_TIME;
#if defined(LUNA_PLATFORM_DESKTOP)
            if(g_identifier.empty())
            {
                return set_error(E_NOT_CONFIGURED,
                    "Window::StartupParams::identifier must be configured before querying application directories on desktop platforms.");
            }
#endif
            auto result = platform_get_application_data_dir();
            if(failed(result)) return result;
#if defined(LUNA_PLATFORM_DESKTOP)
            result.get().push_back(Name(g_identifier.c_str()));
#endif
            return result;
        }

        LUNA_WINDOW_API R<Path> get_application_cache_dir()
        {
            if(!g_window_initialized) return E_BAD_CALLING_TIME;
#if defined(LUNA_PLATFORM_DESKTOP)
            if(g_identifier.empty())
            {
                return set_error(E_NOT_CONFIGURED,
                    "Window::StartupParams::identifier must be configured before querying application directories on desktop platforms.");
            }
#endif
            auto result = platform_get_application_cache_dir();
            if(failed(result)) return result;
#if defined(LUNA_PLATFORM_DESKTOP)
            result.get().push_back(Name(g_identifier.c_str()));
#endif
            return result;
        }
        
    }
    LUNA_WINDOW_API Module* module_window()
    {
        static Window::WindowModule m;
        return &m;
    }
}
