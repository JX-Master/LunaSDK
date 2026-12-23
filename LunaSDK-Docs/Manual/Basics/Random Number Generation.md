LunaSDK provides two methods of generating random numbers: use the platform's secure random number generation interface, or use built-in Mersenne Twister random number generator.

## Platform's secure random number generation
Use `Luna::secure_random_bytes` when the application needs a more secure and unpredictable random number. This function invokes the underlying OS's random number generation method, which satisfy CTR_DRBG requirements of NIST SP800-90 standards. `Luna::secure_random_bytes` fills the user-provided memory with random bytes, so can be used to generate any kind of numbers with proper post-conversion.

## Pseudo-random number generator
`IRandom` interface provides another pseudo-random number generator. This interface uses Mersenne Twister (MT19937) algorithm to generate user-controlled pseudo-random number. This method is implemented totally in LunaSDK and does not require calling system APIs, so it has better performance than `Luna::secure_random_bytes`. It also allows the user to set the original seed for their pseudo-random number generator by calling `IRandom::set_seed`, this can be useful for achieving deterministic random behavior in some games. There is also a global `IRandom` instance, which can be used to generate random number by calling `random_xxx` functions, the seed of this generator is set when initializing LunaSDK, using `get_ticks` as the seed.
## UUID generation
`Luna::new_uuid_v4` generates a random identifier for a new object or operation. The returned UUID (or GUID) conforms to UUID version 4 as described in [section 5.4 of RFC 9562](https://www.rfc-editor.org/rfc/rfc9562.html#section-5.4):
```
xxxxxxxx-xxxx-4xxx-yxxx-xxxxxxxxxxxx
```
* `x` can be any hexadecimal number.
* `4` is the version number and must be 4.
* `y` can only be `8`, `9`, `a` or `b`.
This rule restricts that any valid UUID can not be all zeros. We suggest using `Luna::new_uuid_v4` when you need a new GUID instead of calling `random_u64` twice to compose one UUID.