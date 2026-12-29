/*!
* This file is a portion of LunaSDK.
* For conditions of distribution and use, see the disclaimer
* and license in LICENSE.txt
*
* @file Certificate.hpp
* @author JXMaster
* @date 2026/12/21
*/
#pragma once
#include <Luna/Runtime/Array.hpp>
#include <Luna/Runtime/Ref.hpp>
#include <Luna/Runtime/Result.hpp>
#include <Luna/Runtime/Span.hpp>
#include <Luna/Runtime/String.hpp>
#include <Luna/Runtime/Vector.hpp>
#include "Certificate.generated.hpp"

#ifndef LUNA_TLS_API
#define LUNA_TLS_API
#endif

namespace Luna::TLS
{
    //! @addtogroup TLS TLS
    //! @{

    struct IPrivateKey;

    //! @interface ICertificate
    //! An immutable sequence of X.509 certificates in input order.
    struct [[Luna::interface("{01A29771-39FD-7D75-9691-EED0D704AF9D}")]] ICertificate : virtual Interface
    {
        //! Returns the number of certificates in this resource.
        virtual usize get_num_certificates() = 0;

        //! Returns a borrowed DER view of one certificate, or an empty view for an invalid index.
        //! @param[in] index Zero-based index. The first certificate in an identity is its leaf.
        //! @remark Keep this object alive for the lifetime of the view.
        virtual Span<const u8> get_der(usize index = 0) = 0;
    };

    //! Subject attributes used when generating a PKCS#10 Certificate Signing Request.
    struct CsrDesc
    {
        //! Subject Common Name (CN). Must be non-empty and contain no NUL or control characters.
        String common_name;
    };

    //! Parsed metadata snapshot for a single X.509 certificate.
    struct CertificateInfo
    {
        //! Start of validity as UTC Unix epoch seconds.
        i64 valid_from = 0;
        //! End of validity as UTC Unix epoch seconds.
        i64 valid_until = 0;
        //! Unsigned big-endian certificate serial number bytes.
        Vector<u8> serial;
        //! SHA-256 digest of the raw DER-encoded certificate.
        Array<u8, 32> sha256_fingerprint;
        //! SHA-256 digest of the DER-encoded SubjectPublicKeyInfo.
        Array<u8, 32> public_key_sha256;
        //! Subject Common Name (CN), or empty if absent.
        String subject_common_name;
        //! Issuer Common Name (CN), or empty if absent.
        String issuer_common_name;
        //! True if BasicConstraints marks this certificate as a CA.
        bool is_ca = false;
    };

    //! Imports one DER certificate or a sequence of PEM certificates from memory.
    //! @param[in] data Borrowed input. PEM needs no trailing null.
    //! @return Returns the complete resource or an error, including on a partial parse.
    //! @remark Importing a certificate confers no trust.
    LUNA_TLS_API R<Ref<ICertificate>> new_certificate(Span<const u8> data);

    //! Loads the host operating system's trusted root CA certificates into an immutable resource.
    //! @return Returns a certificate collection containing valid OS trust anchors, or E_NOT_FOUND if none are available.
    LUNA_TLS_API R<Ref<ICertificate>> new_system_root_certificates();

    //! Generates a SHA-256 signed PKCS#10 Certificate Signing Request in PEM format.
    //! @param[in] private_key Private key whose public key is embedded and which signs the request.
    //! @param[in] desc Subject attributes for the CSR.
    //! @return Returns the PEM-encoded CSR string (without trailing null byte inside its logical length).
    LUNA_TLS_API R<String> create_certificate_signing_request(IPrivateKey* private_key, const CsrDesc& desc);

    //! Extracts metadata from a certificate inside @p certificate.
    //! @param[in] certificate Certificate sequence to inspect.
    //! @param[in] index Zero-based certificate index.
    //! @return Returns the parsed certificate metadata, or an error if @p index is out of bounds.
    LUNA_TLS_API R<CertificateInfo> get_certificate_info(ICertificate* certificate, usize index = 0);

    //! Checks whether the leaf certificate's public key matches @p private_key.
    //! @param[in] certificate Certificate sequence whose leaf certificate (index 0) is checked.
    //! @param[in] private_key Private key to test against the leaf certificate.
    //! @return Returns `true` if the pair matches, `false` if they do not match, or an error on invalid input.
    LUNA_TLS_API R<bool> verify_key_pair(ICertificate* certificate, IPrivateKey* private_key);

    //! @}
}
