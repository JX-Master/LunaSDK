## Status
Approved.

## Last updated
2026/12/22

## Background
ADR-0008 established non-blocking sockets and ADR-0009 introduced level-triggered socket polling. ADR-0010 built an HTTP/1.x origin server on these facilities. MCP uses its synchronous request handler and bounded, buffered messages. Applications also need to initiate requests, receive small replies in memory and process large or long-lived responses at the consumer's pace.

The current server parses requests from a retained input buffer. Its chunked path scans the entire body and then copies the decoded bytes into a `Blob`. Repeating the scan on fragmented input costs work and requires the complete encoded message to fit in memory. The server also assumes that readable means receive and writable means send. A secure transport can require the opposite direction.

## Decision

### Scope and compatibility
Implement the HTTP/1.1 client in `LunaSDK.HTTP` using Runtime and Network. Retain `HTTP.hpp` as the aggregate header. Separate message types, server, client and transport extension declarations into `Message.hpp`, `Server.hpp`, `Client.hpp` and `Transport.hpp`. Keep the existing `Request`, `Response`, `RequestHandler`, `ServerOptions`, `new_server` and `IServer` source contracts. Preserve server-side request buffering, ordered pipelining, `100 Continue`, resource limits, work quotas and the existing MCP integration.

Share field validation, framing, incremental body decoding and connection I/O. Keep request and response start lines, framing selection and serialization direction-specific. HTTP retains its own socket poller. The optional secure adapter is specified in ADR-0028. Neither HTTP nor Network acquires a TLS dependency.

### Client scope and message ownership
`new_client(const ClientEndpoint& endpoint, const ClientOptions& options = {})` returns `R<Ref<IClient>>`. Each client copies one service name, resolved socket address including port, and connection policy. Its transport supplies the scheme and default port. The application resolves names, chooses addresses and creates a replacement client when the endpoint changes. No DNS lookup runs in `submit` or `poll`. No hidden worker, scheduler or application event queue is introduced.

| Type | Contract |
| --- | --- |
| `ClientEndpoint` | `String hostname` holds the original ASCII DNS name or unbracketed IP literal. `Network::SocketAddress address` holds the IPv4 or IPv6 destination and nonzero port. |
| `ClientRequest` | `Name method` defaults to `GET`. `String target` defaults to `/`. `Vector<Header> headers` and `Blob body` describe application fields and buffered content. |
| `ResponseHead` | `HTTPVersion version`, `u16 status_code`, `String reason_phrase` and ordered `Vector<Header> headers` describe the final response. |
| `ClientResponse` | `ResponseHead head`, `Vector<Header> trailers` and `Blob body`. Streaming leaves the blob empty. |
| `RequestOptions` | `ReceiveMode receive_mode` defaults to `buffered`. `streaming` selects a bounded pull buffer. Total and receive-idle timeouts are independent. `u64 max_body_size` limits decoded bytes across the whole response. |

