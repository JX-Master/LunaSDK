/*!
* This file is a portion of LunaSDK.
* For conditions of distribution and use, see the disclaimer
* and license in LICENSE.txt
*
* @file PrivateKey.hpp
* @author JXMaster
* @date 2026/12/21
*/
#pragma once
#include <Luna/Runtime/Array.hpp>
#include <Luna/Runtime/Ref.hpp>
#include <Luna/Runtime/Result.hpp>
#include <Luna/Runtime/Span.hpp>
#include <Luna/Runtime/Vector.hpp>
#include "PrivateKey.generated.hpp"

#ifndef LUNA_TLS_API
#define LUNA_TLS_API
#endif

namespace Luna::TLS
{
    //! @addtogroup TLS
    //! @{

    //! @interface IPrivateKey
    //! An opaque key usable by a TLS identity. The key material cannot be exported through this API.
    struct [[Luna::interface("{01A29771-3A03-7219-BDB9-0D5DDB3B0CA4}")]] IPrivateKey : virtual Interface
    {
    };

    //! Result of generating a new ECDSA P-256 key pair for encrypted on-disk storage.
    struct GeneratedKeyPair
    {
        //! Opaque private key handle ready for CSR creation and TLS contexts.
        Ref<IPrivateKey> private_key;
        //! Password-encrypted PKCS#8 PEM bytes (RFC 5958 PBES2: PBKDF2-HMAC-SHA256 + AES-256-CBC).
        Vector<u8> encrypted_pkcs8_pem;
        //! SHA-256 digest of the DER-encoded SubjectPublicKeyInfo for out-of-band verification.
        Array<u8, 32> public_key_sha256;
    };

    //! Imports a software private key, including password-protected PKCS#8.
    //! @param[in] data Exact PEM or DER bytes. PEM needs no trailing null.
    //! @param[in] password Password bytes without a terminator, or an empty span for an unencrypted key.
    //! @return Returns a private key on success. Supplying a password also permits unencrypted input.
    //! @remark Both spans are borrowed for this call only. The caller must clear sensitive input storage.
    LUNA_TLS_API R<Ref<IPrivateKey>> new_private_key(Span<const u8> data, Span<const u8> password = {});

    //! Generates a fresh ECDSA P-256 (secp256r1) key pair and exports an encrypted PKCS#8 PEM backup.
    //! @param[in] password Non-empty UTF-8 passphrase bytes without a null terminator.
    //! @return Returns the generated key pair, encrypted PKCS#8 PEM bytes, and public key SHA-256 digest.
    //! @remark Temporary plaintext key material is zeroized before returning.
    LUNA_TLS_API R<GeneratedKeyPair> generate_ec_p256_key_pair(Span<const u8> password);

    //! @}
}
