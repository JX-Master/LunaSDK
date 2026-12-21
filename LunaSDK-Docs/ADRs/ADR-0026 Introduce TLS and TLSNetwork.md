## Status
Approved.

## Last updated
2026/12/21

## Background
Applications need TLS clients and servers, including clients that present a device certificate for mutual TLS (mTLS). They already control how they read files, schedule work and move bytes. A certificate can outlive many connections. A device may also have permission to use a private key without ever receiving the key bytes.

Network supplies non-blocking TCP sockets and a level-triggered readiness poller. TLS may need to read while sending or write while receiving. Applications using Network need a common way to translate these waits. Applications with other reliable transports and in-memory tests must be able to use TLS independently.

## Decision

### Module boundaries
Adopt the same separation used by GUI, Window and GUIWindow. Keep the two underlying modules independent and provide the integration through a small set of functions.

| Module | Direct dependencies | Responsibility |
| --- | --- | --- |
| `TLS` | Runtime, Mbed TLS | Authentication resources, configuration, TLS sessions and transport callbacks |
| `Network` | Runtime | Existing sockets and readiness polling, unchanged |
| `TLSNetwork` | Runtime, TLS, Network | Bind an existing TCP socket and translate transport errors and readiness |

Applications own storage, DNS resolution, connection establishment, scheduling, deadlines, cancellation and shutdown. Keep HTTP unchanged. Neither new module creates a worker thread, poller or event queue.

