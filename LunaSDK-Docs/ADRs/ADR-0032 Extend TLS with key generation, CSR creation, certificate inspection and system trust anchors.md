## Status
Approved.

## Last updated
2026/12/29

## Background
Applications that manage their own mutual TLS (mTLS) device identities and connect to public HTTPS endpoints need four capabilities beyond credential import:

1. Generating a device ECDSA P-256 key pair and exporting it as a password-protected PKCS#8 PEM file for encrypted on-disk storage, without exposing key export on `IPrivateKey`.
2. Creating a PKCS#10 Certificate Signing Request (CSR) from an active `IPrivateKey` so devices can enroll and renew certificates without external command-line tools.
3. Inspecting certificate metadata (validity period, serial number, certificate and public-key SHA-256 fingerprints, subject/issuer common names, CA flag) and verifying whether a certificate matches an `IPrivateKey`.
4. Loading operating-system root trust anchors so TLS clients can verify public HTTPS servers without requiring users to supply a custom CA bundle.

## Decision

### Preserve `IPrivateKey` opacity
Do not add any key-material export method to `IPrivateKey`. Instead, introduce a standalone creation function in `<Luna/TLS/PrivateKey.hpp>`:

- `GeneratedKeyPair { Ref<IPrivateKey> private_key; Vector<u8> encrypted_pkcs8_pem; Array<u8, 32> public_key_sha256; }`
- `R<GeneratedKeyPair> generate_ec_p256_key_pair(Span<const u8> password)`

Require a non-empty `password`. Generate the key pair using TF-PSA-Crypto `psa_generate_key` on `secp256r1` (P-256). Wrap the SEC1 EC private key in an RFC 5958 `PrivateKeyInfo` structure and encrypt it as RFC 5958 `EncryptedPrivateKeyInfo` using PBES2 with:
- PBKDF2-HMAC-SHA256 (`100,000` iterations, 16-byte random salt)
- AES-256-CBC (16-byte random IV, PKCS#7 padding)

Encode the result as `-----BEGIN ENCRYPTED PRIVATE KEY-----` PEM. Zeroize every temporary plaintext buffer and destroy temporary PSA keys on all exit paths.

### CSR creation, certificate inspection and key-pair verification
Extend `<Luna/TLS/Certificate.hpp>` with:

- `CsrDesc { String common_name; }`
- `R<String> create_certificate_signing_request(IPrivateKey* private_key, const CsrDesc& desc)` — creates a SHA-256 signed PKCS#10 CSR in PEM format. Reject null keys, empty common names, and names containing NUL or control characters. Properly escape DN special characters before passing to Mbed TLS.
- `CertificateInfo { i64 valid_from; i64 valid_until; Vector<u8> serial; Array<u8, 32> sha256_fingerprint; Array<u8, 32> public_key_sha256; String subject_common_name; String issuer_common_name; bool is_ca; }`
- `R<CertificateInfo> get_certificate_info(ICertificate* certificate, usize index = 0)` — converts X.509 validity times to UTC Unix epoch seconds without local-timezone dependence, computes SHA-256 digests of the raw DER certificate and its SubjectPublicKeyInfo DER, extracts unsigned serial bytes and subject/issuer Common Names, and reports whether the certificate is a CA.
- `R<bool> verify_key_pair(ICertificate* certificate, IPrivateKey* private_key)` — checks whether the leaf certificate public key matches the supplied private key using `mbedtls_pk_check_pair`.

### System root trust anchors
Add `R<Ref<ICertificate>> new_system_root_certificates()` in `<Luna/TLS/Certificate.hpp>`:

- **Windows**: open the `ROOT` system certificate store via CryptoAPI (`CertOpenSystemStoreW(NULL, L"ROOT")`) and parse each certificate DER, linking `crypt32.lib`.
- **macOS**: query trust anchors via `Security.framework` (`SecTrustCopyAnchorCertificates`) and export each as DER, linking `Security` and `CoreFoundation`.
- **Linux**: read the first available standard system CA bundle path (`/etc/ssl/certs/ca-certificates.crt`, `/etc/pki/tls/certs/ca-bundle.crt`, `/etc/ssl/ca-bundle.pem`, `/etc/ssl/cert.pem`).

Skip individual unparseable legacy entries while collecting valid certificates; return `E_NOT_FOUND` if no valid root certificate can be loaded. Callers continue to pass the returned `ICertificate` explicitly through `TrustDesc::trusted_ca`.

## Impact
- Applications can implement complete client-side certificate enrollment, inspection and renewal in-process with zero external CLI dependencies.
- Public HTTPS clients can rely on OS root trust stores while keeping explicit custom CA anchors supported for private PKI and mTLS.
- `IPrivateKey` remains strictly opaque; callers receive encrypted PKCS#8 bytes only at generation time.
- Adds `crypt32.lib` linkage on Windows and `Security` / `CoreFoundation` frameworks on macOS.
- No new external dependencies are added; existing Mbed TLS 4.1.2 and TF-PSA-Crypto APIs satisfy all requirements.

## Alternatives considered
- **Adding `export_pkcs8()` to `IPrivateKey`**: rejected because it breaks the opacity guarantee established in ADR-0026 for all keys, including future hardware-backed keys.
- **Storing unencrypted private keys on disk**: rejected for security; requiring a non-empty passphrase with PBES2/PBKDF2-HMAC-SHA256/AES-256-CBC ensures keys at rest remain encrypted.
- **Bundling a static Mozilla CA PEM in LunaSDK**: rejected in favor of querying OS root stores directly so trust updates and enterprise roots follow the platform.

## Version history
* **2026/12/29** Proposed and approved.
