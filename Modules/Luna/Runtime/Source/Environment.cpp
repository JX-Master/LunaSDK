/*!
* This file is a portion of LunaSDK.
* For conditions of distribution and use, see the disclaimer
* and license in LICENSE.txt
*
* @file Environment.cpp
* @author JXMaster
* @date 2026/12/24
*/
#include "../PlatformDefines.hpp"
#define LUNA_RUNTIME_API LUNA_EXPORT
#include "../Environment.hpp"
#include "Platform/Environment.hpp"
#include "ErrorImpl.hpp"
#include <cstring>

namespace Luna
{
    static bool is_valid_env_name(const c8* name)
    {
        return name && name[0] && !strchr(name, '=');
    }

    LUNA_RUNTIME_API const c8* get_environment_variable(const c8* name)
    {
        if(!is_valid_env_name(name)) return nullptr;
        return Platform::get_environment_variable(name);
    }

    LUNA_RUNTIME_API void release_environment_variable_string(const c8* value)
    {
        if(!value) return;
        Platform::release_environment_variable_string(value);
    }

    LUNA_RUNTIME_API RV set_environment_variable(const c8* name, const c8* value)
    {
        if(!is_valid_env_name(name) || !value) return E_BAD_ARGUMENTS;
        return encode_platform_result(Platform::set_environment_variable(name, value));
    }

    LUNA_RUNTIME_API RV remove_environment_variable(const c8* name)
    {
        if(!is_valid_env_name(name)) return E_BAD_ARGUMENTS;
        return encode_platform_result(Platform::remove_environment_variable(name));
    }
}
