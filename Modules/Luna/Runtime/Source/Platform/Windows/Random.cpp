/*!
* This file is a portion of LunaSDK.
* For conditions of distribution and use, see the disclaimer
* and license in LICENSE.txt
*
* @file Random.cpp
* @author JXMaster
* @date 2026/12/20
*/
#include "../Random.hpp"
#include "../../../Platform/Windows/MiniWin.hpp"
#include <bcrypt.h>
#pragma comment(lib, "bcrypt.lib")

namespace Luna
{
    namespace Platform
    {
        Result secure_random_bytes(void* buffer, usize size)
        {
            u8* output = (u8*)buffer;
            while(size)
            {
                ULONG count = size > U32_MAX ? U32_MAX : (ULONG)size;
                if(!BCRYPT_SUCCESS(::BCryptGenRandom(nullptr, output, count, BCRYPT_USE_SYSTEM_PREFERRED_RNG)))
                    return Result::bad_platform_call;
                output += count;
                size -= count;
            }
            return Result::success;
        }
    }
}
