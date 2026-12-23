The `TLS` module authenticates peers and protects application bytes on a reliable, ordered, bidirectional transport. It supports clients and servers, including mutual TLS (mTLS). Applications control when to run the protocol and how to move encrypted bytes.

> [!info] Transport integration
> TLS works independently of Network. For a connected Network TCP socket, use the TLSNetwork adapter. For other transports, supply [[TLS Transport Callbacks]].

## Concepts

A **resource** holds parsed certificates, a private key or revocation lists. A **context** combines those resources with one authentication policy. A **connection** runs one handshake and exchanges application data. A **transport** carries the encrypted records for that connection.

| If you need to… | Start with |
| --- | --- |
| Present an identity or verify a peer | [[TLS Certificates and Revocation Lists]] |
| Load a password-protected key | [[TLS Private Keys]] |
| Configure a client, server or mTLS endpoint | [[TLS Contexts]] |
| Bind a connected Network socket | [[TLS over TCP]] |
| Retry operations with SocketPoller | [[Polling TLS Connections]] |
| Supply a byte transport | [[TLS Transport Callbacks]] |
| Drive a handshake, transfer data or close a session | [[TLS Connections]] |

## Programming guide

### Set up the module

Run `setup.bat` on Windows or `setup.sh` on macOS to install the pinned Mbed TLS release with TF-PSA-Crypto. LunaBuild builds both from the local sources. Add `DependsOn("Runtime", "TLS")` to your target. Include `<Luna/TLS/TLS.hpp>` for contexts and connections and `<Luna/TLS/IO.hpp>` for the Mbed TLS callback types.

For Network sockets, follow [[TLS over TCP]] to use the adapter without including Mbed TLS headers. For other ordered transports, prepare callbacks for each connection. The callbacks determine whether a TLS call can block. The application owns scheduling, deadlines, cancellation and transport teardown.

### Initialize and connect

1. Initialize Runtime with `Luna::init()`. Register `Luna::TLS::module_tls()` and any other modules with `Luna::add_modules`, then call `Luna::init_modules()`. Check each result before continuing.
2. Import the local identity, if required, and the trusted issuers for the remote endpoint. Finish importing before releasing or clearing the input buffers.
3. Build an `IContext`. Reuse it for endpoints with the same role, identity and trust policy.
4. Create one `IConnection` per transport. A client supplies the expected server identity for each connection.
5. Drive `handshake()` to success before exchanging application bytes. The module supports TLS 1.2 and prefers TLS 1.3. Every connection performs a full handshake. Session resumption, early data and renegotiation are disabled.

### Release resources

Stop opening connections before shutdown. Complete or abandon each connection as described in [[TLS Connections]]. Release the connections and their transports, then release remaining contexts and imported resources. Stop all users of these objects before `Luna::close()`. Runtime manages module teardown as described in [[Modules]].

## Example

A device opens two connections to a service with the same client certificate. It imports the certificate chain, private key and server CA bundle once, creates one client context and gives each connection its own transport. Closing either connection leaves the other session and the reusable context intact.

See `Tests/TLSTest/Source/Main.cpp` for a complete client and server using two in-memory queues. Run `dotnet run --project LunaBuild.csproj -- run --target TLSTest` from the repository root. To check mTLS against OpenSSL, run `python Tests/TLSTest/Interop.py <path-to-TLSTest>` with the executable from that build and a Python installation supporting TLS 1.3.
