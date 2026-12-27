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
#include <Luna/Runtime/Ref.hpp>
#include <Luna/Runtime/Result.hpp>
#include <Luna/Runtime/Span.hpp>
#include "Certificate.generated.hpp"

#ifndef LUNA_TLS_API
#define LUNA_TLS_API
#endif

namespace Luna::TLS
{
    //! @addtogroup TLS TLS
    //! @{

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

    //! Imports one DER certificate or a sequence of PEM certificates from memory.
    //! @param[in] data Borrowed input. PEM needs no trailing null.
    //! @return Returns the complete resource or an error, including on a partial parse.
    //! @remark Importing a certificate confers no trust.
    LUNA_TLS_API R<Ref<ICertificate>> new_certificate(Span<const u8> data);

    //! @}
}
