The planned HTTPS server runs the existing [[HTTP Server]] over TLS. Each accepted socket completes authentication before the HTTP parser or application handler receives data. The listener, poll loop and buffered request handler retain their existing roles.

> [!info] Design draft
> This page describes the planned HTTPS factory. The current plain HTTP listener does not perform TLS negotiation.

## Concepts

`HTTPS::new_server` creates an `HTTP::IServer` for one listener and one server TLS context. It supports two handler forms.

| Handler | When to use it |
| --- | --- |
| `HTTP::RequestHandler` | An existing handler needs the verified HTTP request only. |
| `HTTPS::RequestHandler` | The handler also needs `HTTPS::RequestContext` to inspect a client certificate. See [[Mutual TLS for HTTPS]]. |

The listener, accepted sockets and HTTP handler run on the thread calling `poll`. The transport binds each accepted socket through [[TLS over TCP]]. Connections still negotiating TLS count toward the server connection limit.

## Programming guide

### Prepare a secure listener

Install the TLS dependency and initialize Runtime. Declare dependencies on Runtime, HTTP, TLS and HTTPS, include `<Luna/HTTPS/HTTPS.hpp>` and register `HTTPS::module_https()` before calling `init_modules()`. Check registration and initialization.

Import a leaf-first server chain and its matching private key. Set `TLS::ContextDesc::role` to `TLS::Role::server` and fill both identity fields. Advertise only `http/1.1` through ALPN or leave the list empty. Configure client verification if required. Validate the resulting [[TLS Contexts|TLS context]] before opening the listener.

Select a `Network::SocketAddress` and an `HTTP::ServerOptions` configuration. Call `HTTPS::new_server(address, context, move(handler), options)` and check the result. A missing context or a client-role context fails creation. Use `get_local_address` to discover the assigned port when binding to port zero.

### Serve requests

Run `server->poll(timeout_ms)` repeatedly. One call returns the number of requests dispatched. Handshake progress alone can produce zero. The owner enforces a finite handshake deadline from accept, initially 10 seconds. Its wait takes that deadline into account even when the caller allows an indefinite wait.

A connection must authenticate and negotiate `http/1.1` or leave ALPN unselected. A failed handshake closes only the affected connection. The server sends no HTTP response before TLS succeeds. The listener remains available to other clients.

After setup, the existing HTTP rules for request limits, `100 Continue`, ordered pipelining, synchronous handlers and response framing apply. Keep handlers short and avoid reentering the server. A handler error produces an HTTP 500 response inside the secure session. An application can return an explicit denial response instead.

### Shut down or replace credentials

A healthy connection ending after its last response flushes pending output and sends a TLS closure alert. `IServer::close()` is immediate and idempotent. It abandons pending handshakes and output. To let a different thread request shutdown, enqueue an application command and call `wake()`. The owner checks the command queue after polling and closes the server.

The server retains its original context. To change credentials, prepare a replacement context, retire the old listener and create the replacement server. Release server and credential references before Runtime teardown.

## Example

A device opens a TCP connection but never sends its TLS handshake. A second device completes negotiation and submits a health check. The poll loop can dispatch the second device's request while the first connection waits. When its handshake deadline expires, the first connection is released without invoking the HTTP handler.
