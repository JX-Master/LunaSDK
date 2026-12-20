## Designed functionality

`Luna::new_uuid_v4()` generates a random identifier for a new object or operation. It returns a regular `Guid`, so existing comparison, storage and text conversion code continues to work. The function uses [[System Random Bytes]] and reports a failure if that source is unavailable.

## Concepts

### UUID layout and representation

A version 4 UUID contains 122 random bits, a four-bit version and a two-bit variant. In canonical text the first character of the third group is `4` and the first character of the fourth group is `8`, `9`, `a` or `b`. The fixed fields ensure a generated UUID cannot be all zeroes.

`Guid::high` and `Guid::low` are numeric halves. Use `encode_guid` and `decode_guid` to exchange text across machines. Copying the native memory representation can change byte order between platforms. The general decoder accepts older identifiers as well.

### Identity and lifetime

Generate one identifier when creating the logical object. Store the result with that object and reuse it when loading the object again. For an operation that may be retried, persist the identifier before the first attempt and use the same value for every retry. Check for collisions when inserting into a registry with a uniqueness requirement.

## Programming guide

1. Initialize Runtime with `Luna::init()` and include `<Luna/Runtime/Guid.hpp>`. Generation needs no seed, module registration or shared generator handle.
2. Replace both `random_guid()` and `IRandom::gen_guid()` with `new_uuid_v4()`. Rebuild consumers of `IRandom` and remove the old method from custom implementations. The result of `new_uuid_v4()` is `R<Guid>`. Check it before accessing `get()` or use `lulet` inside a `lutry` block. Propagate `E_BAD_PLATFORM_CALL` before committing a change if generation fails.
3. To produce a C string, allocate `GUID_STRING_LENGTH + 1` characters. The encoder writes exactly 36 lowercase characters with hyphens. Supply the trailing zero separately.
4. Generation is thread-safe. Finish calls before shutting down Runtime with `Luna::close()`. The resulting value requires no cleanup.

## Example

```cpp
#include <Luna/Runtime/Guid.hpp>

Luna::RV make_identifier(Luna::c8 (&text)[Luna::GUID_STRING_LENGTH + 1])
{
    auto id = Luna::new_uuid_v4();
    if(Luna::failed(id)) return id.errcode();
    text[Luna::GUID_STRING_LENGTH] = 0;
    return Luna::encode_guid(id.get(), text, Luna::GUID_STRING_LENGTH);
}
```
