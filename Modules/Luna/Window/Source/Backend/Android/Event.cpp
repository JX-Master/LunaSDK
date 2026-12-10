/*!
* This file is a portion of LunaSDK.
* For conditions of distribution and use, see the disclaimer
* and license in LICENSE.txt
* 
* @file Event.cpp
* @author JXMaster
* @date 2025/11/25
*/
#include <Luna/Runtime/PlatformDefines.hpp>
#define LUNA_WINDOW_API LUNA_EXPORT
#include "../../Event.hpp"
#include <Luna/Runtime/TSAssert.hpp>
#include <Luna/Runtime/Time.hpp>
#include <cerrno>
#include <sys/socket.h>
#include <unistd.h>

extern "C"
{
#include "../../../Android/native_app_glue/android_native_app_glue.h"
}

namespace Luna
{
    namespace Window
    {
        static int g_post_sockets[2] = {-1, -1};
        static ALooper* g_application_looper = nullptr;
        static int g_receive_error = 0;

        static int receive_posted_events(int fd, int, void*)
        {
            for(usize i = 0; i < 64; ++i)
            {
                object_t event = nullptr;
                ssize_t received = recv(fd, &event, sizeof(event), MSG_DONTWAIT);
                if(received < 0)
                {
                    if(errno == EINTR) { --i; continue; }
                    if(errno != EAGAIN && errno != EWOULDBLOCK) g_receive_error = errno;
                    break;
                }
                if(received != sizeof(event)) { g_receive_error = EIO; break; }
                ObjRef retained;
                retained.attach(event);
                if(g_event_dispatching_initialized) dispatch_event_to_handler(event);
            }
            return 1;
        }

        RV init_event_dispatching()
        {
            g_application_looper = ALooper_forThread();
            if(!g_application_looper) return E_BAD_CALLING_TIME;
            ALooper_acquire(g_application_looper);
            if(socketpair(AF_UNIX, SOCK_DGRAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0, g_post_sockets) < 0)
            {
                int error = errno;
                ALooper_release(g_application_looper);
                g_application_looper = nullptr;
                return set_error(E_BAD_PLATFORM_CALL, "socketpair for posted events failed: %d", error);
            }
            if(ALooper_addFd(g_application_looper, g_post_sockets[0], 0,
                ALOOPER_EVENT_INPUT, receive_posted_events, nullptr) < 0)
            {
                ::close(g_post_sockets[0]);
                ::close(g_post_sockets[1]);
                g_post_sockets[0] = g_post_sockets[1] = -1;
                ALooper_release(g_application_looper);
                g_application_looper = nullptr;
                return set_error(E_BAD_PLATFORM_CALL, "ALooper_addFd for posted events failed.");
            }
            g_receive_error = 0;
            return ok;
        }

        void close_event_dispatching()
        {
            ALooper_removeFd(g_application_looper, g_post_sockets[0]);
            for(;;)
            {
                object_t event = nullptr;
                ssize_t received = recv(g_post_sockets[0], &event, sizeof(event), MSG_DONTWAIT);
                if(received < 0 && errno == EINTR) continue;
                if(received != sizeof(event)) break;
                object_release(event);
            }
            ::close(g_post_sockets[0]);
            ::close(g_post_sockets[1]);
            g_post_sockets[0] = g_post_sockets[1] = -1;
            ALooper_release(g_application_looper);
            g_application_looper = nullptr;
        }

        RV platform_post_event(object_t event)
        {
            object_retain(event);
            ssize_t sent;
            do
            {
                sent = send(g_post_sockets[1], &event, sizeof(event), MSG_DONTWAIT | MSG_NOSIGNAL);
            } while(sent < 0 && errno == EINTR);
            if(sent != sizeof(event))
            {
                int error = errno;
                object_release(event);
                return set_error(error == EAGAIN || error == EWOULDBLOCK ? E_NOT_READY : E_BAD_PLATFORM_CALL,
                    "Posting an application event failed: %d", error);
            }
            return ok;
        }

        static R<int> poll_android_events(int timeout_ms)
        {
            int ident;
            int events;
            android_poll_source* source = nullptr;
            ident = ALooper_pollOnce(timeout_ms, nullptr, &events, (void**)&source);
            if(ident == ALOOPER_POLL_ERROR)
                return set_error(E_BAD_PLATFORM_CALL, "ALooper_pollOnce failed.");
            if(ident >= 0 && source) source->process(source->app, source);
            if(g_receive_error)
            {
                int error = g_receive_error;
                g_receive_error = 0;
                return set_error(E_BAD_PLATFORM_CALL, "Receiving an application event failed: %d", error);
            }
            return ident;
        }

        RV platform_process_events(u32 timeout_ms)
        {
            u64 start = get_ticks();
            bool processed = false;
            lutry
            {
                for(;;)
                {
                    lulet(result, poll_android_events(0));
                    if(result == ALOOPER_POLL_TIMEOUT) break;
                    processed = true;
                    // All result kinds may include an explicit wake. Return to the application rather than re-waiting.
                    if(result == ALOOPER_POLL_WAKE) break;
                }
                if(!processed && timeout_ms)
                {
                    u32 remaining = remaining_event_wait_time(start, timeout_ms);
                    if(remaining)
                    {
                        int native_timeout = remaining == U32_MAX ? -1 :
                            (remaining > (u32)I32_MAX ? I32_MAX : (int)remaining);
                        lulet(result, poll_android_events(native_timeout));
                        // Do not block a second time after the first native wake or callback.
                        while(result != ALOOPER_POLL_TIMEOUT && result != ALOOPER_POLL_WAKE)
                        {
                            luset(result, poll_android_events(0));
                        }
                    }
                }
            }
            lucatchret;
            return ok;
        }
    }
}
