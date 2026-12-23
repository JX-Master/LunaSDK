`TLSNetwork::get_wait_events` translates a TLS retry condition into an interest for the existing Network poller. It lets a single application thread manage many [[TLS over TCP]] sessions without a dedicated TLS poller.

## Concepts

A readiness event names a **socket**. The application remembers the **operation** to resume. A TLS write may need to read a peer message and a TLS read may need to write a protocol response. An application must keep these two pieces of state separate.

| `TLS::WaitFor` | `Network::SocketEventFlag` | Application action |
| --- | --- | --- |
| `read` | `readable` | Resume the pending operation when input can progress |
| `write` | `writable` | Resume the pending operation when output can progress |
| `none` | `none` | Choose interests from the application's next work |

This conversion runs no I/O and changes no registration. In particular, `none` does not imply that an idle connection should stop listening for requests.

## Programming guide

### Register and start

Initialize the modules and establish TCP as described in [[TLS over TCP]]. Register the original socket with `ISocketPoller::add` once. Reuse the token if the socket was already registered for TCP connection establishment. Store the token, pending operation, buffers and deadline with the session. The application owns this state.

After binding, call `handshake()` immediately. A client may need to send its first handshake record before the peer has anything to send back.

### Decide whether to wait

1. On `E_NOT_READY`, record which operation yielded and call `TLSNetwork::get_wait_events(connection)`. Apply the resulting direction with `modify(token, interests)`. Keep blocked write arguments stable.
2. On readiness, retry the saved operation. On `error` or `hang_up`, consult the socket status and TLS operation result. A hang-up alone cannot establish whether the peer sent a TLS closure alert.
3. On progress, account for the actual plaintext count and choose the next operation. Keep read interest while accepting new requests. Drop write interest when there is no work requiring a writable socket.
4. Before sleeping, check `get_available_bytes()` for sessions ready to consume plaintext. Drain available bytes or schedule another local turn when the work quota is reached. Resume locally when application buffer space becomes available.
5. Bound `poll` by the earliest application deadline. Recheck timers and application work on every return, including a zero-event return after a timeout or `wake()`. See [[Socket Polling]] for thread ownership.

### Finish or cancel

Run the same retry logic for `shutdown()` on a healthy session. On completion, cancellation, fatal error or deadline expiry, stop retrying. Release the TLS connection, remove its registration, close the socket and retire the session data. Release shared resources after the last session.

## Example

The following helper advances a handshake after TCP connection establishment. Call it once immediately after binding, then on each readiness event while the handshake is pending. It leaves the registration dormant on completion. The caller then chooses the next application operation and its interests.

```cpp
RV advance_handshake(TLS::IConnection* connection, Network::ISocketPoller* poller,
    Network::socket_poll_token_t token)
{
    RV result = connection->handshake();
    if(failed(result) && result.errcode() != E_NOT_READY) return result;
    RV updated = poller->modify(token, TLSNetwork::get_wait_events(connection));
    if(failed(updated)) return updated;
    return result;
}
```

One possible sequence for a client receiving a response is shown below. The handshake can require more or fewer waits.

| Step | Observation | Next action |
| --- | --- | --- |
| 1 | TCP reports `connected` | Bind and attempt `handshake()` |
| 2 | Handshake returns `E_NOT_READY` and requests input | Monitor `readable` and retry the handshake |
| 3 | Handshake succeeds | Attempt the queued request immediately |
| 4 | Send returns `E_NOT_READY` and requests output | Monitor `writable` and retry the same send |
| 5 | All request bytes have been accepted | Remove write interest and read the response |
| 6 | Receive returns 1 KiB and another 2 KiB are already decrypted | Continue receiving locally, even if the socket has become idle |
| 7 | The protocol has received its complete response and needs no reuse | Drive TLS shutdown and tear down the pair |
