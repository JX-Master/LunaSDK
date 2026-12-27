/*!
* This file is a portion of LunaSDK.
* For conditions of distribution and use, see the disclaimer
* and license in LICENSE.txt
*
* @file TLSNetwork.cpp
* @author JXMaster
* @date 2026/12/21
*/
#include <Luna/Runtime/PlatformDefines.hpp>
#define LUNA_TLS_NETWORK_API LUNA_EXPORT
#include "../TLSNetwork.hpp"
#include <Luna/TLS/IO.hpp>
#include <mbedtls/net_sockets.h>
#include <limits.h>

namespace Luna::TLSNetwork
{
    struct TLSNetworkModule : Module
    {
        const c8* get_name() override { return "TLSNetwork"; }
        RV on_register() override
        {
            return add_dependency_modules(this, {TLS::module_tls(), module_network()});
        }
    };

    LUNA_TLS_NETWORK_API Module* module_tls_network()
    {
        static TLSNetworkModule module;
        return &module;
    }

    static int transfer_error(ResultCode error, bool sending)
    {
        if(error == E_NOT_READY || error == E_INTERRUPTED)
            return sending ? MBEDTLS_ERR_SSL_WANT_WRITE : MBEDTLS_ERR_SSL_WANT_READ;
        if(error == Network::E_CONNECTION_RESET) return MBEDTLS_ERR_NET_CONN_RESET;
        return sending ? MBEDTLS_ERR_NET_SEND_FAILED : MBEDTLS_ERR_NET_RECV_FAILED;
    }

    static int socket_send(void* userdata, const unsigned char* data, size_t size)
    {
        auto socket = static_cast<Network::ITCPSocket*>(userdata);
        usize sent = 0;
        RV result = socket->send(data, size > INT_MAX ? INT_MAX : size, &sent);
        if(failed(result)) return transfer_error(result.errcode(), true);
        return (int)sent;
    }

    static int socket_receive(void* userdata, unsigned char* data, size_t size)
    {
        auto socket = static_cast<Network::ITCPSocket*>(userdata);
        usize received = 0;
        RV result = socket->receive(data, size > INT_MAX ? INT_MAX : size, &received);
        if(failed(result)) return transfer_error(result.errcode(), false);
        return (int)received;
    }

    LUNA_TLS_NETWORK_API R<Ref<TLS::IConnection>> new_connection(TLS::IContext* context,
        Network::ITCPSocket* socket, const TLS::ConnectionDesc& desc)
    {
        if(!is_module_initialized(module_tls_network())) return E_BAD_CALLING_TIME;
        if(!context || !socket) return E_BAD_ARGUMENTS;
        switch(socket->get_status())
        {
        case Network::TCPConnectionState::connected: break;
        case Network::TCPConnectionState::connecting: return E_NOT_READY;
        case Network::TCPConnectionState::error: return socket->get_error();
        default: return Network::E_NOT_CONNECTED;
        }

        TLS::IOCallbacks io;
        io.userdata = socket;
        io.owner = ObjRef(socket->get_object());
        io.send = socket_send;
        io.receive = socket_receive;
        return TLS::new_connection(context, desc, io);
    }

    LUNA_TLS_NETWORK_API Network::SocketEventFlag get_wait_events(TLS::IConnection* connection)
    {
        if(!connection) return Network::SocketEventFlag::none;
        switch(connection->get_wait_for())
        {
        case TLS::WaitFor::read: return Network::SocketEventFlag::readable;
        case TLS::WaitFor::write: return Network::SocketEventFlag::writable;
        default: return Network::SocketEventFlag::none;
        }
    }
}
