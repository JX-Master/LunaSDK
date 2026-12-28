/*!
* This file is a portion of LunaSDK.
* For conditions of distribution and use, see the disclaimer
* and license in LICENSE.txt
*
* @file HTTPS.cpp
* @author JXMaster
* @date 2026/12/22
*/
#include <Luna/Runtime/PlatformDefines.hpp>
#define LUNA_HTTPS_API LUNA_EXPORT
#include "HTTPSImpl.hpp"
#include "HTTPS.meta.generated.hpp"

namespace Luna::HTTPS
{
    struct HTTPSModule : Module
    {
        const c8* get_name() override { return "HTTPS"; }
        RV on_register() override
        {
            Meta::register_HTTPS_types();
            return add_dependency_modules(this,
                {HTTP::module_http(), TLS::module_tls(), TLSNetwork::module_tls_network()});
        }
    };

    LUNA_HTTPS_API Module* module_https()
    {
        static HTTPSModule module;
        return &module;
    }

    RV HTTPSTransport::handshake()
    {
        RV result = m_session->handshake();
        if(failed(result)) return result;
        const c8* protocol = m_session->get_alpn_protocol();
        if(protocol && strcmp(protocol, "http/1.1")) return E_NOT_SUPPORTED;
        if(m_snapshot)
        {
            auto peer = m_session->get_peer_certificate();
            if(peer.valid()) m_peer = move(peer.get());
            else if(peer.errcode() != E_NOT_FOUND) return peer.errcode();
        }
        return ok;
    }

    static HTTP::TransportFactory bind_tls(TLS::IContext* context, const String& hostname, bool snapshot)
    {
        return [owner = Ref<TLS::IContext>(context), hostname, snapshot](Network::ITCPSocket* socket)
            -> R<Ref<HTTP::ITransport>>
        {
            TLS::ConnectionDesc desc;
            if(!hostname.empty()) desc.hostname = hostname.c_str();
            auto session = TLSNetwork::new_connection(owner.get(), socket, desc);
            if(!session.valid()) return session.errcode();
            auto transport = new_object<HTTPSTransport>();
            transport->m_session = move(session.get());
            transport->m_snapshot = snapshot;
            return Ref<HTTP::ITransport>(transport);
        };
    }

    LUNA_HTTPS_API R<Ref<HTTP::IClient>> new_client(const HTTP::ClientEndpoint& endpoint,
        TLS::IContext* context, const HTTP::ClientOptions& options)
    {
        if(!is_module_initialized(module_https())) return E_BAD_CALLING_TIME;
        if(!context || context->get_role() != TLS::Role::client) return E_BAD_ARGUMENTS;
        return HTTP::new_client_with_transport(endpoint, options, 443, bind_tls(context, endpoint.hostname, false));
    }

    LUNA_HTTPS_API R<Ref<HTTP::IServer>> new_server(const Network::SocketAddress& address,
        TLS::IContext* context, HTTP::RequestHandler&& handler, const HTTP::ServerOptions& options)
    {
        if(!is_module_initialized(module_https())) return E_BAD_CALLING_TIME;
        if(!handler || !context || context->get_role() != TLS::Role::server) return E_BAD_ARGUMENTS;
        return HTTP::new_server_with_transport(address, bind_tls(context, {}, false),
            [handler = move(handler)](const HTTP::Request& request, HTTP::ITransport*)
            {
                return handler(request);
            }, options);
    }

    LUNA_HTTPS_API R<Ref<HTTP::IServer>> new_server(const Network::SocketAddress& address,
        TLS::IContext* context, RequestHandler&& handler, const HTTP::ServerOptions& options)
    {
        if(!is_module_initialized(module_https())) return E_BAD_CALLING_TIME;
        if(!handler || !context || context->get_role() != TLS::Role::server) return E_BAD_ARGUMENTS;
        return HTTP::new_server_with_transport(address, bind_tls(context, {}, true),
            [handler = move(handler)](const HTTP::Request& request, HTTP::ITransport* transport)
            {
                auto connection = cast_object<HTTPSTransport>(transport->get_object());
                return handler(request, RequestContext{connection->m_peer ? connection->m_peer.get() : nullptr});
            }, options);
    }
}
