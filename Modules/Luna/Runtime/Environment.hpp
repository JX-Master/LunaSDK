/*!
* This file is a portion of LunaSDK.
* For conditions of distribution and use, see the disclaimer
* and license in LICENSE.txt
*
* @file Environment.hpp
* @author JXMaster
* @date 2026/12/24
*/
#pragma once
#include "Result.hpp"

#ifndef LUNA_RUNTIME_API
#define LUNA_RUNTIME_API
#endif

namespace Luna
{
    //! @addtogroup Runtime
    //! @{
    //! @defgroup RuntimeEnvironment Environment variables
    //! @}

    //! @addtogroup RuntimeEnvironment
    //! @{

    //! Gets the value of a process environment variable.
    //! @param[in] name The UTF-8 environment variable name. Must be non-empty and must not contain `'='`.
    //! @return Returns a null-terminated UTF-8 string containing the variable's value (including `""` when set to an empty string),
    //! or `nullptr` if the variable is not set, `name` is invalid, or a platform error occurs.
    //! The returned string shall be freed by calling @ref release_environment_variable_string.
    LUNA_RUNTIME_API const c8* get_environment_variable(const c8* name);

    //! Releases the string returned by @ref get_environment_variable.
    //! @details Passing `nullptr` is a no-op.
    //! @param[in] value The string returned by @ref get_environment_variable.
    LUNA_RUNTIME_API void release_environment_variable_string(const c8* value);

    //! Sets or replaces the value of a process environment variable.
    //! @param[in] name The UTF-8 environment variable name. Must be non-empty and must not contain `'='`.
    //! @param[in] value The UTF-8 value to assign. Must not be `nullptr`.
    //! @return Returns @ref ok on success, @ref E_BAD_ARGUMENTS if `name` or `value` is invalid, or another failure code on platform error.
    LUNA_RUNTIME_API RV set_environment_variable(const c8* name, const c8* value);

    //! Removes a process environment variable if it is set.
    //! @details Succeeds with @ref ok even when the variable is not currently set.
    //! @param[in] name The UTF-8 environment variable name. Must be non-empty and must not contain `'='`.
    //! @return Returns @ref ok on success, @ref E_BAD_ARGUMENTS if `name` is invalid, or another failure code on platform error.
    LUNA_RUNTIME_API RV remove_environment_variable(const c8* name);

    //! @}
}
