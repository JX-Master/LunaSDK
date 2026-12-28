/*!
* This file is a portion of LunaSDK.
* For conditions of distribution and use, see the disclaimer
* and license in LICENSE.txt
*
* @file Client.cpp
* @author JXMaster
* @date 2026/12/22
*/
#include <Luna/Runtime/PlatformDefines.hpp>
#define LUNA_HTTP_API LUNA_EXPORT
#include "ClientImpl.hpp"
#include <Luna/Runtime/Memory.hpp>
#include <stdio.h>

namespace Luna::HTTP
{
    const ResponseHead* Exchange::get_response_head()
    {
        return decoder.has_head() && !taken ? &response.head : nullptr;
    }

    RV Exchange::receive(void* buffer, usize size, usize* received)
    {
        if(!received) return E_BAD_ARGUMENTS;
        *received = 0;
        if(!buffer || !size) return E_BAD_ARGUMENTS;
        if(options.receive_mode != ReceiveMode::streaming || state == ExchangeState::cancelled)
            return E_BAD_CALLING_TIME;
        if(state == ExchangeState::error) return error;
        bool resume = decoder.body.full();
        *received = decoder.body.drain(buffer, size);
        if(!decoder.body.used) body_pending = false;
        if(resume && !decoder.complete()) receive_deadline = deadline(now_ms(), options.receive_idle_timeout_ms);
        if(!*received && !decoder.complete()) return E_NOT_READY;
        return ok;
    }

    R<ClientResponse> Exchange::take_response()
    {
        if(!terminal()) return E_NOT_READY;
        if(state == ExchangeState::error) return error;
        if(state == ExchangeState::cancelled || taken) return E_BAD_CALLING_TIME;
        taken = true;
        return move(response);
    }

    RV Exchange::cancel()
    {
        if(terminal()) return E_BAD_CALLING_TIME;
        stop(ResultCode());
        return ok;
    }

    void Exchange::stop(ResultCode reason)
    {
        if(connection)
        {
            connection->release(connection->poller);
            connection->exchange = nullptr;
            connection = nullptr;
        }
        error = reason;
        state = failed(reason) ? ExchangeState::error : ExchangeState::cancelled;
        headers = Vector<u8>();
        upload.clear();
        decoder.body.storage.clear();
        decoder.body.used = 0;
        body_pending = false;
        if(state == ExchangeState::cancelled) head_pending = false;
    }

    void Exchange::finish()
    {
        response.body = decoder.body.finish();
        state = ExchangeState::completed;
        connection = nullptr;
    }

    ClientEventType Exchange::notify()
    {
        if(head_pending)
        {
            head_pending = false;
            return ClientEventType::headers_received;
        }
        if(body_pending)
        {
            body_pending = false;
            return ClientEventType::body_available;
        }
        if(state == ExchangeState::error) return ClientEventType::error;
        if(state == ExchangeState::cancelled) return ClientEventType::cancelled;
        return ClientEventType::completed;
    }

    R<Ref<IExchange>> Client::submit(ClientRequest&& request, const RequestOptions& options)
    {
        if(m_closed) return E_BAD_CALLING_TIME;
        if(m_work.size() >= m_options.max_pending_requests) return E_OUT_OF_RESOURCE;
        if(options.receive_mode != ReceiveMode::buffered && options.receive_mode != ReceiveMode::streaming)
            return E_BAD_ARGUMENTS;
        auto exchange = new_object<Exchange>();
        exchange->expires = deadline(now_ms(), options.timeout_ms);
        if(!serialize_request(request, m_authority, exchange->headers)) return E_BAD_ARGUMENTS;
        exchange->head_method = request.method == Name("HEAD");
        exchange->upload = move(request.body);
        exchange->options = options;
        if(options.receive_mode == ReceiveMode::streaming)
            exchange->decoder.body.capacity = m_options.streaming_buffer_size;
        else exchange->options.max_body_size = min(options.max_body_size, (u64)m_options.max_buffered_body_size);
        m_work.push_back(exchange);
        return Ref<IExchange>(exchange);
    }

    void Client::remove(usize index)
    {
        auto c = m_pool[index];
        c->release(m_poller.get());
        memdelete(c);
        m_pool.swap_erase(m_pool.begin() + index);
    }

    void Client::close()
    {
        if(m_closed) return;
        m_closed = true;
        for(auto& exchange : m_work)
        {
            if(!exchange->terminal()) exchange->stop(ResultCode());
        }
        m_work.clear();
        while(!m_pool.empty()) remove(m_pool.size() - 1);
        m_factory.reset();
    }

