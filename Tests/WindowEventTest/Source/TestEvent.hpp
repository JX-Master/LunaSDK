/*!
* This file is a portion of LunaSDK.
* For conditions of distribution and use, see the disclaimer
* and license in LICENSE.txt
*
* @file TestEvent.hpp
* @author JXMaster
* @date 2026/12/9
*/
#pragma once
#include <Luna/Runtime/Atomic.hpp>
#include <Luna/Runtime/Ref.hpp>
#include "TestEvent.generated.hpp"

namespace Luna::WindowEventTest
{
    struct [[Luna::struct("{8446B158-EDBB-41C0-8BD6-8FD1A3DF27BB}")]] TestEvent
    {
        u32 producer = 0;
        u32 sequence = 0;
        bool follow_up = false;
        volatile u32* destroyed = nullptr;

        ~TestEvent()
        {
            if(destroyed) atom_inc_u32(destroyed);
        }
    };
}
