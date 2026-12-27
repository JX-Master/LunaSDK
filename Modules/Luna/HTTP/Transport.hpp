/*!
* This file is a portion of LunaSDK.
* For conditions of distribution and use, see the disclaimer
* and license in LICENSE.txt
*
* @file Transport.hpp
* @author JXMaster
* @date 2026/12/22
*/
#pragma once
#include "Client.hpp"
#include "Server.hpp"
#include <Luna/Network/SocketPoller.hpp>
#include "Transport.generated.hpp"

namespace Luna::HTTP
{
    //! @addtogroup HTTP
    //! @{

    //! @interface ITransport
    //! One non-blocking plaintext stream on a connected socket owned and polled by HTTP.
    //! On E_NOT_READY the same operation is retried according to get_wait_events().
    struct [[Luna::interface("{01A29C7C-EFBA-7FB5-899C-6972AAAF2218}")]] ITransport : virtual Interface
    {
        //! Completes protocol setup before HTTP data can be exchanged.
        virtual RV handshake() = 0;
        //! Accepts plaintext bytes. A blocked write is retried with the same pointer, contents and length.
        virtual RV send(const void* buffer, usize size, usize* out_sent_bytes) = 0;
        //! Reads plaintext. A successful zero count denotes orderly end of stream.
        virtual RV receive(void* buffer, usize size, usize* out_received_bytes) = 0;
        //! Reports locally buffered plaintext that can be read without waiting.
        virtual usize get_available_bytes() = 0;
        //! Returns the readiness needed to resume the last blocked operation.
        virtual Network::SocketEventFlag get_wait_events() = 0;
        //! Finishes the local stream before HTTP closes the underlying socket.
        virtual RV shutdown() = 0;
    };

    //! Binds one connected socket. The transport must leave registration and socket closure to HTTP.
    using TransportFactory = Function<R<Ref<ITransport>>(Network::ITCPSocket*)>;
    //! Synchronous adapter dispatch. Borrow the transport only to inspect connection metadata.
    using TransportRequestHandler = Function<R<Response>(const Request&, ITransport*)>;

    //! Creates a client using the specified authority default port and connected socket factory.
    LUNA_HTTP_API R<Ref<IClient>> new_client_with_transport(const ClientEndpoint& endpoint,
        const ClientOptions& options, u16 default_port, TransportFactory&& factory);
    //! Starts a server with a factory and dispatch hook paired with each accepted connection.
    LUNA_HTTP_API R<Ref<IServer>> new_server_with_transport(const Network::SocketAddress& address,
        TransportFactory&& factory, TransportRequestHandler&& handler, const ServerOptions& options = {});

    //! @}
}
