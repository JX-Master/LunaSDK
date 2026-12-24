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

namespace Luna
{
    namespace Platform
    {
        const c8* get_environment_variable(const c8* name);
        void release_environment_variable_string(const c8* value);
        Result set_environment_variable(const c8* name, const c8* value);
        Result remove_environment_variable(const c8* name);
    }
}
