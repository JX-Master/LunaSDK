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
#include <Luna/Runtime/Ref.hpp>
#include <Luna/Runtime/Result.hpp>
#include <Luna/Runtime/Span.hpp>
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

    //! Imports a software private key, including password-protected PKCS#8.
    //! @param[in] data Exact PEM or DER bytes. PEM needs no trailing null.
    //! @param[in] password Password bytes without a terminator, or an empty span for an unencrypted key.
    //! @return Returns a private key on success. Supplying a password also permits unencrypted input.
    //! @remark Both spans are borrowed for this call only. The caller must clear sensitive input storage.
    LUNA_TLS_API R<Ref<IPrivateKey>> new_private_key(Span<const u8> data, Span<const u8> password = {});

    //! @}
}
