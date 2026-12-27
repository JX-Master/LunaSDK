/*!
* This file is a portion of LunaSDK.
* For conditions of distribution and use, see the disclaimer
* and license in LICENSE.txt
*
* @file HTTPSImpl.hpp
* @author JXMaster
* @date 2026/12/22
*/
#pragma once
#include "../HTTPS.hpp"
#include <Luna/TLSNetwork/TLSNetwork.hpp>
#include "HTTPSImpl.generated.hpp"

namespace Luna::HTTPS
{
    struct [[Luna::struct("{01A29C7C-EFBB-7D7D-8BFD-413445DCD872}")]] HTTPSTransport : HTTP::ITransport
    {
        luiimpl();
        Ref<TLS::IConnection> m_session;
        Ref<TLS::ICertificate> m_peer;
        bool m_snapshot = false;

        RV handshake() override;
        RV send(const void* buffer, usize size, usize* sent) override
        {
            return m_session->send(buffer, size, sent);
        }
        RV receive(void* buffer, usize size, usize* received) override
        {
            return m_session->receive(buffer, size, received);
        }
        usize get_available_bytes() override { return m_session->get_available_bytes(); }
        Network::SocketEventFlag get_wait_events() override { return TLSNetwork::get_wait_events(m_session.get()); }
        RV shutdown() override { return m_session->shutdown(); }
    };
}