Transmit origin-form targets with the supplied path and query intact. Reject malformed methods, request targets and field lines. Generate `Host` from the original authority, bracketing IPv6 and including a non-default port. Own `Content-Length`, `Transfer-Encoding` and `Connection`. Reject caller overrides of these fields and `Host` to avoid ambiguity. Use the known request body length. Preserve the field ordering, duplicate lines, ASCII lowercase received names, method case and raw content rules of ADR-0010. See [RFC 9110 Section 7.2](https://www.rfc-editor.org/rfc/rfc9110.html#section-7.2).

### Client and exchange lifecycle
`IClient` owns a bounded pending queue, one poller and a pool of connections to its endpoint. Allow concurrent work across connections and one active exchange per connection. Assign waiting requests in submission order to eligible connections. Client completion order can differ. Reuse a connection only after a complete, self-delimited, persistent exchange with no pending writes, errors or unexpected residual bytes. Retire HTTP/1.0, close-delimited and `Connection: close` connections. Never automatically replay a request after a transport failure. The application owns retry and idempotency decisions under [RFC 9110 Section 9.2.2](https://www.rfc-editor.org/rfc/rfc9110.html#section-9.2.2).

| Operation | Contract |
| --- | --- |
| `IClient::submit(ClientRequest&&, const RequestOptions& = {})` | Validate and enqueue. Return `R<Ref<IExchange>>`. A rejected submission creates no exchange or later event. |
| `IClient::poll(Span<ClientEvent>, u32 timeout_ms = 0)` | Return `R<usize>` counting events written into a nonempty span. Bound work and retain undelivered notifications. A poller or client-wide failure fails the call. |
| `void IClient::wake()` | Interrupt a wait. Only this operation is thread-safe. Wakeups can coalesce and carry no command. |
| `bool IClient::is_closed()` and `void close()` | Query or immediately stop the client. Close is idempotent. Cancel live exchanges, discard undelivered events and release transports. Retained exchange handles still expose terminal state. |
| `ExchangeState IExchange::get_status()` and `ResultCode get_error()` | Report progress and the cached failure. Use `cancelled` to distinguish cancellation from failure. |
| `const ResponseHead* get_response_head()` | Borrow the final head once available. The pointer expires on successful result transfer or exchange destruction. |
| `u64 get_received_body_size()` and `usize get_available_bytes()` | Report cumulative decoded bytes and currently readable streaming bytes, respectively. |
| `RV receive(void*, usize, usize*)` | Consume decoded streaming bytes already held by the exchange. Perform no socket I/O. |
| `take_response()` | Move the completed `ClientResponse` once via `R<ClientResponse>`. Pending work returns `E_NOT_READY`, failure returns the cached error, cancellation or a second take returns `E_BAD_CALLING_TIME`. |
| `RV cancel()` | Remove queued work or discard the active connection. Finish as `cancelled`. A terminal exchange cannot be cancelled again. |

The owner thread performs all client and exchange operations except `wake`. `ExchangeState` can progress through `queued`, `connecting`, `handshaking`, `sending`, `receiving_headers` and `receiving_body`. Skip inapplicable phases. The terminal states are `completed`, `cancelled` and `error`. A valid 4xx or 5xx response can complete successfully. Transport, protocol, timeout and size failures affect only their exchange.

Each `ClientEvent` contains a `ClientEventType type` and `Ref<IExchange> exchange`. The client retains accepted work independently of application handles. Deliver one terminal event with the corresponding name per accepted request while the client remains open. A small output span must never lose a terminal event. Bound retained work by counting queued, active and terminal exchanges awaiting notification against `max_pending_requests`. Return `E_OUT_OF_RESOURCE` when all slots are occupied. Returned events and application-held handles have independent lifetimes.

### Response framing and delivery
Use [RFC 9110 Section 15.2](https://www.rfc-editor.org/rfc/rfc9110.html#section-15.2) and [RFC 9112 Section 6.3](https://www.rfc-editor.org/rfc/rfc9112.html#section-6.3) to determine the final response boundary. Accept HTTP/1.1 and basic HTTP/1.0 replies. Process informational responses before the final head, with bounded work. Reject `101` and unsupported upgrades. HEAD responses, 204 and 304 end at the final header terminator. Metadata lengths on HEAD or 304 do not allocate a body. For ordinary responses, support a sole chunked transfer coding, a consistent Content-Length or a body delimited by orderly closure. A request without framing has no content.

Reject ambiguous framing, conflicting lengths, integer overflow, unsupported transfer codings, malformed lines and forbidden trailers. Apply size and count limits while scanning. Premature EOF during fixed-length or chunked input fails the exchange. Require the terminal chunk and complete trailer section. The transport defines what counts as orderly EOF.

Maintain incremental decoder state for content, chunk size, chunk data, chunk terminator, trailers and completion. Report consumed input and produced output separately. Preserve partial syntax across reads. Stop at the message boundary or when output capacity is exhausted. Retain any following pipelined server request. Accept a chunk larger than the streaming window by emitting prefixes as they arrive. Enforce the decoded byte limit independently of wire framing. Content decompression and application message parsing remain outside the decoder.

- **Buffered** accumulates a bounded blob and emits only a terminal event. Apply the smaller of `max_buffered_body_size` and the request limit. Reject oversized known lengths before allocating and check cumulative output for unknown lengths.
- **Streaming** emits `headers_received` for the final head, then coalescible `body_available` notifications on transitions from empty to readable. Use a bounded ring per active stream. Stop consuming new body input when full. Leave protocol progress required by an outstanding transport operation intact. Reading frees capacity and schedules local progress on the next poll. Deliver `completed` only after framing and trailers validate and the consumer drains the ring. An empty body can complete directly after the head. Suppress stale queued body notifications after drain, cancellation or failure.
- A streaming read with positive capacity returns the available prefix, `E_NOT_READY` while awaiting more data, or success with zero bytes at verified end. Report failures even after some bytes have been delivered. A consumer must treat partial results as provisional. Backpressure never grows the input buffer to hold the remainder of a chunk.

### Limits and time
Use the following initial defaults. Preserve independent limits on framing, retained data and per-iteration work.

| Options | Defaults |
| --- | --- |
| `ClientOptions` pool and queue | `max_connections` 4, `max_pending_requests` 256 |
| Status line and fields | `max_status_line_size` 8 KiB, `max_header_section_size` 64 KiB, `max_header_count` 100 per header or trailer section |
| Body storage | `max_buffered_body_size` 16 MiB, `streaming_buffer_size` 64 KiB |
| Connections and polling | `connect_timeout_ms` 10,000 including transport setup, `idle_connection_timeout_ms` 60,000, `max_socket_events_per_poll` 256 |
| `RequestOptions` | `timeout_ms` 30,000, `receive_idle_timeout_ms` 30,000, `max_body_size` `U64_MAX` |

Use monotonic deadlines. Total time starts at submission and includes queueing, setup and consumer pauses. Measure receive inactivity while waiting for the peer, excluding time blocked by a full consumer buffer. `U32_MAX` disables the corresponding request timer. Limit each socket wait to the earlier of the caller's wait budget and the nearest internal deadline. Return promptly for queued notifications or runnable local work. Recheck timers on wake and timeout. Bound each turn so busy streams cannot starve other connections.

### Shared transport boundary
`HTTP::TransportFactory` maps a connected `Network::ITCPSocket*` to `R<Ref<ITransport>>`. Provide transport-aware creation entry points in `HTTP/Transport.hpp` for adapters. They accept the factory and the client origin's default port or a server dispatch hook paired with the connection's transport. A server adapter can associate per-connection state with its handler without changing `Request`. The ordinary factories supply the TCP implementation. Never fall back to TCP on adapter failure.

`ITransport` provides `RV handshake()`, `RV send(const void*, usize, usize*)`, `RV receive(void*, usize, usize*)`, `usize get_available_bytes()`, `Network::SocketEventFlag get_wait_events()` and `RV shutdown()`. Transfer counts measure plaintext bytes. HTTP owns TCP connect or accept, the original socket, one registration, deadlines and final close. The plain adapter performs immediate handshake and shutdown, delegates non-blocking I/O, has no private plaintext buffer and maps waits to the attempted direction.

Track the pending operation separately from its retry interest. On `E_NOT_READY`, save and resume that operation, reserving a stable send buffer, offset and attempted length. A positive short send starts a new operation on the remaining suffix. Process locally buffered input and available plaintext before sleeping. Treat hang-up and error events as hints to inspect the operation result. Release the transport, unregister and close the socket in that order. Explicit owner close remains immediate.

Allow an early final response during request transmission where the transport permits reads. If the peer refuses the remaining content and signals closure, stop scheduling new request data and retire that connection. Never interleave a read with an outstanding TLS write that requires an exact retry. Bound the wait by the request deadline. See [RFC 9112 Section 9.5](https://www.rfc-editor.org/rfc/rfc9112.html#section-9.5).

## Impact
Existing server and MCP consumers keep their calling conventions. A shared decoder must retain server limits, request order and existing failure responses. A client for one service simplifies connection reuse and isolates trust policies. Applications accessing multiple services manage multiple clients. A stalled stream can occupy one pool slot until drained, cancelled or timed out. Streaming bounds retained body data but cannot undo bytes already delivered.

The first release excludes streaming uploads, streaming server handlers, client pipelining, CONNECT, HTTP/2, HTTP/3, proxies, automatic redirects, cookies, application authentication and automatic decompression.

## Alternatives considered
- An external client library would add a second networking and scheduling model alongside Network and the existing HTTP server.
- A blocking client or an internal worker would prescribe where applications run network work and DNS.
- Full buffering followed by sliced reads would retain the entire body and delay the first data until completion.
- Invoking user callbacks inside client polling would introduce reentrancy and complicate backpressure. Retained exchanges let consumers control their own read schedule.

## Remarks
First refactor the shared codec and run HTTPTest and MCPTest. Add buffered client loopback tests, then streaming and backpressure tests, then exercise the same cases through the transport interface. Cover fragmented lines, informational replies, early final responses, repeated fields, framing conflicts, short writes, pipelined requests, reuse, event overflow, cancellation, expiration and truncation. Verify bounded memory when one chunk exceeds the ring and another connection must progress.

## Version history
* **2026/12/22** Approved the HTTP client, buffered and streaming reception, and shared transport extension.
* **2026/12/22** Implemented the shared decoder, transport extension and client. Added HTTPClientTest for wire framing, delivery, deadlines and pool behavior.
