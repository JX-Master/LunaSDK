The planned `HTTP::IClient::poll` advances queued requests and reports their progress on the calling thread. It lets applications integrate HTTP work into a frame loop or run a dedicated owner loop. It uses [[Socket Polling]] internally.

## Concepts

An exchange can pass through `queued`, `connecting`, `handshaking`, `sending`, `receiving_headers` and `receiving_body`. Connection reuse can skip setup phases. `get_status()` returns the current `ExchangeState`. An event records a change that occurred during processing. Several changes can occur in one poll.

Each `ClientEvent` holds a `ClientEventType type` and a strong `Ref<IExchange> exchange`. Use the exchange identity to correlate concurrent requests. The client reports selected changes, so there is no event for every intermediate state.

| Event | Action |
| --- | --- |
| `headers_received` | Inspect the final head of a streaming response. |
| `body_available` | Read available streaming content or retain the exchange for later. |
| `completed` | Call `take_response()` once and inspect the HTTP status. |
| `cancelled` | Discard partial application work. |
| `error` | Read `get_error()` and discard partial work. |

## Programming guide

### Run one iteration

Create an [[HTTP Client]] and submit requests. Pass a nonempty `Span<ClientEvent>` to `poll(events, timeout_ms)`. The default of zero makes a non-blocking pass. A finite timeout limits the wait in milliseconds. `U32_MAX` permits waiting until work, a deadline or a wakeup occurs.

Check the returned `R<usize>` before reading the first reported number of entries. A client-wide or poller failure is returned directly. One request failing produces an `error` event so the others can continue. Zero events is normal. A small event array leaves excess notifications for later polls. Continue polling even if a previous iteration returned a full array.

Buffered requests generate one terminal notification. Streaming can add a head and several coalesced body notifications. Terminal notifications are delivered once while the client remains open. An event array retains references until its entries are cleared, overwritten or destroyed. Copy the exchange reference before reusing a slot if work must continue later.

### Set deadlines

| Clock | Start and effect |
| --- | --- |
| `RequestOptions::timeout_ms` | Defaults to 30 seconds from submission. Includes queueing, handshake and application pauses. |
| `ClientOptions::connect_timeout_ms` | Defaults to 10 seconds for establishing a connection, including TLS when used. |
| `RequestOptions::receive_idle_timeout_ms` | Defaults to 30 seconds of waiting for incoming response data. Pauses while a full streaming buffer prevents reception. |
| `ClientOptions::idle_connection_timeout_ms` | Defaults to 60 seconds of inactivity for a reusable connection. Expiry retires that connection. |

Set either request timer to `U32_MAX` to disable it independently. Expiry of an active request deadline produces `error` with `E_TIMEOUT`. The poll wait budget never extends an internal deadline. The owner must keep calling `poll` to observe deadlines and make progress.

### Cancel or wake

Call `exchange->cancel()` on the owner thread. Queued work is removed. An active exchange loses its connection so unread bytes cannot affect a later request. Cancellation is terminal and cannot reverse work already accepted by the remote application. A terminal exchange cannot be cancelled again.

Only `client->wake()` is thread-safe. From another thread, publish commands to an application-owned synchronized queue, then call `wake()`. On every poll return, check that queue even if there are no HTTP events. The owner performs any submissions, cancellation, reads and shutdown. Multiple wakeups may coalesce.

### Shut down

Stop submitting new requests. Poll until required results or cancellation events have arrived. `close()` immediately marks any remaining work cancelled, discards undelivered events and closes connections. Retained handles still report their final states. `is_closed()` reports whether the owner has stopped. Release outstanding handles before Runtime shutdown.

## Example

A GUI thread asks a worker to cancel a download. It enqueues the application request ID and wakes the worker. The worker's poll returns zero, so the worker checks the command queue, finds the exchange and calls `cancel()`. A later poll reports `cancelled`. The GUI never calls the exchange directly.
