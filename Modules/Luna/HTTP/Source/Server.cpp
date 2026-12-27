/*!
* This file is a portion of LunaSDK.
* For conditions of distribution and use, see the disclaimer
* and license in LICENSE.txt
*
* @file Server.cpp
* @author JXMaster
* @date 2026/12/22
*/
#include <Luna/Runtime/PlatformDefines.hpp>
#define LUNA_HTTP_API LUNA_EXPORT
#include "HTTPImpl.hpp"
#include <Luna/Runtime/Memory.hpp>

namespace Luna::HTTP
{
    Server::~Server()
    {
        close();
    }

    RV Server::init(
        const Network::SocketAddress& address,
        TransportFactory&& factory,
        TransportRequestHandler&& handler,
        const ServerOptions& options)
    {
        if(!factory || !handler ||
            (address.family != Network::AddressFamily::ipv4 &&
                address.family != Network::AddressFamily::ipv6) ||
            !options.max_connections ||
            !options.max_request_line_size ||
            !options.max_header_section_size ||
            !options.max_header_count ||
            options.max_buffered_output_size < 1024 ||
            options.listen_backlog <= 0 ||
            !options.max_accepts_per_poll ||
            !options.max_requests_per_poll ||
            !options.max_socket_events_per_poll)
        {
            return E_BAD_ARGUMENTS;
        }

        m_factory = move(factory);
        m_handler = move(handler);
        m_options = options;
        auto listener_result = Network::new_tcp_socket(address.family);
        if(!listener_result.valid()) return listener_result.errcode();
        m_listener = listener_result.get();
        RV result = m_listener->bind(address);
        if(failed(result))
        {
            m_listener->close();
            m_listener.reset();
            return result;
        }
        result = m_listener->listen(options.listen_backlog);
        if(failed(result))
        {
            m_listener->close();
            m_listener.reset();
            return result;
        }
        auto poller_result = Network::new_socket_poller();
        if(!poller_result.valid())
        {
            m_listener->close();
            m_listener.reset();
            return poller_result.errcode();
        }
        m_poller = poller_result.get();
        auto token_result = m_poller->add(
            m_listener.get(), Network::SocketEventFlag::readable, nullptr);
        if(!token_result.valid())
        {
            m_listener->close();
            m_listener.reset();
            m_poller.reset();
            return token_result.errcode();
        }
        m_listener_token = token_result.get();
        m_closed = false;
        return ok;
    }

    RV Server::accept()
    {
        for(u32 i = 0; i < m_options.max_accepts_per_poll && m_connections.size() < m_options.max_connections; ++i)
        {
            Network::SocketAddress remote = {};
            auto socket = m_listener->accept(remote);
            if(!socket.valid())
            {
                if(socket.errcode() == E_NOT_READY) break;
                if(socket.errcode() == E_INTERRUPTED) continue;
                return socket.errcode();
            }
            auto connection = memnew<ServerConnection>();
            connection->socket = socket.get();
            connection->remote = remote;
            connection->expires = deadline(now_ms(), SETUP_TIMEOUT);
            auto token = m_poller->add(connection->socket.get(), Events::none, connection);
            if(!token.valid())
            {
                connection->socket->close();
                memdelete(connection);
                return token.errcode();
            }
            connection->token = token.get();
            auto transport = m_factory(connection->socket.get());
            if(!transport.valid() || !transport.get())
            {
                connection->release(m_poller.get());
                memdelete(connection);
                continue;
            }
            connection->transport = move(transport.get());
            m_connections.push_back(connection);
        }
        return ok;
    }

    void Server::remove(usize index)
    {
        ServerConnection* connection = m_connections[index];
        connection->release(m_poller.get());
        m_connections.swap_erase(m_connections.begin() + index);
        memdelete(connection);
    }

    void Server::dispatch(ServerConnection& c)
    {
        c.request.remote_address = c.remote;
        c.request.body = c.decoder.body.finish();
        auto result = m_handler(c.request, c.transport.get());
        Response response;
        if(result.valid()) response = move(result.get());
        else response.status_code = 500;
        c.closing = c.decoder.close || response.close_connection;
        RV encoded = serialize_response(response, c.request.method, c.closing, c.output,
            m_options.max_buffered_output_size);
        if(failed(encoded))
        {
            if(encoded.errcode() == E_DATA_TOO_BIG) c.closing = true;
            c.output.clear();
            make_error_response(500, c.closing, c.output);
        }
        c.request = Request();
        c.decoder = Decoder();
    }

