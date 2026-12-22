Buffered reception is the planned default for the [[HTTP Client]]. It collects one complete response in memory and hands ownership of its bytes to the application. This mode suits small documents and bounded API replies.

## Concepts

`ReceiveMode::buffered` selects a `Blob` for the decoded response body. `ClientOptions::max_buffered_body_size` limits memory used for each buffered body. `RequestOptions::max_body_size` limits total decoded content for a single exchange. The smaller limit applies. Several concurrent requests can each approach that limit.

The HTTP status and the exchange status answer different questions. A completed response can report a missing resource or a server error. An exchange error means the client cannot supply a complete result.

## Programming guide

### Configure and submit

Initialize an HTTP or [[HTTPS Client]]. Set the client's buffered limit before creating it. The default is 16 MiB. Prepare the method, target, fields and any request body as described in [[HTTP Client Messages]]. Leave `RequestOptions::receive_mode` at `buffered`. The per-request byte limit defaults to `U64_MAX`. Lower it for endpoints expected to return a smaller document.

Submit the request and check for immediate failure. Retain the exchange for cancellation or progress queries. `get_received_body_size()` counts decoded bytes. Use [[Polling HTTP Clients]] to drive the transfer. This mode emits only a terminal event. `receive` is for streaming exchanges.

### Take the response

1. On `completed` call `exchange->take_response()` and check its `R<ClientResponse>` result. The call moves the head, trailers and complete blob to the caller.
2. Inspect `head.status_code` and the response fields before interpreting the body. Use `body.data()` with `body.size()`. A binary response can contain embedded zeros.
3. Treat an empty body as valid when the response permits it. A HEAD response may describe a large representation while returning zero body bytes.

An early take returns `E_NOT_READY`. After success, a second take returns `E_BAD_CALLING_TIME`. A failed exchange reports its failure code. A cancelled exchange has no response to take.

### Handle limits and release resources

A known body length over the limit is rejected before allocating that body. For chunked or closure-delimited content, the decoder checks cumulative output as it progresses. Exceeding the limit produces `E_DATA_TOO_BIG` and retires the connection. Decide in advance whether a large resource needs [[Streaming HTTP Responses]]. The client does not resubmit a failed request.

Release the exchange when done. The moved response remains usable independently. Release stored responses when no longer needed, close the client after the last request and release all SDK data before Runtime shutdown.

## Example

A configuration endpoint normally returns 8 KiB. Give its request a 64 KiB limit. A 12 KiB response with status 404 completes and supplies a readable error document. A 200 response declaring 1 MiB of content fails the size check. Neither case requires changing the limits of other requests.
