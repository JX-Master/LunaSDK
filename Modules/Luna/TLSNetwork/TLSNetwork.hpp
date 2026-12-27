/*!
* This file is a portion of LunaSDK.
* For conditions of distribution and use, see the disclaimer
* and license in LICENSE.txt
*
* @file TLSNetwork.hpp
* @author JXMaster
* @date 2026/12/21
*/
#pragma once
#include <Luna/TLS/TLS.hpp>
#include <Luna/Network/SocketPoller.hpp>

#ifndef LUNA_TLS_NETWORK_API
#define LUNA_TLS_NETWORK_API
#endif

namespace Luna::TLSNetwork
{
    //! @addtogroup TLSNetwork TLSNetwork
    //! @{

    //! Binds a TLS session to a connected, non-blocking TCP socket.
    //! @param[in] context TLS configuration retained by the session.
    //! @param[in] socket Connected socket from connect or accept. The session retains a strong reference.
    //! @param[in] desc Per-connection settings, including the expected server identity on clients.
    //! @return Returns a session ready for handshake. A pending TCP connection returns @ref E_NOT_READY.
    //! A failed TCP connection reports the cached socket error. Other disconnected states return
    //! @ref Network::E_NOT_CONNECTED.
    //! @remark The caller owns polling and socket closure. Use only the TLS session for transfers
    //! while bound. Release the session and remove any poll registration before closing the socket.
    LUNA_TLS_NETWORK_API R<Ref<TLS::IConnection>> new_connection(TLS::IContext* context,
        Network::ITCPSocket* socket, const TLS::ConnectionDesc& desc);

    //! Converts the last TLS retry condition to socket readiness interests without performing I/O.
    //! @param[in] connection Session whose last operation returned @ref E_NOT_READY.
    //! @return Returns readable or writable for the pending operation, or none for no wait or a null session.
    //! @remark Retry the same operation on readiness. A send may require input and a receive may require output.
    LUNA_TLS_NETWORK_API Network::SocketEventFlag get_wait_events(TLS::IConnection* connection);

    //! Gets the TLSNetwork module. It registers TLS and Network as dependencies.
    LUNA_TLS_NETWORK_API Module* module_tls_network();

    //! @}
}
