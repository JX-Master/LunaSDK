/*!
* This file is a portion of LunaSDK.
* For conditions of distribution and use, see the disclaimer
* and license in LICENSE.txt
*
* @file IO.hpp
* @author JXMaster
* @date 2026/12/21
*/
#pragma once
#include <Luna/Runtime/Ref.hpp>
#include <mbedtls/ssl.h>

namespace Luna::TLS
{
    //! @addtogroup TLS
    //! @{

    //! Native Mbed TLS byte transport. Callbacks execute synchronously and must not reenter the connection.
    //! @details Return the actual positive ciphertext byte count or a negative backend error.
    //! Use MBEDTLS_ERR_SSL_WANT_WRITE and MBEDTLS_ERR_SSL_WANT_READ for non-blocking waits.
    //! A receive result of zero signals transport EOF. The timed receiver takes precedence if both are set.
    struct IOCallbacks
    {
        //! Opaque argument passed to each callback. Its address must remain stable.
        void* userdata = nullptr;
        //! Required ciphertext sender.
        mbedtls_ssl_send_t* send = nullptr;
        //! Receiver required unless a timed receiver is supplied.
        mbedtls_ssl_recv_t* receive = nullptr;
        //! Blocking receiver with a timeout in milliseconds. Leave null for non-blocking I/O.
        mbedtls_ssl_recv_timeout_t* receive_timeout = nullptr;
        //! Optional strong reference keeping callback state alive until the connection is released.
        ObjRef owner;
    };

    //! @}
}
