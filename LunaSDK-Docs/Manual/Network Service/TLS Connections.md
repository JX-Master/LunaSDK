The `TLS::IConnection` interface covers one authenticated handshake and the exchange of application bytes over the chosen transport. Each call advances the session on the calling thread. Applications can drive non-blocking transports from an existing event loop.

## Concepts

`get_status()` reports the lifetime of the session. `get_wait_for()` describes the transport condition needed to retry the last incomplete operation. A connection can remain `connected` while a write is waiting for input.

| `ConnectionState` | Meaning |
| --- | --- |
| `handshaking` | Negotiation or peer verification is in progress |
| `connected` | The application can exchange plaintext |
| `closing` | The peer ended its TLS stream or a local shutdown is pending |
| `closed` | Local TLS shutdown completed |
| `error` | A fatal failure ended the session. Inspect `get_error()` |

`WaitFor::read` and `WaitFor::write` refer to the transport. `WaitFor::none` means the last operation left no transport wait. It says nothing about the application's next work item.

## Programming guide

### Create a connection

Initialize [[TLS]] and choose a context from [[TLS Contexts]]. On servers, leave `ConnectionDesc::hostname` null. On clients, set it to the intended server identity without a scheme, port or brackets.

- For a DNS service, supply the original ASCII DNS name even when connecting to a resolved address. TLS uses it for server name indication (SNI) and checks the DNS subject alternative name (SAN). A matching Common Name alone is insufficient.
- For a literal IPv4 or IPv6 address, TLS requires an exact IP SAN and omits SNI. See [RFC 9525](https://www.rfc-editor.org/rfc/rfc9525.html) and [RFC 6066](https://www.rfc-editor.org/rfc/rfc6066.html#section-3).

Use `TLS::new_connection(context, desc, io)` with [[TLS Transport Callbacks]] or `TLSNetwork::new_connection(context, socket, desc)` for [[TLS over TCP]]. The connection retains its context. `get_context()` identifies it. Give the session one owner at a time.

### Handshake and authenticate

Call `handshake()` immediately. On `E_NOT_READY`, follow the retry rules below. On `TLS::E_CERTIFICATE_VERIFY_FAILED`, discard the session and correct the identity or trust configuration. After success, `get_version()` reports the negotiated TLS version. `get_alpn_protocol()` returns a borrowed protocol name or null if no protocol was negotiated. Check that the result meets the application's requirements before sending data.

Call `get_peer_certificate()` after verification for an owned snapshot. It returns `E_NOT_FOUND` if the peer supplied no certificate. Use the leaf DER for certificate identification as described in [[TLS Certificates and Revocation Lists]]. Check application authorization independently. A TLS handshake alone cannot establish whether an account or device is still enabled.

### Transfer plaintext

Pass a buffer, its size and a non-null `usize*` byte-count output to `send` or `receive`. On success, advance by the reported plaintext count. A short successful send leaves the caller responsible for the remaining suffix. The protocol above TLS determines message boundaries.

- On `E_NOT_READY`, save the operation and query `get_wait_for()` before another operation overwrites the wait direction. Retry the same operation once the condition is satisfied. The direction can change on each retry.
- For a blocked send, preserve the same buffer address, length and contents. Avoid moving or appending to storage that could reallocate. Advance only after a positive successful transfer. See the [Mbed TLS write contract](https://mbed-tls.readthedocs.io/projects/api/en/v4.1.0/api/file/ssl_8h/).
- `get_available_bytes()` reports already decrypted application bytes. Drain them while the application can accept data. A zero count does not rule out new transport input.
- A successful nonempty receive with zero bytes indicates the peer's authenticated TLS closure. An underlying EOF without `close_notify` returns `TLS::E_TRUNCATED`. Treat an incomplete application message as incomplete even after a clean TLS close.

A fatal operation error ends the session. Record the error without credentials or payload data. Release the failed connection and use a new transport for any subsequent attempt.

### Shut down

Finish pending writes and any expected response. Call `shutdown()` and retry through `E_NOT_READY` until the local alert has been sent or the application deadline expires. A successful shutdown does not acknowledge delivery or processing by the remote application. Release the connection and clean up the underlying transport separately. Destruction alone cannot drive a pending close handshake.

## Example

Suppose a call to send 800 bytes succeeds with a count of 500. Start a new send for the last 300 bytes. If it returns `E_NOT_READY` and `get_wait_for()` returns `read`, wait for input. Retry the 300-byte send with exactly the same arguments. The TLS engine can consume a protocol message internally while completing that write.
