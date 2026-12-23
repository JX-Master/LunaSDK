The `TLS::IContext` interface groups the authentication settings shared by several [[TLS Connections]]. Create a context once for each local role, identity and trust policy. A connection supplies its own transport and expected server name.

## Concepts

`ContextDesc::role` selects `Role::client` or `Role::server`. Its `identity` field is an `IdentityDesc` containing the local certificate chain and private key. Its `trust` field is a `TrustDesc` containing trusted peer issuers and any applicable CRLs.

| Context setting | Ordinary client | Ordinary server | mTLS client | mTLS server |
| --- | --- | --- | --- | --- |
| `identity.certificate` and `identity.private_key` | Omit | Required | Required | Required |
| `trust.trusted_ca` | Server CAs | Omit | Server CAs | Client CAs |
| `trust.crl` | Optional | Omit | Optional | Optional |
| `require_client_certificate` | Leave false | False | Leave false | True |

A client always checks the server. A server requesting mutual authentication must require and verify a client certificate. A client configured with a local identity presents it when requested. A successful client handshake alone does not establish that the server required that identity or authorized the client.

## Programming guide

### Construct a context

1. Initialize [[TLS]] and include `<Luna/TLS/TLS.hpp>`. Import the necessary [[TLS Certificates and Revocation Lists]] and [[TLS Private Keys]].
2. Choose the role explicitly. Populate the descriptor according to the table. Set `trust.trusted_ca` from an application-approved source. The initial API uses explicit anchors and does not automatically load a system trust store.
3. Keep the default version range to allow TLS 1.2 and prefer TLS 1.3. Set `min_version` and `max_version` to the same `TLS::Version` to require one version. If using ALPN, set `alpn_protocols` to a span of null-terminated protocol identifiers in preference order. Each name must contain 1 to 255 bytes.
4. Call `TLS::new_context(desc)` and check the returned result. Missing trust anchors for a required check, a CRL without anchors and an incomplete identity produce `E_BAD_ARGUMENTS`. A key that does not match the leaf certificate produces `TLS::E_KEY_MISMATCH`.
5. Keep the resulting `Ref<IContext>` for reuse. `get_role()` reports its role. The context copies the ALPN names and retains its credentials. All descriptor pointers are borrowed for construction only.

### Use the context

For each transport, create a connection with the same context only if the remote endpoint is within its trust and credential scope. On the client, set `ConnectionDesc::hostname` to the intended service name before connection creation. Avoid offering a device credential to unrelated services.

The configuration remains fixed for its lifetime. Serialize calls on each connection. When several threads share a context or private key, serialize access to the shared backend resources unless the implementation explicitly guarantees concurrent use. Reference counting only manages lifetime.

### Replace and release

Create a replacement context for trust changes or credential rotation. Switch new connections to it and release the old application reference. Each live connection keeps its original context. End sessions that are no longer authorized. Release all remaining resources before shutting down [[TLS]].

## Example

An internal service has a public endpoint and a device endpoint. Give the device listener a dedicated context that requires a certificate issued by the device CA.

```cpp
using namespace Luna;

R<Ref<TLS::IContext>> new_device_server(TLS::ICertificate* chain,
    TLS::IPrivateKey* key, TLS::ICertificate* device_ca)
{
    TLS::ContextDesc desc;
    desc.role = TLS::Role::server;
    desc.identity = {chain, key};
    desc.trust.trusted_ca = device_ca;
    desc.require_client_certificate = true;
    return TLS::new_context(desc);
}
```
