The [[TLS]] certificate API imports public X.509 credentials from memory. A single `ICertificate` can hold a leaf certificate, a chain to present to a peer or a collection of trusted issuers. A separate `ICertificateRevocationList` holds revocation information.

## Concepts

| Resource use | Contents | Who selects it |
| --- | --- | --- |
| Local identity | The endpoint's leaf certificate first, then the intermediates needed by the peer | The endpoint presenting the identity |
| Trust anchors | CA certificates explicitly trusted to authenticate the remote endpoint | The endpoint checking the identity |
| Peer certificate | The certificate presented during this connection | The remote endpoint |
| Certificate revocation list (CRL) | An issuer's signed list of revoked certificate serial numbers | The application maintaining trust data |

The same certificate encoding can serve different purposes. Importing a certificate only parses it. The application establishes trust by selecting anchors independently of the certificates received from the peer. A server normally omits the root from its transmitted chain. See [TLS certificate ordering](https://www.rfc-editor.org/rfc/rfc8446.html#section-4.4.2).

## Programming guide

### Import certificates

After TLS initialization, include `<Luna/TLS/Certificate.hpp>`. Read the bytes using application storage and pass a `Span<const u8>` to `TLS::new_certificate(data)`. Check the result before using the returned `Ref<ICertificate>`.

- Supply one DER certificate or one or more PEM certificate blocks in the required order. For multiple certificates in a single import, use PEM.
- Supply the actual bytes. The importer handles the terminating null required by the PEM parser.
- Treat a parse failure as a failure of the whole import. The API rejects the [parser's partial-success result](https://mbed-tls.readthedocs.io/projects/api/en/v4.1.0/api/file/x509__crt_8h/). Check the expected number and order of certificates separately when provisioning a bundle.

The object owns its parsed data. Release the source buffer when the call returns. `get_num_certificates()` reports the count. `get_der(index)` returns a read-only view of the zero-based entry or an empty span for an invalid index. The default index is zero. Keep the certificate object alive while using the view, or copy the bytes for longer storage.

### Configure trust and revocation

Assign the leaf-first chain to `identity.certificate` and its corresponding key to `identity.private_key`. Assign independently selected anchors to `trust.trusted_ca`. See [[TLS Contexts]] for role requirements.

Include `<Luna/TLS/CertificateRevocationList.hpp>` to import PEM or DER CRL data with `TLS::new_certificate_revocation_list(data)`. Check the result and set `trust.crl` before creating the context. The application obtains the lists and schedules updates.

> [!warning] Revocation coverage
> [Mbed TLS skips a revocation check](https://mbed-tls.readthedocs.io/projects/api/en/v4.1.0/api/file/x509__crt_8h/) when the signing issuer has no corresponding CRL. Supplying one list does not establish coverage for other issuers. If the deployment requires revocation checks, verify coverage and freshness for the required issuers and refuse connections when that policy cannot be satisfied.

### Inspect a peer and update resources

After a verified handshake, request the peer certificate from the connection if the application needs to inspect its public identity. Retain the returned certificate snapshot while reading its DER. A peer that supplied no certificate has no snapshot. Keep authorization checks separate from certificate processing.

Refresh trust data by importing new objects and building a replacement context. Retire existing sessions explicitly if the updated policy invalidates them. Release outstanding certificate and CRL references before TLS teardown.

## Example

A device certificate is signed by a private device CA. The service presents a public web certificate. The device sends its own leaf and trusts the CA for the web service. The server trusts the device CA and applies its device CRL. Sending the device CA to the server during the handshake cannot make it trusted.
