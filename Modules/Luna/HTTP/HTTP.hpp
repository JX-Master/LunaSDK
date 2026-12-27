/*!
* This file is a portion of LunaSDK.
* For conditions of distribution and use, see the disclaimer
* and license in LICENSE.txt
*
* @file HTTP.hpp
* @author JXMaster
* @date 2026/12/22
*/
#pragma once
#include "Message.hpp"
#include "Server.hpp"
#include "Client.hpp"
#include "Transport.hpp"
#include <Luna/Runtime/Module.hpp>

namespace Luna::HTTP
{
    //! @defgroup HTTP HTTP
    //! HTTP/1.x messages, non-blocking clients and origin servers.
    //! @{

    //! Returns the HTTP module for use with @ref add_module.
    LUNA_HTTP_API Module* module_http();

    //! @}
}
