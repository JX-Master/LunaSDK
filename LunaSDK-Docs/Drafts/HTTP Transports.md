The transport extension lets the [[HTTP Client]] and [[HTTP Server]] use a common HTTP/1.x codec over plain TCP or an authenticated byte stream. It is intended for transport adapters. Ordinary applications choose the HTTP or HTTPS factory.

## Concepts

HTTP owns the listener or outgoing TCP connection, one socket poll registration per connection, HTTP buffers and deadlines. A transport owns the protocol state required to move plaintext over a connected socket. The transport keeps the socket alive while bound. HTTP retains responsibility for closing it.

| `HTTP::ITransport` operation | Plain TCP | HTTPS |
| --- | --- | --- |
| `handshake()` | Succeeds immediately | Negotiates TLS and checks the selected application protocol |
| `send(buffer, size, out_sent_bytes)` | One socket send | Accepts a plaintext prefix through TLS |
| `receive(buffer, size, out_received_bytes)` | One socket receive | Delivers decrypted plaintext |
| `get_available_bytes()` | Zero | Already decrypted bytes available locally |
| `get_wait_events()` | Readable or writable for the blocked transfer | Direction required by the current TLS operation |
| `shutdown()` | Succeeds immediately | Sends the local TLS closure alert |

A pending operation records what to retry. The returned `Network::SocketEventFlag` records what to wait for. These values can differ. A secure write can require a read.

## Programming guide

### Create a binding

Initialize HTTP and the transport provider before creating the owner. Include `<Luna/HTTP/Transport.hpp>` when implementing the extension. Supply a `TransportFactory` taking one `Network::ITCPSocket*` and returning `R<Ref<HTTP::ITransport>>`. Retain any settings needed after the creator returns.

Call `HTTP::new_client_with_transport(endpoint, options, default_port, move(factory))`. The default port determines whether the authority needs a port suffix. For a listener, use `HTTP::new_server_with_transport(address, move(factory), move(handler), options)`. Its `TransportRequestHandler` receives the request and the corresponding `ITransport*`. Borrow that transport for connection metadata only. HTTP owns all I/O.

HTTP invokes the factory only after `connect` reaches `connected` or `accept` succeeds. Create a separate transport for each socket. An adapter must leave the existing registration and socket open. If binding fails, HTTP releases that connection. Use [[TLS over TCP]] for the secure binding.

### Advance operations

1. Start the handshake immediately. Advance the HTTP codec only after the transport is ready.
2. Pass application bytes through the transport. Account for actual positive counts. A short send leaves an unsent suffix.
3. On `E_NOT_READY`, preserve the operation and use `get_wait_events()` to modify the original token. Retry the saved operation when ready. A blocked send retains its exact address, contents and attempted length, even across per-poll work quotas.
4. Process locally buffered input and available plaintext while downstream capacity permits. If a work quota is exhausted, schedule another local turn. A full streaming ring delays additional body input until space returns.
5. Treat socket `hang_up` and `error` as hints. Use the transport operation result to distinguish orderly EOF from a failure. Determine message completion using the framing rules in [[HTTP Client Messages]].

The adapter never registers a second socket token, runs a separate poller or makes raw socket reads alongside TLS. See [[Polling TLS Connections]] for the TLS retry contract.

### Release in ownership order

Finish pending writes before normal shutdown. Drive `shutdown()` through its waits within the owner's deadline. Release the transport, remove the registration, then close the TCP socket. On fatal failure, cancellation or immediate owner close, abandon protocol work and perform the same resource cleanup. Retain shared factory state until all associated sessions are released.

## Example

A server has 20 KiB left to send and offers an 8 KiB prefix. TLS returns `E_NOT_READY` with readable interest. The next readable event resumes that same 8 KiB send. If the retry succeeds with 4 KiB accepted, 16 KiB remain. The next operation can choose a fresh prefix from that suffix.
