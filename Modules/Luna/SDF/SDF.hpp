/*!
* This file is a portion of LunaSDK.
* For conditions of distribution and use, see the disclaimer and license in LICENSE.txt.
* @file SDF.hpp
* @author JXMaster
* @date 2026/12/7
*/
#pragma once
#include <Luna/Runtime/Interface.hpp>
#include <Luna/Runtime/Module.hpp>
#include <Luna/Runtime/Result.hpp>
#include <Luna/Runtime/Ref.hpp>
#include <Luna/Runtime/Span.hpp>
#include <Luna/Runtime/Vector.hpp>
#include <Luna/Runtime/Math/Vector.hpp>
#include <Luna/Runtime/Math/Math.hpp>

#ifndef LUNA_SDF_API
#define LUNA_SDF_API
#endif

namespace Luna
{
    //! Analytic two-dimensional signed-distance drawing and CPU program utilities.
    namespace SDF
    {
        //! Gets the standalone SDF module, which depends on Runtime and RHI.
        LUNA_SDF_API Module* module_sdf();
    }
}
