/*!
* This file is a portion of LunaSDK.
* For conditions of distribution and use, see the disclaimer
* and license in LICENSE.txt
*
* @file HTTPImpl.hpp
* @author JXMaster
* @date 2026/12/22
*/
#pragma once
#include "Codec.hpp"
#include <Luna/Runtime/Algorithm.hpp>
#include <Luna/Runtime/Time.hpp>
#include "HTTPImpl.generated.hpp"

namespace Luna::HTTP
{
    using Events = Network::SocketEventFlag;
    constexpr usize IO_SIZE = 16 * 1024;
    constexpr usize IO_QUOTA = 256 * 1024;
    constexpr u32 SETUP_TIMEOUT = 10000;

    inline u64 now_ms() { return (u64)(get_ticks() * (1000.0 / get_ticks_per_second())); }
    inline u64 deadline(u64 now, u32 duration) { return duration == U32_MAX ? U64_MAX : now + duration; }
    inline void limit_wait(u32& wait, u64 now, u64 end)
    {
        if(now >= end) wait = 0;
        else if(end - now < wait) wait = (u32)(end - now);
    }

    struct [[Luna::struct("{01A29C7C-EFBB-709C-A069-FB600E0D149C}")]] TCPTransport : ITransport
    {
        luiimpl();
        Ref<Network::ITCPSocket> m_socket;
        Events m_wait = Events::none;

        RV handshake() override { return ok; }
        RV send(const void* data, usize size, usize* sent) override;
        RV receive(void* data, usize size, usize* received) override;
        usize get_available_bytes() override { return 0; }
        Events get_wait_events() override { return m_wait; }
        RV shutdown() override { return ok; }
    };

    R<Ref<ITransport>> bind_tcp(Network::ITCPSocket* socket);

    // The owner chooses the operation. Readiness only tells it when to retry.
    struct Channel
    {
        Ref<Network::ITCPSocket> socket;
        Ref<ITransport> transport;
        Network::socket_poll_token_t token;
        Events wait = Events::none;
        Events registered = Events::none;
        u64 expires = U64_MAX;
        Blob buffer;
        Input input = {};
        usize sent = 0;

        RV update(Network::ISocketPoller* poller);
        void release(Network::ISocketPoller* poller);
        RV send(const void* data, usize size, usize& quota);
        RV receive(usize& quota);
        RV retry(RV result);
    };

    struct ServerConnection : Channel
    {
        Network::SocketAddress remote = {};
        Decoder decoder;
        Request request;
        Vector<u8> output;
        bool handshaking = true;
        bool closing = false;
    };

    struct [[Luna::struct("{C3CF9611-10C1-46FD-A789-3A20B3D0B526}")]] Server : IServer
    {
        luiimpl();
        Ref<Network::ITCPSocket> m_listener;
        Ref<Network::ISocketPoller> m_poller;
        Network::socket_poll_token_t m_listener_token;
        TransportFactory m_factory;
        TransportRequestHandler m_handler;
        ServerOptions m_options;
        Vector<ServerConnection*> m_connections;
        bool m_closed = true;
        bool m_listening = true;

        ~Server();
        RV init(const Network::SocketAddress& address, TransportFactory&& factory,
            TransportRequestHandler&& handler, const ServerOptions& options);
        R<usize> poll(u32 timeout_ms) override;
        RV get_local_address(Network::SocketAddress& address) override;
        bool is_closed() override { return m_closed; }
        void close() override;
        void wake() override;
        RV accept();
        void remove(usize index);
        RV advance(ServerConnection& connection, usize& dispatched);
        void dispatch(ServerConnection& connection);
    };
}
