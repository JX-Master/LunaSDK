/*!
* This file is a portion of LunaSDK.
* For conditions of distribution and use, see the disclaimer
* and license in LICENSE.txt
*
* @file ClientImpl.hpp
* @author JXMaster
* @date 2026/12/22
*/
#pragma once
#include "HTTPImpl.hpp"
#include "ClientImpl.generated.hpp"

namespace Luna::HTTP
{
    struct ClientConnection;

    struct [[Luna::struct("{01A29C7C-EFBA-7ECF-AF72-058CA525E685}")]] Exchange : IExchange
    {
        luiimpl();
        RequestOptions options;
        ExchangeState state = ExchangeState::queued;
        ResultCode error;
        ClientConnection* connection = nullptr; // Cleared before detaching from the pool.
        u64 expires = U64_MAX;
        u64 receive_deadline = U64_MAX;
        Vector<u8> headers;
        Blob upload;
        Decoder decoder;
        ClientResponse response;
        bool head_method = false;
        bool head_pending = false;
        bool body_pending = false;
        bool taken = false;

        ExchangeState get_status() override { return state; }
        ResultCode get_error() override { return error; }
        const ResponseHead* get_response_head() override;
        u64 get_received_body_size() override { return decoder.body.total; }
        usize get_available_bytes() override { return decoder.body.used; }
        RV receive(void* buffer, usize size, usize* received) override;
        R<ClientResponse> take_response() override;
        RV cancel() override;
        bool terminal() const { return state >= ExchangeState::completed; }
        bool pending() const { return head_pending || body_pending || terminal(); }
        bool paused() const { return decoder.body.full() || (decoder.complete() && decoder.body.used); }
        void stop(ResultCode reason);
        void finish();
        ClientEventType notify();
    };

    struct ClientConnection : Channel
    {
        Network::ISocketPoller* poller = nullptr;
        Exchange* exchange = nullptr; // Retained in Client::m_work until terminal delivery.
        bool shutting_down = false;
        bool uploading = false;
        bool read_pending = false;
        bool write_pending = false;
        bool early_response = false;
        bool idle() const { return !exchange && !shutting_down; }
    };

    struct [[Luna::struct("{01A29C7C-EFBA-7830-B304-95B31B0E0E66}")]] Client : IClient
    {
        luiimpl();
        Ref<Network::ISocketPoller> m_poller;
        Network::SocketAddress m_address;
        String m_authority;
        ClientOptions m_options;
        TransportFactory m_factory;
        Vector<Ref<Exchange>> m_work;
        Vector<ClientConnection*> m_pool;
        usize m_cursor = 0;
        bool m_closed = false;
        bool m_plain = false;

        ~Client() { close(); }
        R<Ref<IExchange>> submit(ClientRequest&& request, const RequestOptions& options) override;
        R<usize> poll(Span<ClientEvent> events, u32 timeout_ms) override;
        void wake() override { if(m_poller) m_poller->wake(); }
        bool is_closed() override { return m_closed; }
        void close() override;

        void remove(usize index);
        RV assign(Exchange& exchange);
        RV setup(ClientConnection& c, Exchange& exchange);
        RV advance(ClientConnection& c, Exchange& exchange);
        RV read(ClientConnection& c, Exchange& exchange, usize& quota);
        void retire(ClientConnection& c);
        usize deliver(Span<ClientEvent> events);
    };
}
