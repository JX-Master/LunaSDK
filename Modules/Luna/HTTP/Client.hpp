/*!
* This file is a portion of LunaSDK.
* For conditions of distribution and use, see the disclaimer
* and license in LICENSE.txt
*
* @file Client.hpp
* @author JXMaster
* @date 2026/12/22
*/
#pragma once
#include "Message.hpp"
#include "Client.generated.hpp"

namespace Luna::HTTP
{
    //! @addtogroup HTTP
    //! @{

    //! A single origin. The application resolves the hostname before creating the client.
    struct ClientEndpoint
    {
        //! Original ASCII DNS name or unbracketed IP literal without a port.
        String hostname;
        //! Resolved IPv4 or IPv6 destination with a nonzero port.
        Network::SocketAddress address = {};
    };

    //! Selects how to deliver decoded response bytes.
    enum class ReceiveMode : u8
    {
        //! Accumulate the entire response and report only the terminal event.
        buffered,
        //! Use a bounded ring drained by @ref IExchange::receive.
        streaming,
    };

    //! Per-request policy. U32_MAX disables the corresponding timeout.
    struct RequestOptions
    {
        //! Delivery mode.
        ReceiveMode receive_mode = ReceiveMode::buffered;
        //! Total duration including queueing, setup and backpressure.
        u32 timeout_ms = 30000;
        //! Maximum receive inactivity while waiting for peer data.
        u32 receive_idle_timeout_ms = 30000;
        //! Maximum decoded content size in either mode.
        u64 max_body_size = U64_MAX;
    };

    //! Connection, parser and memory limits for a client.
    struct ClientOptions
    {
        //! Maximum number of simultaneous connections, one request per connection.
        usize max_connections = 4;
        //! Maximum retained exchanges including undelivered terminal events.
        usize max_pending_requests = 256;
        //! Maximum status line size excluding CRLF.
        usize max_status_line_size = 8 * 1024;
        //! Maximum header or trailer section size including CRLFs.
        usize max_header_section_size = 64 * 1024;
        //! Maximum field lines per section.
        usize max_header_count = 100;
        //! Maximum retained bytes in one buffered response.
        usize max_buffered_body_size = 16 * 1024 * 1024;
        //! Ring capacity per active streaming response, in bytes.
        usize streaming_buffer_size = 64 * 1024;
        //! Time allowed for TCP connect and transport handshake.
        u32 connect_timeout_ms = 10000;
        //! Maximum time to retain an unused persistent connection.
        u32 idle_connection_timeout_ms = 60000;
        //! Maximum socket events used by one poll.
        u32 max_socket_events_per_poll = 256;
    };

    //! Progress of a single exchange.
    enum class ExchangeState : u8
    {
        queued,             //!< Awaiting a connection.
        connecting,         //!< Establishing TCP.
        handshaking,        //!< Setting up the transport.
        sending,            //!< Writing the request.
        receiving_headers,  //!< Awaiting a final response head.
        receiving_body,     //!< Decoding or waiting for the consumer.
        completed,          //!< Verified complete and drained.
        cancelled,          //!< Cancelled by the application or owner close.
        error,              //!< Failed. Inspect get_error().
    };

    //! @interface IExchange
    //! A retained request and result. Use on the client owner thread only.
    struct [[Luna::interface("{01A29C7C-EFB3-7C54-8077-C525E007931B}")]] IExchange : virtual Interface
    {
        //! Returns the current phase or terminal state.
        virtual ExchangeState get_status() = 0;
        //! Returns the cached failure or a success code.
        virtual ResultCode get_error() = 0;
        //! Borrows the final head until result transfer or destruction. Null if unavailable.
        virtual const ResponseHead* get_response_head() = 0;
        //! Returns the cumulative decoded size, including consumed bytes.
        virtual u64 get_received_body_size() = 0;
        //! Returns the currently readable streaming prefix length.
        virtual usize get_available_bytes() = 0;
        //! Copies locally available streaming data to a nonempty buffer without doing I/O.
        //! @return E_NOT_READY while empty and pending, or success with zero bytes at verified end.
        //! Earlier bytes are provisional until completion. All arguments are required.
        virtual RV receive(void* buffer, usize size, usize* out_received_bytes) = 0;
        //! Transfers the completed result once. Returns E_NOT_READY while pending or the cached failure.
        virtual R<ClientResponse> take_response() = 0;
        //! Cancels pending work and retires any active connection. Terminal work returns E_BAD_CALLING_TIME.
        virtual RV cancel() = 0;
    };

    //! Notifications produced by @ref IClient::poll.
    enum class ClientEventType : u8
    {
        headers_received,   //!< The final head is available in streaming mode.
        body_available,     //!< An empty streaming buffer became readable. Drain until E_NOT_READY.
        completed,          //!< The result can be taken.
        cancelled,          //!< The exchange was cancelled.
        error,              //!< The exchange failed.
    };

    //! One notification retaining its exchange independently of the client.
    struct ClientEvent
    {
        //! Notification kind.
        ClientEventType type;
        //! Exchange that produced the event.
        Ref<IExchange> exchange;
    };

    //! @interface IClient
    //! A poll-driven client for one origin. Only wake() is thread-safe.
    struct [[Luna::interface("{01A29C7C-EFBA-7A3A-A07B-16FB52FF77BB}")]] IClient : virtual Interface
    {
        //! Validates and queues a request. E_OUT_OF_RESOURCE signals a full queue.
        //! Rejected submissions produce no event. Accepted requests are never automatically replayed.
        virtual R<Ref<IExchange>> submit(ClientRequest&& request, const RequestOptions& options = {}) = 0;
        //! Advances work and fills a nonempty span. Undelivered events remain pending.
        //! @return Number of events written. U32_MAX allows waiting up to the nearest internal deadline.
        virtual R<usize> poll(Span<ClientEvent> events, u32 timeout_ms = 0) = 0;
        //! Interrupts a wait. Multiple wakeups may coalesce.
        virtual void wake() = 0;
        //! Returns true after immediate shutdown.
        virtual bool is_closed() = 0;
        //! Cancels live exchanges and drops undelivered events. Safe to call repeatedly.
        virtual void close() = 0;
    };

    //! Creates a plain HTTP client. Copies the endpoint and policy without resolving or connecting.
    LUNA_HTTP_API R<Ref<IClient>> new_client(const ClientEndpoint& endpoint, const ClientOptions& options = {});

    //! @}
}