    RV Client::assign(Exchange& x)
    {
        for(auto c : m_pool)
        {
            if(!c->idle()) continue;
            c->exchange = &x;
            c->expires = U64_MAX;
            c->wait = Events::none;
            x.connection = c;
            x.state = ExchangeState::sending;
            return ok;
        }
        if(m_pool.size() == m_options.max_connections) return ok;
        auto socket = Network::new_tcp_socket(m_address.family);
        if(!socket.valid())
        {
            x.stop(socket.errcode());
            return ok;
        }
        RV connected = socket.get()->connect(m_address);
        if(failed(connected))
        {
            socket.get()->close();
            x.stop(connected.errcode());
            return ok;
        }
        auto c = memnew<ClientConnection>();
        c->poller = m_poller.get();
        c->socket = move(socket.get());
        auto token = m_poller->add(c->socket.get(), Events::none, c);
        if(!token.valid())
        {
            c->socket->close();
            memdelete(c);
            return token.errcode();
        }
        c->token = token.get();
        c->expires = deadline(now_ms(), m_options.connect_timeout_ms);
        c->exchange = &x;
        x.connection = c;
        x.state = ExchangeState::connecting;
        m_pool.push_back(c);
        return ok;
    }

    RV Client::setup(ClientConnection& c, Exchange& x)
    {
        if(now_ms() >= min(c.expires, x.expires)) return E_TIMEOUT;
        if(x.state == ExchangeState::connecting)
        {
            switch(c.socket->get_status())
            {
            case Network::TCPConnectionState::connecting:
                c.wait = Events::writable;
                return E_NOT_READY;
            case Network::TCPConnectionState::error: return c.socket->get_error();
            case Network::TCPConnectionState::connected: break;
            default: return Network::E_NOT_CONNECTED;
            }
            auto transport = m_factory(c.socket.get());
            if(!transport.valid()) return transport.errcode();
            if(!transport.get()) return E_BAD_DATA;
            c.transport = move(transport.get());
            x.state = ExchangeState::handshaking;
        }
        RV result = c.transport->handshake();
        if(failed(result)) return c.retry(result);
        if(now_ms() >= min(c.expires, x.expires)) return E_TIMEOUT;
        c.expires = U64_MAX;
        x.state = ExchangeState::sending;
        return ok;
    }

    RV Client::read(ClientConnection& c, Exchange& x, usize& quota)
    {
        if(!c.input.size)
        {
            RV result = c.receive(quota);
            if(failed(result)) return result;
            if(!c.input.size)
            {
                if(x.decoder.phase != Decoder::Phase::until_close) return E_BAD_DATA;
                x.decoder.phase = Decoder::Phase::done;
                x.receive_deadline = U64_MAX;
                return ok;
            }
        }
        const Limits limits = {m_options.max_status_line_size, m_options.max_header_section_size,
            m_options.max_header_count, x.options.max_body_size};
        bool had_head = x.decoder.has_head();
        bool readable = x.decoder.body.used != 0;
        RV result = x.decoder.response(c.input, limits, x.head_method, x.response);
        if(!had_head && x.decoder.has_head())
        {
            if(x.state == ExchangeState::sending)
            {
                // A peer can reject a request before accepting all of its content.
                c.early_response = true;
                x.upload.clear();
            }
            x.state = ExchangeState::receiving_body;
            x.head_pending = x.options.receive_mode == ReceiveMode::streaming;
        }
        if(!readable && x.decoder.body.used) x.body_pending = true;
        x.receive_deadline = x.paused() || x.state == ExchangeState::sending ? U64_MAX :
            deadline(now_ms(), x.options.receive_idle_timeout_ms);
        return result;
    }

