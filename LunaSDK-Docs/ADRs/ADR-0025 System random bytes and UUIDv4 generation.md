## Status
Approved.

## Last updated
2026/12/20

## Background
Runtime uses a process-wide Mersenne Twister seeded from the tick counter for ordinary random numbers. The former `random_guid()` drew two integers from that sequence. It could repeat across processes initialized with the same seed and did not set UUID version or variant bits. Persistent identities and request identifiers need a system source of randomness and a standard UUID layout.

Runtime already stores a `Guid` as two numeric halves and provides canonical text conversion. Existing identifiers and serialized data must keep their meaning.

## Decision
Expose two fallible, thread-safe Runtime functions. Callers need no generator object, seed, separate module or additional shutdown step.

- `RV secure_random_bytes(void* buffer, usize size)` in `Random.hpp` fills the complete byte range from the operating system. Zero bytes succeed even with a null pointer. A null pointer with nonzero size returns `E_BAD_ARGUMENTS`. A failed system request returns `E_BAD_PLATFORM_CALL`. The caller must discard the whole range on failure because a prefix may have been written.
- `R<Guid> new_uuid_v4()` in `Guid.hpp` obtains 128 random bits through `secure_random_bytes`, sets the version to 4 and the RFC variant to binary `10`, and returns the resulting identifier. It propagates failure without returning a substitute value.

Use the existing Runtime platform boundary. No backend may fall back to a clock, a seedable generator or a partial result.

| Platform | System source | Completion rule |
| --- | --- | --- |
| Windows | [BCryptGenRandom](https://learn.microsoft.com/en-us/windows/win32/api/bcrypt/nf-bcrypt-bcryptgenrandom) with the system-preferred provider | Bound each call to its `ULONG` count and check its status. |
| macOS and iOS | [SecRandomCopyBytes](https://developer.apple.com/documentation/security/secrandomcopybytes(_:_:_:)) with `kSecRandomDefault` | Check the return status. |
| Linux and Android | [getrandom](https://man7.org/linux/man-pages/man2/getrandom.2.html) with flags zero | Retry interruptions and advance over short reads. Treat zero progress as failure. |

Use the numeric layout of `Guid` for the fixed fields. Bits 15 through 12 of `high` hold the version and bits 63 through 62 of `low` hold the variant, counting from the least significant bit of each half. This preserves 122 random bits and matches [RFC 9562 section 5.4](https://www.rfc-editor.org/rfc/rfc9562.html#section-5.4) when encoded through `encode_guid`. Native object memory has no portable wire order.

Remove both the global `random_guid()` and `IRandom::gen_guid()`. Use `new_uuid_v4()` for all new random GUIDs, including in code that previously combined two pseudo-random integers. Keep the seedable numeric methods of `IRandom` for reproducible sequences. Do not change the meaning or accepted versions of stored GUIDs.

## Impact
Removing a virtual method changes the ABI of `IRandom`. Assign a new interface GUID and rebuild consumers and implementations. Generate an identifier before publishing an object or modifying a draft. Propagate errors where the caller can recover. Preserve existing collision checks and exclusive file creation. An application that requires uniqueness must enforce it in its own namespace.

Windows links Bcrypt and Apple platforms link Security. The functions are synchronous. The operating system may wait for its random source to initialize. Each UUID requires a system request, independent of the ordinary Runtime generator and its mutex.

## Alternatives considered
- Keeping a return type of `Guid` would hide system errors or force all consumers to terminate. A zero GUID already carries application-specific meanings.
- Setting UUID bits on the old generator would leave the tick-based seed and shared sequence unchanged.
- Separate platform UUID generators would still leave callers needing a portable byte source. A single formatter also keeps the GUID field mapping consistent across platforms.

## Version history
* **2026/12/20** Approved system random bytes, UUIDv4 generation and removal of both legacy GUID generators.
