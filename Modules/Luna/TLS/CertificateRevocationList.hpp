/*!
* This file is a portion of LunaSDK.
* For conditions of distribution and use, see the disclaimer
* and license in LICENSE.txt
*
* @file CertificateRevocationList.hpp
* @author JXMaster
* @date 2026/12/21
*/
#pragma once
#include <Luna/Runtime/Ref.hpp>
#include <Luna/Runtime/Result.hpp>
#include <Luna/Runtime/Span.hpp>
#include "CertificateRevocationList.generated.hpp"

#ifndef LUNA_TLS_API
#define LUNA_TLS_API
#endif

namespace Luna::TLS
{
    //! @addtogroup TLS
    //! @{

    //! @interface ICertificateRevocationList
    //! Immutable X.509 certificate revocation data supplied by the application.
    struct [[Luna::interface("{01A29771-3A03-748A-800C-380EB9A682D3}")]] ICertificateRevocationList : virtual Interface
    {
    };

    //! Imports X.509 revocation lists.
    //! @param[in] data One DER list or PEM data borrowed for this call. PEM needs no trailing null.
    //! @return Returns a resource for use with trusted CA certificates, or an error on invalid input.
    LUNA_TLS_API R<Ref<ICertificateRevocationList>> new_certificate_revocation_list(Span<const u8> data);

    //! @}
}
