The [[TLS]] callback interface lets an application carry TLS records over its own ordered, reliable byte transport. The adapter in [[TLS over TCP]] supplies these callbacks for Network TCP sockets.

## Concepts

A connection sends and receives **plaintext** through `IConnection`. The transport callbacks move **ciphertext** and handshake records. TLS can make several callback calls while processing a single application operation. A callback byte count measures progress on the transport only.

`TLS::IOCallbacks` in `<Luna/TLS/IO.hpp>` preserves the [Mbed TLS callback signatures and return conventions](https://mbed-tls.readthedocs.io/projects/api/en/v4.1.0/api/file/ssl_8h/). Use the backend headers and configuration supplied with the TLS target.

| Field | Type | Purpose |
| --- | --- | --- |
| `userdata` | `void*` | Passed as the first argument to each callback |
| `send` | `mbedtls_ssl_send_t*` | Accept up to the requested number of bytes from a read-only buffer |
| `receive` | `mbedtls_ssl_recv_t*` | Fill up to the requested number of bytes |
| `receive_timeout` | `mbedtls_ssl_recv_timeout_t*` | Perform a blocking receive with the backend's timeout in milliseconds |
| `owner` | `ObjRef` | Optionally retain the object keeping the callback state alive |

## Programming guide

### Choose an I/O model

Initialize TLS and create a context as described in [[TLS Contexts]]. Supply `send` and one receive callback.

- For non-blocking I/O, give both `send` and `receive` non-blocking implementations and leave `receive_timeout` null.
- For a transport with blocking timed reads, supply `receive_timeout` and leave `receive` null. If both are supplied, Mbed TLS prioritizes the timed callback. A blocking callback holds the thread performing the TLS operation.

A timed read bounds that transport call according to the backend contract. The application owns the deadline for the entire handshake or request.

### Report progress

Use the callback buffer only during the call. Transfer at most the requested length and limit a positive return value to what fits in an `int`. Accepting a prefix is legal. A callback that enqueues data must own a copy before reporting it as accepted.

| Condition | Return from the native callback |
| --- | --- |
| One or more bytes transferred | The actual positive count |
| A non-blocking send cannot make progress | `MBEDTLS_ERR_SSL_WANT_WRITE` |
| A non-blocking receive has no bytes yet | `MBEDTLS_ERR_SSL_WANT_READ` |
| The transport read side has ended | Zero on a nonempty receive |
| A timed receive expires | `MBEDTLS_ERR_SSL_TIMEOUT` |
| Transport failure | `MBEDTLS_ERR_NET_RECV_FAILED`, `MBEDTLS_ERR_NET_SEND_FAILED` or `MBEDTLS_ERR_NET_CONN_RESET` from `<mbedtls/net_sockets.h>` |

TLS maps the three transport failures above to `E_IO_ERROR` and a timed receive expiry to `E_TIMEOUT`. Do not return Luna `ResultCode` values through these callbacks. Preserve any additional transport diagnostics in the callback state. Returning zero for an empty but open receive queue would report EOF.

### Attach and release callback state

Pass the descriptor to `TLS::new_connection(context, desc, io)`. The connection copies the descriptor. `userdata` is borrowed. If it points into a boxed object, assign that object to `owner` to retain it. Otherwise arrange for all referenced state to survive the connection. Retention alone does not stabilize pointers into a movable buffer.

Drive [[TLS Connections]] on the calling thread. Never reenter a connection from one of its callbacks. Complete or abandon the session and release the connection before destroying borrowed callback state. The transport owner closes the channel.

## Example

For an in-memory test, connect a client and a server with two bounded byte queues, one per direction. Each endpoint sends into one queue and receives from the other. A full queue makes its sender wait for space. An empty, open queue makes its reader wait for data. Advance the other endpoint to satisfy a wait. Close a queue without a TLS alert to test unexpected transport EOF.