    RV Server::advance(ServerConnection& c, usize& dispatched)
    {
        if(c.handshaking)
        {
            RV result = c.transport->handshake();
            if(failed(result)) return c.retry(result);
            c.handshaking = false;
            c.expires = U64_MAX;
        }
        const Limits limits = {m_options.max_request_line_size, m_options.max_header_section_size,
            m_options.max_header_count, m_options.max_body_size};
        usize quota = IO_QUOTA;
        while(quota)
        {
            if(!c.output.empty())
            {
                RV result = c.send(c.output.data(), c.output.size(), quota);
                if(failed(result)) return result;
                if(c.sent == c.output.size())
                {
                    c.sent = 0;
                    c.output.clear();
                }
                continue;
            }
            if(c.closing)
            {
                if(c.expires == U64_MAX) c.expires = deadline(now_ms(), SETUP_TIMEOUT);
                RV result = c.transport->shutdown();
                if(failed(result)) return c.retry(result);
                return E_END_OF_FILE;
            }
            if(dispatched == m_options.max_requests_per_poll) break;
            if(!c.input.size)
            {
                RV result = c.receive(quota);
                if(failed(result)) return result;
                if(!c.input.size)
                {
                    if(c.decoder.started()) make_error_response(400, true, c.output);
                    c.closing = true;
                    continue;
                }
            }
            u16 error = c.decoder.request(c.input, limits, c.request);
            if(error)
            {
                make_error_response(error, true, c.output);
                c.closing = true;
            }
            else if(c.decoder.complete())
            {
                dispatch(c);
                ++dispatched;
            }
            else if(c.decoder.expect_continue)
            {
                constexpr c8 interim[] = "HTTP/1.1 100 Continue\r\n\r\n";
                c.output.resize(sizeof(interim) - 1);
                memcpy(c.output.data(), interim, c.output.size());
                c.decoder.expect_continue = false;
            }
        }
        return ok;
    }

    R<usize> Server::poll(u32 timeout_ms)
    {
        if(m_closed) return E_BAD_CALLING_TIME;
        u64 now = now_ms();
        bool listen = m_connections.size() < m_options.max_connections;
        if(listen != m_listening)
        {
            RV result = m_poller->modify(m_listener_token, listen ? Events::readable : Events::none);
            if(failed(result)) return result.errcode();
            m_listening = listen;
        }
        for(auto connection : m_connections)
        {
            if(connection->wait == Events::none) timeout_ms = 0;
            limit_wait(timeout_ms, now, connection->expires);
        }
        Vector<Network::SocketPollEvent> events(m_options.max_socket_events_per_poll);
        auto count = m_poller->poll({events.data(), events.size()}, timeout_ms);
        if(!count.valid()) return count.errcode();
        for(usize i = 0; i < count.get(); ++i)
        {
            const auto& event = events[i];
            if(event.token == m_listener_token)
            {
                RV result = accept();
                if(failed(result)) return result.errcode();
            }
            else static_cast<ServerConnection*>(event.user_data)->wait = Events::none;
        }

        usize dispatched = 0;
        for(usize i = 0; i < m_connections.size();)
        {
            auto& c = *m_connections[i];
            if(now_ms() >= c.expires)
            {
                remove(i);
                continue;
            }
            if(c.wait == Events::none)
            {
                RV result = advance(c, dispatched);
                if(failed(result) && result.errcode() != E_NOT_READY)
                {
                    remove(i);
                    continue;
                }
                result = c.update(m_poller.get());
                if(failed(result)) return result.errcode();
            }
            ++i;
        }
        // Give other pipelined peers the first dispatch slot on a saturated server.
        if(dispatched == m_options.max_requests_per_poll && m_connections.size() > 1)
        {
            auto first = m_connections.front();
            m_connections.erase(m_connections.begin());
            m_connections.push_back(first);
        }
        return dispatched;
    }

    RV Server::get_local_address(Network::SocketAddress& address)
    {
        if(m_closed) return E_BAD_CALLING_TIME;
        return m_listener->get_local_address(address);
    }

    void Server::close()
    {
        if(m_closed) return;
        if(m_listener_token)
        {
            RV remove_result = m_poller->remove(m_listener_token);
            (void)remove_result;
        }
        m_listener_token = Network::NULL_SOCKET_POLL_TOKEN;
        if(m_listener)
        {
            m_listener->close();
            m_listener.reset();
        }
        while(!m_connections.empty())
        {
            remove(m_connections.size() - 1);
        }
        m_handler.reset();
        m_factory.reset();
        m_closed = true;
    }

    void Server::wake()
    {
        Ref<Network::ISocketPoller> poller = m_poller;
        if(poller) poller->wake();
    }

    LUNA_HTTP_API R<Ref<IServer>> new_server_with_transport(const Network::SocketAddress& address,
        TransportFactory&& factory, TransportRequestHandler&& handler, const ServerOptions& options)
    {
        Ref<Server> server = new_object<Server>();
        RV result = server->init(address, move(factory), move(handler), options);
        if(failed(result)) return result.errcode();
        return Ref<IServer>(server);
    }

    LUNA_HTTP_API R<Ref<IServer>> new_server(const Network::SocketAddress& address,
        RequestHandler&& handler, const ServerOptions& options)
    {
        if(!handler) return E_BAD_ARGUMENTS;
        return new_server_with_transport(address, bind_tcp,
            [handler = move(handler)](const Request& request, ITransport*) mutable
            {
                return handler(request);
            }, options);
    }
}
