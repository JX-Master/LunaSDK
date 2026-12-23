The HTTP client sends HTTP/1.1 requests to one service using non-blocking [[Sockets]]. It owns connection setup, a bounded queue and a reusable connection pool. The application supplies the destination, drives progress and chooses how to consume each response.

## Concepts

A `ClientEndpoint` identifies the service and its resolved destination. An `IClient` owns one endpoint and one transport policy. Each accepted `ClientRequest` creates an `IExchange` for the lifetime of that request and response. Several exchanges can run concurrently on different connections. Each connection serves one exchange at a time.

| Use case | Guide |
| --- | --- |
| Build requests and interpret responses | [[HTTP Client Messages]] |
| Drive the client, handle timeouts and cancel work | [[Polling HTTP Clients]] |
| Receive a complete bounded document | [[Buffered HTTP Responses]] |
| Consume a download or a long-lived feed incrementally | [[Streaming HTTP Responses]] |
| Connect to an authenticated service | [[HTTPS Client]] |

## Programming guide

### Initialize and select a destination

Declare `DependsOn("Runtime", "HTTP")` and include `<Luna/HTTP/HTTP.hpp>`. Initialize Runtime, register `HTTP::module_http()` and call `init_modules()`. Check each result. HTTP registers Network as a dependency.

Resolve the service using the application's DNS policy. `Network::getaddrinfo` is synchronous. Run it where blocking is acceptable. Select one IPv4 or IPv6 address and set its destination port. Put this socket address in `ClientEndpoint::address`. Set `hostname` to the original ASCII DNS name or unbracketed IP literal, without scheme, path or port. A client performs no DNS lookup while submitting or polling.

### Set client limits

Call `HTTP::new_client(endpoint, options)` and check the returned `R<Ref<HTTP::IClient>>`. The client copies both descriptors. Success creates a plain HTTP client. A connection to the service is established as requests progress. Use the HTTPS factory for encrypted connections.

| `ClientOptions` field | Initial default | Meaning |
| --- | ---: | --- |
| `max_connections` | 4 | Concurrent connections to this endpoint |
| `max_pending_requests` | 256 | Accepted exchanges through delivery of their terminal notification |
| `max_status_line_size` | 8 KiB | Bytes in one response status line |
| `max_header_section_size` | 64 KiB | Bytes per header or trailer section |
| `max_header_count` | 100 | Field lines per section |
| `max_buffered_body_size` | 16 MiB | Decoded body bytes retained for one buffered response |
| `streaming_buffer_size` | 64 KiB | Unread decoded bytes held for one active stream |
| `connect_timeout_ms` | 10,000 | TCP setup and any transport handshake |
| `idle_connection_timeout_ms` | 60,000 | Retention of an unused pooled connection |
| `max_socket_events_per_poll` | 256 | Socket readiness events processed in one iteration |

### Submit and reuse connections

Prepare a request and optional `RequestOptions`. Call `client->submit(move(request), options)`. On success, keep the returned `Ref<IExchange>` if you need to cancel work, correlate events or defer consumption. The client retains the work. A full queue returns `E_OUT_OF_RESOURCE` without creating an exchange. Keep polling and release completed results before submitting more work.

Requests start in queue order as slots become available. Responses can finish in another order. A fully consumed, self-delimited HTTP/1.1 response can leave a reusable connection. A server close request, HTTP/1.0 response, closure-delimited response or failed exchange retires the connection. The client never automatically replays a request. Decide whether retry is safe at the application layer.

### Replace or stop the client

For a different service, address or security policy, create another client. Drain or cancel old exchanges as appropriate. To finish gracefully, consume pending responses and terminal events first. `close()` stops the client immediately and is idempotent. Release event references, exchanges, clients and any other SDK resources before `Luna::close()`.

## Example

The following helper submits a buffered GET to an initialized client and waits for its result. Give it a dedicated client because it consumes that client's events. A shared event loop should dispatch each event by exchange identity.

```cpp
R<HTTP::ClientResponse> fetch(HTTP::IClient* client)
{
    HTTP::ClientRequest request;
    request.target = "/health";
    auto submitted = client->submit(move(request));
    if(!submitted.valid()) return submitted.errcode();
    HTTP::ClientEvent event;
    for(;;)
    {
        auto count = client->poll({&event, 1}, U32_MAX);
        if(!count.valid()) return count.errcode();
        if(count.get()) return event.exchange->take_response();
    }
}
```

Check both the SDK result and the returned HTTP status code. A completed 503 response may carry a useful error body.

A service offers a live feed and short queries. Use one client with at least two connection slots. Submit the feed in streaming mode and a query in buffered mode. While the feed occupies its connection, the query can finish on another connection. A client limited to one connection queues the query until the feed ends or is cancelled.

Run `dotnet run --project LunaBuild.csproj -- run --target HTTPClientTest` for a loopback example covering both receive modes, connection reuse, cancellation, deadlines and fragmented responses.
