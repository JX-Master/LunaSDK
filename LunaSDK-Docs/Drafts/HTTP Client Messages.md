The planned client message types describe a buffered outgoing request and an incoming response whose head can be inspected before the body finishes. They reuse the header conventions of [[HTTP Messages]] and leave the existing server handler unchanged.

## Concepts

| Type | Contents |
| --- | --- |
| `HTTP::ClientRequest` | `Name method`, `String target`, `Vector<Header> headers` and `Blob body` |
| `HTTP::ResponseHead` | `HTTPVersion version`, `u16 status_code`, `String reason_phrase` and `Vector<Header> headers` |
| `HTTP::ClientResponse` | `ResponseHead head`, `Vector<Header> trailers` and `Blob body` |

The request target identifies a resource within the client's service. The endpoint supplies the authority. Request and response bodies hold bytes. The HTTP decoder removes transfer framing and leaves content encodings and media-type interpretation to the application.

## Programming guide

### Prepare a request

Initialize an [[HTTP Client]] or [[HTTPS Client]]. Start with `ClientRequest`, which defaults to `GET` and `/`. Preserve method case. Set `target` to an encoded path beginning with `/` and an optional query. Omit the scheme, authority and fragment. HTTP preserves percent escapes.

Append each application field as a separate `Header`. Prefer lowercase names and keep field values free of line breaks. The client generates `Host` and controls `Content-Length`, `Transfer-Encoding` and `Connection`. Supplying these fields yourself causes submission to fail. Store the complete outgoing content in `body`. Streaming reception does not change request upload behavior.

Move the request into `submit`. Check the result before waiting for events. Validation failures have no later completion event. Automatic redirects, cookies, decompression and application authentication are outside the initial client.

### Interpret a response

The parser consumes interim responses such as 100 and 103 before presenting the final head. Protocol switching with 101 is unsupported. Check `status_code` even on a completed exchange. A 404 response can contain valid application data. Use the numeric code for decisions. The reason phrase may be empty.

Received field names are lowercase ASCII identifiers. Field values preserve their bytes after surrounding framing whitespace is removed. Keep duplicate lines and their order. Apply field-specific rules when interpreting repeated values such as `Set-Cookie`. Trailers are a separate list available in the completed result.

| Response | Body boundary |
| --- | --- |
| HEAD response, 204 or 304 | The end of the header section, even if representation length metadata is present |
| Valid `Content-Length` on an ordinary response | Exactly the stated number of bytes |
| `Transfer-Encoding: chunked` | The last chunk and complete trailer section |
| Ordinary response with neither field | Orderly transport closure |

The decoder rejects conflicting or unsupported framing. An incomplete fixed-length or chunked response fails even when the transport closes cleanly. See [HTTP/1.1 message body length](https://www.rfc-editor.org/rfc/rfc9112.html#section-6.3).

### Keep or release the result

`get_response_head()` returns null before the final head arrives. Its borrowed result remains valid until a successful `take_response()` or exchange destruction. Copy needed fields before transferring the result. After completion, take the response once. [[Buffered HTTP Responses]] places content in the blob. [[Streaming HTTP Responses]] delivers it through `receive`. Release the exchange and eventually the client after consuming the result.

## Example

For `https://api.example.com:8443/orders?limit=20`, set the hostname to `api.example.com`, the resolved address's port to `8443` and the target to `/orders?limit=20`. The client generates `Host: api.example.com:8443`. For an IPv6 literal such as `::1` on the same port, the generated authority is `[::1]:8443`.
