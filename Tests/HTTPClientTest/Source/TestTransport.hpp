/*!
* This file is a portion of LunaSDK.
* For conditions of distribution and use, see the disclaimer
* and license in LICENSE.txt
*
* @file TestTransport.hpp
* @author JXMaster
* @date 2026/12/22
*/
#pragma once
#include <Luna/HTTP/Transport.hpp>
#include "TestTransport.generated.hpp"

namespace Luna
{
    // Exercise retry direction independently of the TLS library's buffering choices.
    struct [[Luna::struct("{01A29C88-F20F-74BB-BAA7-335B7DC4D2A3}")]] TestTransport : HTTP::ITransport
    {
        luiimpl();
        using Events = Network::SocketEventFlag;
        Events wait = Events::none;
        usize handshakes = 0;
        usize writes = 0;
        usize reads = 0;
        usize shutdowns = 0;
        const void* pending = nullptr;
        usize length = 0;
        String sent;

        RV handshake() override
        {
            wait = Events::writable;
            if(!handshakes++) return E_NOT_READY;
            return ok;
        }

        RV send(const void* data, usize size, usize* count) override
        {
            ++writes;
            if(!pending)
            {
                pending = data;
                length = size;
                wait = Events::readable;
                return E_NOT_READY;
            }
            if(data != pending || size != length) return E_BAD_ARGUMENTS;
            pending = nullptr;
            *count = size < 11 ? size : 11;
            sent.append((const c8*)data, *count);
            return ok;
        }

        RV receive(void* data, usize size, usize* count) override
        {
            if(pending) return E_BAD_CALLING_TIME;
            wait = Events::writable;
            if(!reads++) return E_NOT_READY;
            constexpr c8 response[] = "HTTP/1.1 200 OK\r\nContent-Length: 2\r\nConnection: close\r\n\r\nok";
            if(size < sizeof(response) - 1) return E_BAD_ARGUMENTS;
            *count = sizeof(response) - 1;
            memcpy(data, response, *count);
            return ok;
        }

        usize get_available_bytes() override { return 0; }
        Events get_wait_events() override { return wait; }
        RV shutdown() override
        {
            wait = Events::writable;
            if(!shutdowns++) return E_NOT_READY;
            return ok;
        }
    };
}
