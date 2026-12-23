The HTTPS client sends HTTP/1.1 requests over authenticated [[TLS Connections]]. It returns the same `HTTP::IClient` used for plain HTTP. Applications can keep their request, event and response handling when they switch to a secure endpoint.

## Concepts

A secure client binds one original service identity, one resolved destination and one immutable client TLS context. The connection pool belongs to that client. Each new TCP connection performs its own TLS handshake. Reusing a healthy established connection can avoid another handshake.

| Input | Used for |
| --- | --- |
| `ClientEndpoint::hostname` | HTTP authority, expected server identity and SNI for DNS names |
| `ClientEndpoint::address` | TCP destination address and port |
| `TLS::IContext` | Trust anchors, optional revocation lists, protocol settings and optional client identity |
| `HTTP::ClientOptions` | Connection pool, wait budgets, framing and buffering limits |

## Programming guide

### Initialize and choose trust

Install the backend as described in [[TLS]]. Declare dependencies on Runtime, HTTP, TLS and HTTPS. Include `<Luna/HTTPS/HTTPS.hpp>`. Initialize Runtime, register `HTTPS::module_https()`, then initialize the modules. HTTPS registers HTTP, TLS and TLSNetwork as dependencies. Check each result before importing resources.

Import the trusted issuers from application-controlled storage. Prepare `TLS::ContextDesc` with `Role::client` and the required `trust.trusted_ca`. Add CRLs when policy requires them. For a device identity, follow [[Mutual TLS for HTTPS]]. Use an empty ALPN list or offer only `http/1.1`. Create the context as described in [[TLS Contexts]].

### Create the client

Resolve the destination in the application. Fill `HTTP::ClientEndpoint` with the chosen IP address and port, retaining the original configured hostname. Pass a DNS name or an unbracketed IP literal without a scheme, port or path. TLS checks DNS names against DNS subject alternative names. An IP literal needs an exact IP subject alternative name and does not appear in SNI.

Call `HTTPS::new_client(endpoint, context, options)` with a non-null `TLS::IContext*` in the client role. The returned client retains its context. The choice of factory enables encryption on any port. Using the plain HTTP factory on port 443 still selects plain HTTP.

### Submit and poll

Use [[HTTP Client Messages]] and [[Polling HTTP Clients]] to submit and advance requests. Each fresh connection must finish TCP setup, TLS authentication and protocol selection before sending any HTTP request bytes. The connection timeout covers both TCP and TLS. A selected protocol other than `http/1.1` fails the connection. An absent ALPN selection permits HTTP/1.1.

Use [[Buffered HTTP Responses]] for complete messages or [[Streaming HTTP Responses]] to consume incrementally. A peer certificate failure produces an exchange error. A completed HTTP 401 or 403 is an application response. Do not downgrade to a plaintext connection after a handshake failure.

### Finish and rotate credentials

A response whose length depends on closure requires a valid TLS `close_notify`. A bare TCP EOF fails that response with `TLS::E_TRUNCATED`. A clean alert cannot supply missing fixed-length bytes or trailers. If a self-delimited message was already complete, a later connection failure retires that connection without invalidating the message. See [HTTP over TLS closure](https://www.rfc-editor.org/rfc/rfc9112.html#section-9.8).

Create a replacement client for a changed identity, trust policy or destination. End existing sessions when the old policy must stop applying. Drain or cancel the old requests, close the client, and release exchanges, contexts and credentials before `Luna::close()`.

## Example

The application resolves `orders.example.com` to `192.0.2.8` and selects port 8443. TCP connects to that address. TLS verifies `orders.example.com` and sends the name in SNI. HTTP generates `Host: orders.example.com:8443`. A request for `/orders` contains no DNS result in its target.

Run `dotnet run --project LunaBuild.csproj -- run --target HTTPSTest` to exercise both HTTPS roles on loopback. After the build finishes, run `python Tests/HTTPSTest/Interop.py <path-to-HTTPSTest>` with the executable path printed by LunaBuild. The script uses Python's OpenSSL-backed sockets and the repository's disposable test certificates. It checks both roles, including closure-delimited responses and truncated connections.