    RV Client::advance(ClientConnection& c, Exchange& x)
    {
        if(x.state == ExchangeState::connecting || x.state == ExchangeState::handshaking)
        {
            RV result = setup(c, x);
            if(failed(result)) return result;
        }
        usize quota = IO_QUOTA;
        while(quota && x.state == ExchangeState::sending)
        {
            // TCP permits independent reads during a stalled upload. Never interrupt a TLS write.
            if(c.uploading && (m_plain || c.read_pending || (!c.write_pending && c.transport->get_available_bytes())))
            {
                RV result = read(c, x, quota);
                if(failed(result) && result.errcode() != E_NOT_READY) return result;
                c.read_pending = !m_plain && failed(result);
                if(c.read_pending) return result;
                c.wait = Events::none;
                if(x.decoder.has_head() || !quota) break;
            }
            const void* data = c.uploading ? x.upload.data() : x.headers.data();
            usize size = c.uploading ? x.upload.size() : x.headers.size();
            RV result = c.send(data, size, quota);
            c.write_pending = result.errcode() == E_NOT_READY;
            if(failed(result))
            {
                if(result.errcode() == E_NOT_READY && m_plain && c.uploading)
                    c.wait |= Events::readable;
                return result;
            }
            if(c.sent == size)
            {
                c.sent = 0;
                if(!c.uploading)
                {
                    x.headers = Vector<u8>();
                    c.uploading = x.upload.size() != 0;
                    if(c.uploading) continue;
                }
                x.upload.clear();
                c.uploading = false;
                x.state = ExchangeState::receiving_headers;
                x.receive_deadline = deadline(now_ms(), x.options.receive_idle_timeout_ms);
            }
        }
        while(quota && x.state != ExchangeState::sending && !x.decoder.complete() && !x.decoder.body.full())
        {
            RV result = read(c, x, quota);
            if(failed(result)) return result;
        }
        if(x.decoder.complete() && !x.decoder.body.used)
        {
            x.finish();
            c.exchange = nullptr;
            if(x.decoder.close || c.early_response || c.input.size || c.transport->get_available_bytes())
                retire(c);
            else
            {
                c.wait = Events::readable;
                c.expires = deadline(now_ms(), m_options.idle_connection_timeout_ms);
            }
        }
        return ok;
    }

    void Client::retire(ClientConnection& c)
    {
        c.shutting_down = true;
        c.wait = Events::none;
        c.expires = deadline(now_ms(), SETUP_TIMEOUT);
    }

    usize Client::deliver(Span<ClientEvent> events)
    {
        // Round-robin across exchanges even with a one-element event span.
        usize written = 0;
        usize skipped = 0;
        while(written < events.size() && skipped < m_work.size())
        {
            if(m_cursor >= m_work.size()) m_cursor = 0;
            auto& x = m_work[m_cursor];
            if(!x->pending())
            {
                ++m_cursor;
                ++skipped;
                continue;
            }
            skipped = 0;
            auto type = x->notify();
            events[written++] = {type, Ref<IExchange>(x)};
            if(type == ClientEventType::headers_received || type == ClientEventType::body_available)
                ++m_cursor;
            else m_work.erase(m_work.begin() + m_cursor);
        }
        return written;
    }

    R<usize> Client::poll(Span<ClientEvent> events, u32 timeout_ms)
    {
        if(m_closed) return E_BAD_CALLING_TIME;
        if(events.empty() || !events.data()) return E_BAD_ARGUMENTS;
        u64 now = now_ms();
        bool available = m_pool.size() < m_options.max_connections;
        for(auto c : m_pool)
        {
            if(c->idle()) available = true;
            if(!c->socket || (c->wait == Events::none && (!c->exchange || !c->exchange->paused())))
                timeout_ms = 0;
            limit_wait(timeout_ms, now, c->expires);
        }
        for(auto& x : m_work)
        {
            if(x->pending() || (available && x->state == ExchangeState::queued)) timeout_ms = 0;
            limit_wait(timeout_ms, now, min(x->expires, x->receive_deadline));
        }

        // Sample idle sockets before assigning them. A FIN or stray data disqualifies reuse.
        Vector<Network::SocketPollEvent> ready(m_options.max_socket_events_per_poll);
        auto count = m_poller->poll({ready.data(), ready.size()}, timeout_ms);
        if(!count.valid()) return count.errcode();
        for(usize i = 0; i < count.get(); ++i)
        {
            auto c = static_cast<ClientConnection*>(ready[i].user_data);
            c->wait = Events::none;
            if(c->idle()) retire(*c);
        }

        now = now_ms();
        for(auto& x : m_work)
        {
            if(x->terminal()) continue;
            if(now >= min(x->expires, x->receive_deadline) || (x->connection && now >= x->connection->expires))
                x->stop(E_TIMEOUT);
        }
        for(usize i = 0; i < m_pool.size();)
        {
            auto& c = *m_pool[i];
            if(!c.socket || (c.shutting_down && now >= c.expires))
            {
                remove(i);
                continue;
            }
            if(c.idle() && now >= c.expires) retire(c);
            ++i;
        }
        for(auto& x : m_work)
        {
            if(x->state != ExchangeState::queued) continue;
            RV result = assign(*x);
            if(failed(result)) return result.errcode();
            if(x->state == ExchangeState::queued) break;
        }

        for(usize i = 0; i < m_pool.size();)
        {
            auto& c = *m_pool[i];
            if(c.exchange && c.wait == Events::none && !c.exchange->paused())
            {
                RV result = advance(c, *c.exchange);
                if(failed(result) && (result.errcode() != E_NOT_READY || c.wait == Events::none))
                {
                    c.exchange->stop(result.errcode());
                    remove(i);
                    continue;
                }
            }
            if(c.shutting_down && c.wait == Events::none)
            {
                RV result = c.retry(c.transport->shutdown());
                if(result.errcode() != E_NOT_READY)
                {
                    remove(i);
                    continue;
                }
            }
            RV result = c.update(m_poller.get());
            if(failed(result)) return result.errcode();
            ++i;
        }
        return deliver(events);
    }

