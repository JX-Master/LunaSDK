The `TLSNetwork` module connects [[TLS]] to a non-blocking `Network::ITCPSocket`. It supplies transport callbacks and converts TLS waits into socket interests. The application keeps its TCP socket and event loop.

## Concepts

The **socket** establishes TCP, supplies the handle monitored by [[Socket Polling]] and owns the transport lifetime. The **TLS connection** performs the handshake and exchanges application bytes. The **adapter** binds these objects using two functions in `<Luna/TLSNetwork/TLSNetwork.hpp>`.

| Function | Result |
| --- | --- |
| `TLSNetwork::new_connection(context, socket, desc)` | A regular `TLS::IConnection` bound to a connected TCP socket |
| `TLSNetwork::get_wait_events(connection)` | A `Network::SocketEventFlag` describing the last TLS retry condition |

## Programming guide

### Initialize the modules

Declare `DependsOn("Runtime", "Network", "TLS", "TLSNetwork")` in the consuming LunaBuild target. The adapter header includes the public TLS and socket poller interfaces. Applications using the adapter need no Mbed TLS callback declarations.

Registering TLSNetwork also registers its Network and TLS dependencies. Initialize them before creating resources, then prepare a client or server context as described in [[TLS Contexts]].

```cpp
#include <Luna/Runtime/Runtime.hpp>
#include <Luna/TLSNetwork/TLSNetwork.hpp>

using namespace Luna;

void initialize()
{
    lupanic_if_failed(Luna::init());
    lupanic_if_failed(add_module(TLSNetwork::module_tls_network()));
    lupanic_if_failed(init_modules());
}
```

### Establish TCP first

| Role | Socket to pass to the adapter |
| --- | --- |
| Client | Call `connect` on a new TCP socket. If `get_status()` is `connecting`, monitor write readiness. Recheck the status on readiness, error or hang-up. Bind only after it reports `connected`. |
| Server | Keep the listening socket separate. Call `accept` on a readable listener and bind each connected socket it returns to its own TLS session. |

TCP setup is covered in [[Sockets]]. A successful `connect` call can mean that the attempt has only started. Obtain the socket's `get_error()` on failure before releasing it.

### Bind and exchange data

Set the client's expected service name in `TLS::ConnectionDesc::hostname`. Leave it null on the server. The following calls use a client socket that completed `connect` and a server socket returned by `accept`.

```cpp
auto client = TLSNetwork::new_connection(client_context, connected_socket, {"service.test"});
auto server = TLSNetwork::new_connection(server_context, accepted_socket, {});
```

Check the returned result before using each connection. Binding queries TCP status and performs no handshake or registration. A pending TCP connect returns `E_NOT_READY`. In that case, wait for TCP connection completion before trying to bind again. A failed connect returns the socket's cached error. A listening, unconnected, peer-closed or locally closed socket returns `Network::E_NOT_CONNECTED`.

On failure, the caller still owns the socket and its registration. On success the callback owner keeps a strong socket reference. The application must keep the native handle open.

Call `handshake()` on the returned connection. Follow [[Polling TLS Connections]] for retries. After binding, route every application read and write through [[TLS Connections]]. Raw socket reads would consume records needed by TLS. Raw writes would corrupt the protected stream.

Each [[TLS Transport Callbacks|transport callback]] makes at most one TCP transfer. It passes on positive byte counts, including short transfers. `E_NOT_READY` and `E_INTERRUPTED` request a retry in the corresponding direction. A socket read returning zero bytes signals transport EOF. TLS reports `TLS::E_TRUNCATED` if the peer omitted its closure alert. For `E_IO_ERROR`, check the socket's `get_error()` for a cached TCP failure. A certificate failure can occur on an otherwise healthy TCP connection.

### Close in ownership order

1. Complete pending writes and drive TLS `shutdown()` if the session is healthy and the deadline permits.
2. Stop scheduling work for the connection and release it. On fatal failure or cancellation, abandon pending TLS work.
3. Remove the socket's poll registration before calling `close()`. Keep the registration's application data valid through dispatch of any outstanding events.
4. Release the socket and any remaining connection state. During application shutdown, release the poller, contexts and credentials before `Luna::close()`.

## Example

`Tests/TLSNetworkTest/Source/Main.cpp` shows a client and server sharing one poller on IPv4 and IPv6 loopback. It also pauses the reader until a TLS send blocks, then resumes both endpoints from socket events. Run `dotnet run --project LunaBuild.csproj -- run --target TLSNetworkTest` to exercise the complete sequence.
