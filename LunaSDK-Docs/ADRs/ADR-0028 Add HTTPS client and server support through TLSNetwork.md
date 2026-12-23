## Status
Approved.

## Last updated
2026/12/22

## Background
ADR-0026 established reusable TLS contexts, independent TLS sessions and the TLSNetwork binding to connected TCP sockets. ADR-0027 gives the HTTP client and server a shared transport interface. Applications need authenticated HTTPS in both roles, including device credentials for mutual TLS (mTLS). Existing plain HTTP and MCP consumers should retain their current build dependencies.

TLS changes when HTTP can progress. A write can need input, a read can need output, and decrypted data may remain available after the TCP receive queue empties. A TCP hang-up alone cannot establish whether a response delimited by TLS closure is complete.

## Decision

### Module and entry points
Add `LunaSDK.HTTPS` with direct dependencies on Runtime, HTTP, TLS and TLSNetwork. Use `<Luna/HTTPS/HTTPS.hpp>` and `Luna::HTTPS::module_https()`. Module registration declares the HTTP, TLS and TLSNetwork dependencies. Network remains reachable through HTTP and TLSNetwork. Keep the HTTP protocol, polling, connection pool, message buffers and exchange events in HTTP. Keep Mbed TLS and credential parsing behind TLS.

| Factory | Result |
| --- | --- |
| `HTTPS::new_client(endpoint, context, options = {})` | `R<Ref<HTTP::IClient>>` for one `HTTP::ClientEndpoint` and one client `TLS::IContext*`, using `HTTP::ClientOptions` |
| `HTTPS::new_server(address, context, handler, options = {})` | `R<Ref<HTTP::IServer>>` for a `Network::SocketAddress`, server `TLS::IContext*`, moved handler and `HTTP::ServerOptions` |
| Server handler overloads | Accept the original `HTTP::RequestHandler` or a certificate-aware `HTTPS::RequestHandler` returning `R<HTTP::Response>` from `const HTTP::Request&` and `const HTTPS::RequestContext&` |

Validate a non-null context with the correct `get_role()` before creating a client or opening a listener. The client or server retains the context for its lifetime. Select the transport explicitly at construction, independently of port numbers and request fields. Fail closed on setup, authentication or protocol selection errors. Never retry over plaintext.