    static bool valid_ipv4(const c8* name)
    {
        for(usize i = 0; i < 4; ++i)
        {
            if(i && *name++ != '.') return false;
            const c8* start = name;
            u32 part = 0;
            while(*name >= '0' && *name <= '9')
            {
                part = part * 10 + (*name++ - '0');
                if(part > 255) return false;
            }
            if(name == start || (*start == '0' && name - start > 1)) return false;
        }
        return !*name;
    }

    static bool valid_ipv6(const c8* p)
    {
        bool compressed = false;
        usize groups = 0;
        if(*p == ':')
        {
            if(p[1] != ':') return false;
            compressed = true;
            p += 2;
        }
        while(*p)
        {
            const c8* start = p;
            while((*p >= '0' && *p <= '9') || (*p >= 'a' && *p <= 'f') || (*p >= 'A' && *p <= 'F')) ++p;
            if(start == p || p - start > 4) return false;
            if(*p == '.')
            {
                if(!valid_ipv4(start)) return false;
                groups += 2;
                break;
            }
            ++groups;
            if(!*p) break;
            if(*p++ != ':' || !*p) return false;
            if(*p == ':')
            {
                if(compressed) return false;
                compressed = true;
                ++p;
            }
        }
        return compressed ? groups < 8 : groups == 8;
    }

    static bool valid_host(const String& name, bool ipv6)
    {
        if(name.empty() || name.size() > 253 || strlen(name.c_str()) != name.size()) return false;
        if(ipv6) return valid_ipv6(name.c_str());
        bool numeric = true;
        usize label = 0;
        for(usize i = 0; i < name.size(); ++i)
        {
            c8 ch = name[i];
            if(ch == '.')
            {
                if(!label || name[i - 1] == '-') return false;
                label = 0;
                continue;
            }
            if(ch < '0' || ch > '9')
            {
                numeric = false;
                if(ch == '-' && !label) return false;
                if(ch != '-' && !(ch >= 'a' && ch <= 'z') && !(ch >= 'A' && ch <= 'Z')) return false;
            }
            if(++label > 63) return false;
        }
        return numeric ? valid_ipv4(name.c_str()) : label && name[name.size() - 1] != '-';
    }

    static R<Ref<IClient>> create_client(const ClientEndpoint& endpoint, const ClientOptions& options,
        u16 default_port, TransportFactory&& factory, bool plain)
    {
        if(!factory || !default_port || !options.max_connections || !options.max_pending_requests ||
            !options.max_status_line_size || !options.max_header_section_size || !options.max_header_count ||
            !options.streaming_buffer_size || !options.max_socket_events_per_poll) return E_BAD_ARGUMENTS;
        u16 port;
        switch(endpoint.address.family)
        {
        case Network::AddressFamily::ipv4: port = endpoint.address.ipv4.port; break;
        case Network::AddressFamily::ipv6: port = endpoint.address.ipv6.port; break;
        default: return E_BAD_ARGUMENTS;
        }
        bool ipv6 = endpoint.hostname.find(':') != String::npos;
        if(!port || !valid_host(endpoint.hostname, ipv6)) return E_BAD_ARGUMENTS;
        auto poller = Network::new_socket_poller();
        if(!poller.valid()) return poller.errcode();
        auto client = new_object<Client>();
        client->m_poller = move(poller.get());
        client->m_address = endpoint.address;
        client->m_options = options;
        client->m_factory = move(factory);
        client->m_plain = plain;
        String& authority = client->m_authority;
        if(ipv6) authority.push_back('[');
        authority.append(endpoint.hostname);
        if(ipv6) authority.push_back(']');
        if(port != default_port)
        {
            c8 suffix[8];
            snprintf(suffix, sizeof(suffix), ":%u", (u32)port);
            authority.append(suffix);
        }
        return Ref<IClient>(client);
    }

    LUNA_HTTP_API R<Ref<IClient>> new_client_with_transport(const ClientEndpoint& endpoint,
        const ClientOptions& options, u16 default_port, TransportFactory&& factory)
    {
        return create_client(endpoint, options, default_port, move(factory), false);
    }

    LUNA_HTTP_API R<Ref<IClient>> new_client(const ClientEndpoint& endpoint, const ClientOptions& options)
    {
        return create_client(endpoint, options, 80, bind_tcp, true);
    }
}
