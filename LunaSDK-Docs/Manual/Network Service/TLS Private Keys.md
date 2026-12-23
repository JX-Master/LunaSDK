The [[TLS]] private key API lets a client or server prove possession of the key associated with its leaf certificate. Import a software key once and reference it from one or more contexts.

## Concepts

`IPrivateKey` is an opaque resource. A key's source, its permitted operations and its lifetime can differ. An encrypted PKCS#8 file protects stored key material with a password. Importing that file makes the software key available in process memory. A protected device key could instead be used through a provider reference.

The initial API supports software keys. It exposes no private byte export, generic signing, decryption or key generation operation. TPM and Secure Enclave providers remain future work. An application cannot pass a native platform handle to the software importer.

## Programming guide

### Import a software key

Initialize TLS and include `<Luna/TLS/PrivateKey.hpp>`. Obtain the key bytes and any password from application-controlled storage. Keep credentials out of logs and error messages.

1. Pass the exact PEM or DER bytes as a `Span<const u8>` to `TLS::new_private_key(data, password)`. The password is a separate byte span. Omit it for a key stored without encryption. For password-protected PKCS#8, supply the password bytes without a trailing string terminator.
2. Check the result. `TLS::E_BAD_PASSWORD` indicates that the parser requires a password or detected a mismatch. Malformed data, an unsupported protection scheme or a decryption failure can also produce `E_BAD_DATA`. `TLSTest` covers encrypted P-256 PKCS#8 keys. Test the actual encoding and protection scheme used by the issuer.
3. Clear sensitive input buffers on both success and failure as soon as the application has finished with them. The importer retains no password or borrowed input span. It clears temporary secret buffers under its control.

Passing a password alone does not prove the input was encrypted. [The Mbed TLS key parser](https://mbed-tls.readthedocs.io/projects/api/en/v4.1.1/api/file/pk_8h/) can also accept an unencrypted key when a password is supplied. Enforce at-rest protection when provisioning the key.

### Bind and replace an identity

Set `identity.private_key` and `identity.certificate` together in [[TLS Contexts]]. A successful key import establishes that the key could be read. Context creation checks that it matches the first certificate in the chain.

After context creation, release any application references that are no longer needed. Live contexts retain the key. To rotate a key, create and validate the replacement identity and context before routing new connections to it. Retire the old connections according to application policy and release their contexts. Release any remaining key references before closing Runtime.

## Example

A client imports a new certificate while it still has an old key in memory. If the leaf contains a different public key, context creation fails before a connection starts. Load the matching key and build a new context. Keep the old context in service only while its credentials remain authorized.
