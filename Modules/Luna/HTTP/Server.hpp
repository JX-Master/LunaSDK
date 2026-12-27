/*!
* This file is a portion of LunaSDK.
* For conditions of distribution and use, see the disclaimer
* and license in LICENSE.txt
*
* @file Server.hpp
* @author JXMaster
* @date 2026/12/22
*/
#pragma once
#include "Message.hpp"
#include "Server.generated.hpp"

namespace Luna::HTTP
{
    //! @addtogroup HTTP
    //! @{

    //! Handles one completely received request.
    //! @details The handler runs synchronously on the thread calling @ref IServer::poll. Returning
    //! an error generates a `500 Internal Server Error` response for this request. The handler
    //! must not call methods on the server that is dispatching it.
    using RequestHandler = Function<R<Response>(const Request& request)>;

    //! Configures resource limits and per-poll work quotas for one HTTP server.
    struct ServerOptions
    {
        //! Maximum number of simultaneously accepted client connections.
        usize max_connections = 1024;
        //! Maximum number of bytes in one request line, excluding its terminating CRLF.
        usize max_request_line_size = 8 * 1024;
        //! Maximum number of bytes in one header or trailer section, including terminating CRLFs.
        usize max_header_section_size = 64 * 1024;
        //! Maximum number of field lines in one header or trailer section.
        usize max_header_count = 100;
        //! Maximum decoded request content size in bytes.
        usize max_body_size = 16 * 1024 * 1024;
        //! Maximum unsent serialized response bytes buffered for one connection.
        usize max_buffered_output_size = 16 * 1024 * 1024 + 64 * 1024;
        //! Native listen backlog passed to the TCP socket.
        i32 listen_backlog = 128;
        //! Maximum connections accepted by one @ref IServer::poll call.
        u32 max_accepts_per_poll = 64;
        //! Maximum complete requests dispatched by one @ref IServer::poll call.
        u32 max_requests_per_poll = 64;
        //! Maximum readiness events consumed by one @ref IServer::poll call.
        u32 max_socket_events_per_poll = 256;
    };

    //! @interface IServer
    //! Runs one event-driven HTTP origin server over a non-blocking TCP listener.
    //! @details Except for @ref wake, this interface is not thread-safe. The thread calling
    //! @ref poll owns the server, all accepted sockets, and handler execution.
    struct [[Luna::interface("{1F341136-A051-4A5F-9C02-67A0E073D1CC}")]] IServer : virtual Interface
    {
        //! Performs one bounded server reactor iteration.
        //! @param[in] timeout_ms Maximum time to wait for socket readiness. `0` performs a
        //! non-blocking iteration and `U32_MAX` may wait indefinitely.
        //! @return Returns the number of complete requests dispatched during this call.
        //! @details Listener, poller, and internal server failures are returned to the caller.
        //! An individual client connection failure closes that connection without failing the
        //! server. A handler error is converted into an HTTP 500 response.
        virtual R<usize> poll(u32 timeout_ms = 0) = 0;

        //! Gets the effective local listener address.
        //! @param[out] address Receives the bound address, including an automatically assigned port.
        //! @return Returns @ref E_BAD_CALLING_TIME after the server is closed.
        virtual RV get_local_address(Network::SocketAddress& address) = 0;

        //! Tests whether this server has been closed.
        virtual bool is_closed() = 0;

        //! Closes the listener and every accepted connection.
        //! @details This operation is idempotent and must be called on the server owner thread.
        virtual void close() = 0;

        //! Wakes one thread blocked in @ref poll.
        //! @details This is the only thread-safe server method. It does not close or otherwise
        //! mutate the server and may be coalesced with other wake calls.
        virtual void wake() = 0;
    };

    //! Creates, binds, and starts one HTTP server.
    //! @param[in] address The TCP address on which the server listens. A port of zero asks the
    //! platform to select an available port.
    //! @param[in] handler The synchronous request handler retained by the server.
    //! @param[in] options Resource limits and per-poll work quotas copied by the server.
    //! @return Returns the listening server, or an argument, socket, bind, listen, or poller error.
    LUNA_HTTP_API R<Ref<IServer>> new_server(
        const Network::SocketAddress& address,
        RequestHandler&& handler,
        const ServerOptions& options = ServerOptions());

    //! @}
}