### Authority and authentication
The client supplies the original `ClientEndpoint::hostname` as `TLS::ConnectionDesc::hostname`. Connect to the resolved address and use 443 as the default port when forming the HTTP authority. Keep the original name across DNS resolution. TLS handles DNS subject alternative name verification and SNI. An IP literal must match an IP subject alternative name and is omitted from SNI. Only the HTTP authority brackets an IPv6 literal. Follow [RFC 9525 Section 6](https://www.rfc-editor.org/rfc/rfc9525.html#section-6) and [RFC 6066 Section 3](https://www.rfc-editor.org/rfc/rfc6066.html#section-3).

Use the TLS context's explicit trust anchors, optional CRLs and local identity. Servers supply a certificate chain and matching private key. A client identity is presented when requested. Servers enabling `require_client_certificate` require successful verification against configured client CAs before HTTP dispatch. Issuer coverage, CRL refresh and credential rotation remain application decisions.

Configure ALPN for `http/1.1` or leave the list empty. After a successful handshake, allow an absent selection or an exact `http/1.1` selection. Reject any other negotiated protocol before sending a request or parsing application bytes. This adapter has no HTTP/2 or HTTP/3 implementation. See [RFC 7301 Section 3.2](https://www.rfc-editor.org/rfc/rfc7301.html#section-3.2).

### Transport binding
Use the extension in `HTTP/Transport.hpp` to supply one `HTTP::ITransport` per connected socket. Create its session via `TLSNetwork::new_connection(context, socket, desc)` after TCP connect completion or accept. The server leaves the hostname null. The session retains the TCP socket through TLSNetwork. HTTP owns the registration and final socket close.

| Stage | Required behavior |
| --- | --- |
| Setup | Start `handshake()` immediately. No HTTP bytes enter the codec until authentication and ALPN checks succeed. |
| Transfer | Delegate `send` and `receive` to `TLS::IConnection`. Return plaintext counts. Keep ciphertext handling in TLSNetwork. |
| Wait | Delegate `get_wait_events` to `TLSNetwork::get_wait_events`. HTTP retries the saved operation on the requested readiness. Preserve the exact buffer, contents and length for blocked writes. |
| Buffered plaintext | Delegate `get_available_bytes` to the TLS session. Process available bytes within HTTP work quotas and downstream capacity before another socket wait. |
| Finish | Drive `shutdown()` through retryable waits to send the local close alert. Release the TLS session before removing the TCP registration and closing its socket. |

Use one poller token throughout each socket lifetime. An HTTP client reuses its TCP connect registration. HTTP updates interests when the pending operation changes. A full streaming ring can defer body reads. When space returns, the next poll checks local HTTP and TLS data before waiting for new readiness. No HTTPS worker, event queue, independent poller or second socket registration is needed.

Client connection establishment includes the handshake in `connect_timeout_ms` and the request total deadline. Count accepted sessions awaiting authentication against `ServerOptions::max_connections`. Enforce a finite server handshake deadline starting at accept. Use 10 seconds as the initial server budget. A stalled session cannot extend that deadline by sending a byte at a time. Keep shutdown work bounded. A timeout or failed handshake closes only the affected connection. A TLS failure before HTTP dispatch cannot produce a plaintext HTTP error response.

### Request identity
`HTTPS::RequestContext::peer_certificate` is a borrowed `TLS::ICertificate*`. In the certificate-aware server path, use the transport paired with the accepted connection to obtain an owned `get_peer_certificate()` snapshot after authentication. Cache one snapshot per connection and pass a borrowed pointer for each synchronous handler invocation. Keep this association local to the connection, including pipelined requests. Do not index identity by source address, HTTP fields or the server's most recent handshake.

Allow a null pointer when the peer supplied no certificate and policy permits this. A missing required certificate, verification failure or unexpected snapshot error fails the connection before dispatch. If the application needs the certificate after the call, retain a strong reference or copy the needed DER bytes. Keep application authorization per request. A handler can reject an authenticated but unregistered device with a normal HTTP 403 response. Leave `HTTP::Request` unchanged.

### Completion, shutdown and reuse
Determine completion from the HTTP message boundary and the TLS result under [RFC 9112 Section 9.8](https://www.rfc-editor.org/rfc/rfc9112.html#section-9.8).

| Condition | Outcome |
| --- | --- |
| A bodyless, fixed-length or chunked message is already fully framed | Keep that result if a later transport failure occurs. Discard the failed connection. Streaming still requires the consumer to drain the decoded bytes. |
| Fixed-length bytes, chunk syntax or trailers are missing | Fail the exchange even if the peer sent `close_notify`. |
| Response length depends on closure | Complete only on a verified TLS close alert. A bare TCP EOF yields `TLS::E_TRUNCATED`. Never pool this connection. |
| Fatal error, owner cancellation or forced close | Abandon pending protocol work and release resources in ownership order. Do not replay application requests. |

Reuse a healthy connection only within the client that created it. Keep one origin and one immutable TLS context per client. A new credential or trust policy requires a replacement owner. Retire existing connections explicitly when their identity or trust is no longer valid. Serialize access to shared TLS resources as required by TLS. HTTP keep-alive reuses a live session. Opening another TCP connection requires another handshake.

## Impact
Applications can reuse the same HTTP handlers, exchange objects and buffered or streaming consumers for HTTPS. Plain HTTP clients, servers and MCP retain their existing dependency boundary. HTTPS depends on the HTTP transport extension, so the two modules must agree on ownership, retry semantics and server dispatch. Each secure connection consumes TLS state and handshake resources in addition to HTTP buffers. A cached client certificate adds memory on the identity-aware server path.

## Alternatives considered
- Linking TLSNetwork directly into HTTP would extend the dependency to every plain HTTP consumer.
- Duplicating the HTTP client and server inside HTTPS would create independent implementations of framing, backpressure and deadlines.
- Inferring encryption from a port or accepting fallback to plaintext would make the security policy ambiguous.
- Exposing a raw TLS connection in every HTTP request would couple application handlers to transport I/O and allow them to consume bytes owned by the HTTP codec.

## Remarks
Run the HTTP protocol suite through both transports. Exercise ordinary TLS and mTLS on IPv4 and IPv6, DNS and IP identities, negotiated and absent ALPN, rejection of other protocols, handshake deadlines, wrong roles, missing or revoked credentials, simultaneous clients with distinct identities and persistent reuse. Force opposite-direction waits, short writes, ring backpressure with buffered plaintext, clean closure and truncation. Verify that a failed peer leaves other clients and the listener operational. Include an independent HTTPS peer in both roles and the intended deployment's certificate encoding.

## Version history
* **2026/12/22** Approved a separate HTTPS adapter for the HTTP client and server, including mutual authentication and peer identity delivery.
* **2026/12/22** Implemented the HTTPS module. Added HTTPSTest and independent OpenSSL interoperability coverage for both roles.
