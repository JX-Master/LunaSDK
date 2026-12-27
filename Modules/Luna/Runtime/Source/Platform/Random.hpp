/*!
* This file is a portion of LunaSDK.
* For conditions of distribution and use, see the disclaimer
* and license in LICENSE.txt
*
* @file Random.hpp
* @author JXMaster
* @date 2026/12/20
*/
#pragma once
#include "Result.hpp"

namespace Luna
{
    namespace Platform
    {
        Result secure_random_bytes(void* buffer, usize size);
    }
}
