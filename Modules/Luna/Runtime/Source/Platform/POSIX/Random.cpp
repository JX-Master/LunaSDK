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
#ifdef LUNA_PLATFORM_APPLE
#include <Security/SecRandom.h>
#else
#include <errno.h>
#include <sys/random.h>
#endif

namespace Luna
{
    namespace Platform
    {
        Result secure_random_bytes(void* buffer, usize size)
        {
#ifdef LUNA_PLATFORM_APPLE
            if(::SecRandomCopyBytes(kSecRandomDefault, size, (u8*)buffer) != 0)
                return Result::bad_platform_call;
#else
            u8* output = (u8*)buffer;
            while(size)
            {
                usize request = size > (usize)ISIZE_MAX ? (usize)ISIZE_MAX : size;
                ssize_t count = ::getrandom(output, request, 0);
                if(count < 0 && errno == EINTR) continue;
                if(count <= 0) return Result::bad_platform_call;
                output += count;
                size -= (usize)count;
            }
#endif
            return Result::success;
        }
    }
}