### TLS backend
Use the [Mbed TLS 4.1 LTS line](https://github.com/Mbed-TLS/mbedtls/releases/tag/mbedtls-4.1.0) with its matching TF-PSA-Crypto sources. Pin a security-patched release and its SHA-256 digest in LunaSetup and build the dependencies with LunaBuild. Extend setup to extract the official `.tar.bz2` source archive into `SDKs`. The [4.1.2 release notes](https://github.com/Mbed-TLS/mbedtls/releases/tag/mbedtls-4.1.2) explain why GitHub snapshots lack required generated files and submodules. Keep normal builds offline.

Initialize the cryptographic backend before importing resources. Use the backend's secure entropy facilities and propagate initialization failures. Release backend state after the last resource and connection. Hide native contexts and key handles. Only the opt-in transport header exposes the backend callback contract.

### Credentials and ownership
Use three independently reference-counted resources. Import from memory, copy or parse everything needed before returning and publish only complete resources. Callers own their input buffers. Configuration is immutable after construction.

| Resource | Import and use |
| --- | --- |
| `ICertificate` | `new_certificate` accepts one X.509 DER certificate or a PEM sequence. Preserve order. Expose `get_num_certificates()` and a borrowed, read-only `get_der(index)`. Reject partial success from the [certificate parser](https://mbed-tls.readthedocs.io/projects/api/en/v4.1.0/api/file/x509__crt_8h/). |
| `IPrivateKey` | `new_private_key` imports a software key, including password-protected PKCS#8. Keep the object opaque. Consume the password during import, clear temporary secrets and expose no private key export, general signing or decryption API. |
| `ICertificateRevocationList` | `new_certificate_revocation_list` imports X.509 CRL data in PEM or DER. The application obtains and refreshes the lists. |

A future provider may create the same private key interface from a protected key reference. [PSA key wrapping](https://mbed-tls.readthedocs.io/projects/api/en/v4.1.1/api/file/pk_8h/) requires a PSA key and an appropriate provider. A native TPM or Secure Enclave handle alone does not meet that contract. Platform adapters, key generation, enrollment, system trust discovery and a general Crypto module remain separate work.

### Authentication
`new_context` borrows `ContextDesc` during construction. `IContext` retains strong references to the resources in `IdentityDesc` and `TrustDesc`. The local identity comprises a leaf-first certificate chain and its matching private key. A trust configuration contains explicit CA anchors and optional CRLs for verifying the peer. Keep these roles separate even when the same type represents both certificate lists.

Reject an incomplete identity and check the leaf/key pair before publishing the context. [Registering the pair with Mbed TLS](https://mbed-tls.readthedocs.io/projects/api/en/v4.1.0/api/file/ssl_8h/) leaves this check to the caller. Require a local identity for servers. Clients always verify the server against their anchors and the expected identity supplied per connection. A client identity enables certificate authentication when requested. Servers with `require_client_certificate` require trusted client CAs and a verified client certificate. Missing trust for a required check is a configuration error.

Reject a CRL configuration without trust anchors. Apply supplied CRLs during peer verification. The [X.509 verifier](https://mbed-tls.readthedocs.io/projects/api/en/v4.1.0/api/file/x509__crt_8h/) skips the revocation check for an issuer without a matching list. Applications requiring complete coverage must verify that every required issuer has a current list and refuse service if this check fails. TLS authentication leaves per-request authorization to the application.

Support TLS 1.2 and prefer TLS 1.3, following [RFC 9325](https://www.rfc-editor.org/rfc/rfc9325.html#section-3.1.1). Keep early data disabled. Support DNS server names for SNI and verify the configured service identity against the certificate under [RFC 9525](https://www.rfc-editor.org/rfc/rfc9525.html). Allow ALPN negotiation without embedding application protocols. Defer session resumption, DTLS and QUIC.

### Connections and transport
`IConnection` retains its `IContext` and owns one TLS session. `TLS/IO.hpp` exposes `IOCallbacks` with `userdata`, the native Mbed TLS send, receive and timed receive function types, and an optional Runtime `ObjRef owner`. Copy the descriptor and retain the owner until callbacks can no longer run. Custom transports control blocking behavior. Pass no timed receive callback for non-blocking I/O.

`handshake`, `send`, `receive` and `shutdown` return `E_NOT_READY` for a retryable transport wait. `get_wait_for()` distinguishes `read` from `write` independently of the operation. Preserve pending writes and follow the [backend retry contract](https://mbed-tls.readthedocs.io/projects/api/en/v4.1.0/api/file/ssl_8h/). Expose buffered plaintext through `get_available_bytes()`. Report fatal failures through the operation and `get_error()`. Distinguish authenticated peer closure from premature transport EOF. `shutdown()` sends the local [closure alert](https://www.rfc-editor.org/rfc/rfc8446.html#section-6.1). Transport closure remains with the caller.

Serialize access to each connection. Reuse of a configuration does not by itself guarantee concurrent backend access. Follow [backend threading constraints](https://mbed-tls.readthedocs.io/en/latest/kb/development/thread-safety-and-multi-threading/) for shared keys and contexts. Expose a peer certificate as an owned snapshot when requested after authentication. [Native peer pointers](https://mbed-tls.readthedocs.io/projects/api/en/v4.1.0/api/file/ssl_8h/) may expire on the next TLS call.

### TLSNetwork binding and ownership
Expose `TLSNetwork::new_connection(context, socket, desc)` in `<Luna/TLSNetwork/TLSNetwork.hpp>`. Accept a connected `Network::ITCPSocket` established by either `connect` or `accept`. Check `get_status()` before binding. The caller completes a pending TCP connection first.

Build `TLS::IOCallbacks` with non-blocking send and receive callbacks and a null timed receive callback. Retain the socket and any state referenced by `userdata` through the callback owner. Delegate to `TLS::new_connection` and return a `Ref<TLS::IConnection>`. Creation performs no handshake, poll registration or transport close.

The caller keeps the socket for registration, status checks and teardown. Only TLS may exchange bytes on the bound transport. Strong references prevent destruction but cannot prevent an explicit `close()`.

### TLSNetwork transfers and polling
Each callback attempts at most one socket transfer. Bound the request to a count representable by the callback's `int` result.

| Socket result | Callback result | Effect |
| --- | --- | --- |
| Positive progress, including a short transfer | Actual byte count | TLS accounts for ciphertext progress. |
| Receive would block | `MBEDTLS_ERR_SSL_WANT_READ` | Wait for readable readiness if TLS yields. |
| Send would block | `MBEDTLS_ERR_SSL_WANT_WRITE` | Wait for writable readiness if TLS yields. |
| Zero bytes on a nonempty receive | Zero | TLS distinguishes transport EOF from an authenticated close. |
| Fatal transfer error | Corresponding negative transport error | Preserve the underlying Network error for diagnosis. |

`TLSNetwork::get_wait_events(connection)` converts `TLS::WaitFor` to `Network::SocketEventFlag`. Map `read` to `readable`, `write` to `writable` and `none` to `none`. The function reads the retry condition of the last operation and leaves registration changes to the application.

Register the original socket once. Attempt the handshake immediately. On `E_NOT_READY`, save the operation, wait for the reported direction and retry. Preserve the same bytes, address and length across a blocked write. Consume available plaintext before sleeping. Recompute interests after progress to avoid spinning on an idle writable socket.

For graceful shutdown, finish pending writes and drive `shutdown()` through any waits. Release the TLS connection, unregister before closing the socket and release remaining references. On fatal failure or cancellation, abandon TLS operations and perform the same transport cleanup without waiting for an alert.

## Impact
Credential replacement creates a new context for future connections. Existing connections retain the original configuration until released. Applications decide when to retire them. Custom callback authors depend on the pinned Mbed TLS ABI. Ordinary consumers can use TLSNetwork without including backend headers.

Network-only consumers acquire no TLS dependency. Each adapted session uses the original TCP socket, one TLS connection and, when polled, one registration. Validate the design in three stages.

1. Build TLS and Network independently. Use paired in-memory transports to cover short transfers, both wait directions, buffered plaintext, closure and truncation, credential rotation, mismatched keys, wrong passwords, hostname failures and missing or revoked client identities.
2. Test TLSNetwork on IPv4 and IPv6 loopback. Cover both client and accepted sockets, premature binding, interest changes, transport errors, cancellation, object lifetimes and close order.
3. Verify encrypted P-256 PKCS#8 credentials against an independent mTLS peer on Windows and macOS. Include the actual credential encoding used by the deployment.

## Alternatives considered
- Adding TLS to Network would impose a cryptographic dependency on every socket consumer. Making TLS depend on Network would exclude the independent transport use case.
- A second socket interface or TLS poller would duplicate ownership and obscure which handle the reactor monitors.
- Native TLS stacks would require distinct transport and credential integrations. [Apple's networking guidance](https://developer.apple.com/documentation/technotes/tn3151-choosing-the-right-networking-api) explains the limitations for BSD sockets.
- OpenSSL supports custom BIOs. Mbed TLS provides the required callback signatures directly and fits the SDK's C source dependency model.
- A general cryptography or PKI API would expand the public contract before any independent consumer needs those operations.

## Version history
* **2026/12/20** Approved TLS and TLSNetwork together, covering credentials, transport callbacks and integration with the existing socket poller.
* **2026/12/21** Implemented TLS with Mbed TLS 4.1.2 and the bundled TF-PSA-Crypto sources. LunaSetup verifies the official archive and uses SharpZipLib to decompress bzip2. Added in-memory tests and interoperability checks against OpenSSL.
* **2026/12/21** Implemented TLSNetwork using the socket itself as the callback owner. Validated both TLS versions on IPv4 and IPv6 loopback with the existing SocketPoller, including blocked writes, certificate rejection, cancellation and transport closure on Windows x64.
