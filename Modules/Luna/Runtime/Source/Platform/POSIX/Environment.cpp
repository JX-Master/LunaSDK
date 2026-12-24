/*!
* This file is a portion of LunaSDK.
* For conditions of distribution and use, see the disclaimer
* and license in LICENSE.txt
*
* @file Environment.cpp
* @author JXMaster
* @date 2026/12/24
*/
#include "../Environment.hpp"
#include "../Memory.hpp"
#include "Errno.hpp"
#include <errno.h>
#include <stdlib.h>
#include <string.h>

namespace Luna
{
    namespace Platform
    {
        const c8* get_environment_variable(const c8* name)
        {
            const char* value = ::getenv(name);
            if(!value) return nullptr;
            usize len = strlen(value) + 1;
            c8* ret = (c8*)Platform::memalloc(sizeof(c8) * len);
            memcpy(ret, value, len);
            return ret;
        }

        void release_environment_variable_string(const c8* value)
        {
            Platform::memfree((void*)value);
        }

        Result set_environment_variable(const c8* name, const c8* value)
        {
            return ::setenv(name, value, 1) == 0 ? Result::success : encode_errno(errno);
        }

        Result remove_environment_variable(const c8* name)
        {
            return ::unsetenv(name) == 0 ? Result::success : encode_errno(errno);
        }
    }
}
