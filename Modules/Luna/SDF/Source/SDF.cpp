/*!
* This file is a portion of LunaSDK.
* For conditions of distribution and use, see the disclaimer and license in LICENSE.txt.
* @file SDF.cpp
* @author JXMaster
* @date 2026/12/7
*/
#include <Luna/Runtime/PlatformDefines.hpp>
#define LUNA_SDF_API LUNA_EXPORT
#include "Internal.hpp"
#include "SDF.meta.generated.hpp"

namespace Luna::SDF
{
    u64 new_owner_id()
    {
        static volatile u64 next_owner = 0;
        return atom_inc_u64(&next_owner);
    }

    struct SDFModule : Module
    {
        virtual const c8* get_name() override { return "SDF"; }
        virtual RV on_register() override { return add_dependency_modules(this, {module_rhi()}); }
        virtual RV on_init() override
        {
            Meta::register_SDF_types();
            return ok;
        }
    };

    LUNA_SDF_API Module* module_sdf()
    {
        static SDFModule module;
        return &module;
    }
}
