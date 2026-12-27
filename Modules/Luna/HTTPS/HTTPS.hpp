/*!
* This file is a portion of LunaSDK.
* For conditions of distribution and use, see the disclaimer
* and license in LICENSE.txt
*
* @file HTTPS.hpp
* @author JXMaster
* @date 2026/12/22
*/
#pragma once
#include <Luna/HTTP/HTTP.hpp>
#include <Luna/TLS/TLS.hpp>

#ifndef LUNA_HTTPS_API
#define LUNA_HTTPS_API
#endif

namespace Luna::HTTPS
{
    //! @addtogroup HTTPS HTTPS
    //! HTTP/1.x over TLS with explicit trust and identity settings.
    //! @{

    //! Per-connection authentication data borrowed by a synchronous request handler.
    struct RequestContext
    {
        //! Peer certificate chain or null if the server permits anonymous access and no certificate
        //! was supplied. Retain a strong reference to use the snapshot after dispatch.
        TLS::ICertificate* peer_certificate = nullptr;
    };

    //! Handles a complete request with its own authenticated connection metadata.
    //! The handler runs on the server poll thread and must not reenter the server.
    using RequestHandler = Function<R<HTTP::Response>(const HTTP::Request&, const RequestContext&)>;

    //! Creates an HTTPS client for one resolved destination and one retained client TLS context.
    //! The original hostname identifies the server for TLS verification and the Host field.
    //! Only absent ALPN or http/1.1 is accepted. Failures never trigger a plaintext retry.
    LUNA_HTTPS_API R<Ref<HTTP::IClient>> new_client(const HTTP::ClientEndpoint& endpoint,
        TLS::IContext* context, const HTTP::ClientOptions& options = {});

    //! Binds an HTTPS listener using a retained server TLS context and an ordinary HTTP handler.
    //! The server authenticates connections according to the context before dispatch.
    LUNA_HTTPS_API R<Ref<HTTP::IServer>> new_server(const Network::SocketAddress& address,
        TLS::IContext* context, HTTP::RequestHandler&& handler, const HTTP::ServerOptions& options = {});

    //! Binds an HTTPS listener and supplies a peer certificate snapshot to each request handler.
    //! Connection authentication is controlled by the retained server TLS context.
    LUNA_HTTPS_API R<Ref<HTTP::IServer>> new_server(const Network::SocketAddress& address,
        TLS::IContext* context, RequestHandler&& handler, const HTTP::ServerOptions& options = {});

    //! Selects the appropriate handler wrapper for an unwrapped function or lambda.
    template <typename _Handler>
    inline R<Ref<HTTP::IServer>> new_server(const Network::SocketAddress& address,
        TLS::IContext* context, _Handler&& handler, const HTTP::ServerOptions& options = {})
    {
        if constexpr(requires(const HTTP::Request& request, const RequestContext& peer) { handler(request, peer); })
            return new_server(address, context, RequestHandler(forward<_Handler>(handler)), options);
        else return new_server(address, context, HTTP::RequestHandler(forward<_Handler>(handler)), options);
    }

    //! Returns the HTTPS module. Registration adds HTTP, TLS and TLSNetwork dependencies.
    LUNA_HTTPS_API Module* module_https();

    //! @}
}
