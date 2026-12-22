The planned streaming mode delivers decoded HTTP response content incrementally. A download, snapshot import or long-lived feed can exceed the size of the in-memory buffer. The application controls consumption and decides when to commit the result.

## Concepts

Each active stream has a bounded ring buffer. An HTTP chunk can span many fills. A single read can contain part of an application message or data from several messages. HTTP removes chunk framing. Application parsers retain their own state across reads.

| Query | Meaning |
| --- | --- |
| `get_response_head()` | Borrow the final response head when available. |
| `get_received_body_size()` | Cumulative decoded body bytes, including bytes already consumed. |
| `get_available_bytes()` | Unread body bytes currently in the streaming ring. |

When the ring fills, the client stops pulling additional body bytes. Space becomes available when the application reads. HTTP then resumes local decoding and checks any available transport plaintext before waiting for another socket event.

## Programming guide

### Open a stream

Create an [[HTTP Client]] or [[HTTPS Client]]. Set `ClientOptions::streaming_buffer_size` before creation. The initial default is 64 KiB. Set `RequestOptions::receive_mode` to `ReceiveMode::streaming` and select a total decoded byte limit with `max_body_size`. This mode has no complete-body allocation. Set a meaningful total limit for a bounded resource even if the ring is small.

For an indefinite feed, set `timeout_ms` to `U32_MAX` if appropriate. Choose `receive_idle_timeout_ms` to match the peer's expected silence or heartbeat interval. The total timer includes application pauses. The idle clock excludes time during which the full ring prevents reception.

Submit the buffered request and follow [[Polling HTTP Clients]]. On `headers_received`, check the final HTTP status and content type before processing the data. A response with no content can proceed directly from this event to `completed`.

### Consume available data

On `body_available`, call `exchange->receive(buffer, capacity, &received)` with a valid destination, positive capacity and a byte-count output. This call consumes only data already decoded by HTTP. It performs no network I/O.

| Result | Consumer action |
| --- | --- |
| Success with a positive count | Process that prefix. Repeat while the destination can accept more. |
| `E_NOT_READY` | The ring is empty and the message is still in progress. Resume polling. |
| Success with zero bytes | The verified message has ended and all content has been drained. |
| Failure or cancellation | Stop consumption and discard incomplete application output. |

Notifications are coalesced when the ring becomes readable. If the destination fills, keep the exchange and resume reading it directly when space returns. Do not wait for another `body_available` event while unread bytes remain. A read frees capacity. The next owner poll continues the transfer. Keep polling other exchanges during a pause.

### Finish or abandon the stream

Treat bytes delivered before completion as provisional. A malformed final chunk, forbidden trailer, interrupted transport or size violation can still fail the exchange. Only `completed` confirms both valid framing and a drained ring. Take the response once to retrieve its head and trailers. The result's body blob is empty.

Use `cancel()` when abandoning a download. Release any temporary storage and exchange references after handling the terminal event. Close the client when its other work finishes.

## Example

A server sends one 100 MiB HTTP chunk. A client with a 64 KiB ring reads in 8 KiB pieces and writes to a temporary file. When storage is busy, it stops draining the ring and services other exchanges. Once storage is ready it reads any remaining bytes and polls again. Rename the file into place only after `completed`. An early disconnect leaves a partial file to discard.
