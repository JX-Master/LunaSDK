The planned HTTPS adapter supports mutual TLS (mTLS) for services that require callers to present certificates. It lets a server authenticate the presenting client during the handshake and authorize that identity for each HTTP request.

## Concepts

The two endpoints select trust independently. The client trusts issuers for the service name. The server trusts issuers for the client population. A CA sent by the remote endpoint cannot establish local trust by itself.

| TLS setting | Client | Server |
| --- | --- | --- |
| `role` | `Role::client` | `Role::server` |
| `identity.certificate` and `identity.private_key` | Client chain and matching device key | Server chain and matching service key |
| `trust.trusted_ca` | Trusted server issuers | Trusted client issuers |
| `trust.crl` | Applicable server revocation lists | Applicable client revocation lists |
| `require_client_certificate` | Leave false | Set true |

`HTTPS::RequestContext::peer_certificate` is a borrowed `TLS::ICertificate*` for the peer on the current connection. A server can reuse the same authenticated connection for multiple requests. The application decides whether each request is still authorized.

## Programming guide

### Configure both endpoints

Initialize the HTTPS module using [[HTTPS Client]] or [[HTTPS Server]]. Import the local certificate chain, software key, trust anchors and applicable revocation lists. Check every import and context creation. See [[TLS Private Keys]], [[TLS Certificates and Revocation Lists]] and [[TLS Contexts]].

Create the secure client and listener with their respective contexts. The client offers its identity when the server requests one. To require mTLS, enforce client verification on the server. A configured client identity alone cannot guarantee that the remote service requires it.

### Inspect the client identity

Use the `HTTPS::new_server` overload accepting `HTTPS::RequestHandler`. The handler receives `const HTTP::Request&` and `const HTTPS::RequestContext&` and returns `R<HTTP::Response>`. The adapter obtains an owned certificate snapshot after successful authentication and caches it for this connection. It passes a borrowed pointer during each handler call.

1. Check `peer_certificate`. A null pointer is possible when the server permits clients without a certificate. In required mode a missing or unverified identity stops the handshake before dispatch.
2. Read the leaf with `get_der(0)`. If the identity must outlive the call, retain a strong certificate reference or copy the necessary bytes. Do not retain the borrowed request context.
3. Map the verified identity to the application's registration records. Check the account, device, resource and requested action each time. Do not infer identity from a source address or caller-supplied HTTP header.
4. Return a normal HTTP denial such as 403 if an authenticated client lacks permission. An unexpected failure to retrieve the required certificate prevents dispatch.

### Replace trust and release resources

Maintain CRL freshness and issuer coverage in the application. A list for one issuer provides no coverage for another. Create a replacement TLS context for policy changes. Retire old sessions explicitly when their credentials must stop being honored. Serialize access to shared contexts or keys as required by TLS.

Finish or cancel outstanding exchanges, close the client or listener, then release retained snapshots, contexts and credentials before shutting down Runtime.

## Example

Two devices connect from the same network address. Each connection has its own verified leaf certificate. The first device is registered for the requested store and the second belongs to another store. The handler can authorize the first request and return 403 for the second. If a device is disabled during a persistent connection, the next request can be denied using the updated registration record.
