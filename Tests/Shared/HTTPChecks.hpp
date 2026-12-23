/*!
* This file is a portion of LunaSDK.
* For conditions of distribution and use, see the disclaimer
* and license in LICENSE.txt
*
* @file HTTPChecks.hpp
* @author Codex
* @date 2026/12/22
*/
#pragma once
#include <Luna/HTTP/HTTP.hpp>
#include <Luna/Runtime/Runtime.hpp>
#include <Luna/Runtime/Thread.hpp>
#include <Luna/Runtime/Time.hpp>
#include <stdio.h>
#include <stdlib.h>

#define check(expr) do { if(!(expr)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #expr); return false; } } while(0)

namespace HTTPChecks
{
    using namespace Luna;
    using namespace Luna::HTTP;

    static Network::SocketAddress loopback(bool ipv6 = false, u16 port = 0)
    {
        Network::SocketAddress address = {};
        if(ipv6)
        {
            address.family = Network::AddressFamily::ipv6;
            address.ipv6.address.bytes[15] = 1;
            address.ipv6.port = port;
        }
        else
        {
            address.family = Network::AddressFamily::ipv4;
            address.ipv4.address = {127, 0, 0, 1};
            address.ipv4.port = port;
        }
        return address;
    }

    static u64 timeout(u32 seconds = 5)
    {
        return get_ticks() + (u64)(get_ticks_per_second() * seconds);
    }

    static bool wait_event(IClient* client, IServer* server, ClientEvent& event)
    {
        u64 limit = timeout();
        while(get_ticks() < limit)
        {
            if(server) check(server->poll(0).valid());
            auto n = client->poll({&event, 1}, 1);
            check(n.valid());
            if(n.get()) return true;
        }
        fprintf(stderr, "Timed out waiting for HTTP event.\n");
        return false;
    }

    struct Echo
    {
        usize calls = 0;
        u16 port = 0;
        bool reused = true;
        String host;
        R<Response> operator()(const Request& request)
        {
            ++calls;
            const auto& address = request.remote_address;
            u16 remote = address.family == Network::AddressFamily::ipv4 ? address.ipv4.port : address.ipv6.port;
            if(!port) port = remote;
            else if(port != remote) reused = false;
            for(const auto& field : request.headers)
                if(field.name == Name("host")) host = field.value;
            Response response;
            if(request.target.compare("/a%2Fb?q=1") == 0 && request.method == Name("pOsT"))
            {
                response.status_code = 404;
                response.headers.push_back({Name("X-Value"), "first"});
                response.headers.push_back({Name("X-Value"), "second"});
                response.body = request.body;
            }
            else
            {
                response.body = Blob("done", 4);
                response.close_connection = request.target.compare("/close") == 0;
            }
            return response;
        }
    };

    static ClientRequest payload(usize size)
    {
        ClientRequest request;
        request.method = "pOsT";
        request.target = "/a%2Fb?q=1";
        request.body.resize(size, false);
        for(usize i = 0; i < size; ++i) ((u8*)request.body.data())[i] = (u8)i;
        return request;
    }

    // Use one event slot and one connection. The second request must wait for the consumer.
    static bool exchange_test(IClient* client, IServer* server, Echo& echo)
    {
        ClientEvent event;
        RequestOptions stream;
        stream.receive_mode = ReceiveMode::streaming;
        constexpr usize size = 320 * 1024 + 7;
        auto first = client->submit(payload(size), stream);
        check(first.valid());
        auto x = first.get();
        u8 buffer[997];
        usize n;
        check(x->receive(buffer, sizeof(buffer), &n).errcode() == E_NOT_READY && !n);
        check(x->take_response().errcode() == E_NOT_READY);
        auto next = client->submit(payload(31));
        check(next.valid());
        check(client->submit({}).errcode() == E_OUT_OF_RESOURCE);
        check(wait_event(client, server, event));
        if(event.type == ClientEventType::error) fprintf(stderr, "%s\n", explain(x->get_error()));
        check(event.type == ClientEventType::headers_received);
        auto head = x->get_response_head();
        check(head && head->status_code == 404 && head->headers.size() == 3);
        check(head->headers[0].name == Name("x-value") && head->headers[1].value.compare("second") == 0);
        check(wait_event(client, server, event));
        check(event.type == ClientEventType::body_available && x->get_available_bytes() == 4093);
        for(u32 i = 0; i < 4; ++i)
        {
            check(server->poll().valid());
            auto empty = client->poll({&event, 1});
            check(empty.valid() && !empty.get() && x->get_received_body_size() == 4093);
        }
        check(next.get()->get_status() == ExchangeState::queued);
        usize total = 0;
        u64 limit = timeout();
        for(;;)
        {
            check(get_ticks() < limit);
            while(x->get_available_bytes())
            {
                check(x->receive(buffer, sizeof(buffer), &n).valid() && n);
                for(usize i = 0; i < n; ++i) check(buffer[i] == (u8)(total + i));
                total += n;
                if(total == sizeof(buffer))
                {
                    auto empty = client->poll({&event, 1});
                    check(empty.valid() && !empty.get()); // Refill across the wrap without another notification.
                    check(x->get_available_bytes() == 4093);
                }
            }
            check(wait_event(client, server, event));
            if(event.type == ClientEventType::completed) break;
            check(event.type == ClientEventType::body_available);
        }
        check(total == size && x->get_received_body_size() == size);
        check(x->receive(buffer, sizeof(buffer), &n).valid() && !n);
        auto response = x->take_response();
        check(response.valid() && !response.get().body.size() && !x->get_response_head());
        check(x->take_response().errcode() == E_BAD_CALLING_TIME);
        check(wait_event(client, server, event));
        check(event.type == ClientEventType::completed && event.exchange.get() == next.get().get());
        auto result = next.get()->take_response();
        check(result.valid() && result.get().body.size() == 31 && result.get().head.status_code == 404);
        check(!memcmp(result.get().body.data(), payload(31).body.data(), 31));
        check(echo.calls == 2 && echo.reused);
        ClientRequest head_request;
        head_request.method = "HEAD";
        check(client->submit(move(head_request), stream).valid());
        check(wait_event(client, server, event) && event.type == ClientEventType::headers_received);
        check(wait_event(client, server, event) && event.type == ClientEventType::completed);
        check(!event.exchange->get_received_body_size());
        ClientRequest closing;
        closing.target = "/close";
        check(client->submit(move(closing)).valid());
        check(wait_event(client, server, event) && event.type == ClientEventType::completed);
        check(echo.calls == 4 && echo.reused);
        check(client->submit({}).valid());
        check(wait_event(client, server, event) && event.type == ClientEventType::completed);
        check(echo.calls == 5 && !echo.reused);
        return true;
    }

    static ClientOptions policy()
    {
        ClientOptions options;
        options.max_connections = 1;
        options.max_pending_requests = 2;
        options.streaming_buffer_size = 4093;
        options.max_buffered_body_size = 32;
        return options;
    }
}
