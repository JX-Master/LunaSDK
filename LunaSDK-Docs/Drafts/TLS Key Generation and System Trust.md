The TLS module provides device-side ECDSA P-256 key generation with encrypted PKCS#8 export, PKCS#10 Certificate Signing Request (CSR) generation, X.509 certificate metadata inspection, certificate/key pair verification, and loading of operating-system root trust anchors.

These features allow applications to manage mutual TLS client identities and verify public HTTPS servers directly in memory without shelling out to external tools.

## Concepts

- `GeneratedKeyPair`: holds the newly generated opaque `IPrivateKey`, its password-encrypted PKCS#8 PEM bytes (`-----BEGIN ENCRYPTED PRIVATE KEY-----`), and the SHA-256 digest of its DER-encoded SubjectPublicKeyInfo.
- `CsrDesc`: describes the PKCS#10 CSR subject fields (currently `common_name`).
- `CertificateInfo`: snapshot of a single certificate inside an `ICertificate` chain, including UTC Unix epoch validity bounds (`valid_from`, `valid_until`), unsigned serial bytes, certificate DER SHA-256 fingerprint, SubjectPublicKeyInfo DER SHA-256 fingerprint, subject and issuer Common Names, and CA flag.
- System root certificates: an immutable `ICertificate` chain populated from the host operating system's trusted root store (Windows `ROOT` store, macOS trust anchors, or Linux CA bundle files). Pass it to `TrustDesc::trusted_ca` when creating a TLS client context for public HTTPS servers.

## Programming Guide

1. **Initialize TLS**: register and initialize `module_tls()` before calling any credential generation, inspection, or system trust function.
2. **Generate a key pair**: call `generate_ec_p256_key_pair(password)` with a non-empty passphrase (for example, random bytes stored in an OS credential manager). Persist `encrypted_pkcs8_pem` to protected storage and clear sensitive passphrase buffers when no longer needed. `IPrivateKey` remains opaque and cannot be exported later.
3. **Create a CSR**: call `create_certificate_signing_request(key_pair.private_key.get(), desc)` with the requested subject Common Name. Send or export the returned PEM string along with the hex-encoded `public_key_sha256` fingerprint for out-of-band verification.
4. **Verify and inspect an issued certificate**: import the signed certificate with `new_certificate(...)`, verify that it belongs to the stored key via `verify_key_pair(cert.get(), key.get())`, and inspect validity dates, serial, and fingerprints via `get_certificate_info(cert.get())`.
5. **Trust public HTTPS servers**: call `new_system_root_certificates()` and assign the returned object to `ContextDesc::trust.trusted_ca`. On Windows and macOS, the store is queried directly; on Linux, standard CA bundle paths are checked in order. Individual malformed legacy entries are skipped; if no valid certificate can be loaded, `E_NOT_FOUND` is returned.

## Code Examples

```cpp
#include <Luna/TLS/TLS.hpp>

using namespace Luna;
using namespace Luna::TLS;

RV enroll_and_connect(Span<const u8> passphrase, const c8* common_name)
{
    auto key_pair = generate_ec_p256_key_pair(passphrase);
    if (failed(key_pair)) return key_pair.errcode();

    CsrDesc csr_desc;
    csr_desc.common_name = common_name;
    auto csr_pem = create_certificate_signing_request(key_pair.get().private_key.get(), csr_desc);
    if (failed(csr_pem)) return csr_pem.errcode();

    // Persist key_pair.get().encrypted_pkcs8_pem and submit csr_pem.get() to your CA.
    // Once the signed certificate is received and imported into `client_cert`:
    // auto match = verify_key_pair(client_cert.get(), key_pair.get().private_key.get());
    // auto info = get_certificate_info(client_cert.get());

    auto system_roots = new_system_root_certificates();
    if (failed(system_roots)) return system_roots.errcode();

    ContextDesc ctx_desc;
    ctx_desc.role = Role::client;
    ctx_desc.trust.trusted_ca = system_roots.get().get();
    auto ctx = new_context(ctx_desc);
    if (failed(ctx)) return ctx.errcode();
    return ok;
}
```
