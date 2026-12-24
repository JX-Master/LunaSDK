/*!
* This file is a portion of LunaSDK.
* For conditions of distribution and use, see the disclaimer
* and license in LICENSE.txt
*
* @file Main.cpp
* @author JXMaster
* @date 2023/8/27
*/
#include "TestCommon.hpp"
#include <Luna/Runtime/Log.hpp>
#include <Luna/Test/Main.hpp>
#include <Luna/VariantUtils/VariantUtils.hpp>

using namespace Luna;

namespace
{
    Module* const g_modules[] = { module_variant_utils() };

    void configure_log()
    {
        set_log_to_platform_enabled(true);
        set_log_to_platform_verbosity(LogVerbosity::warning);
    }

    Test::RunConfig make_run_config()
    {
        Test::RunConfig config;
        config.suite_name = "VariantUtilsTest";
        config.modules = { g_modules, sizeof(g_modules) / sizeof(g_modules[0]) };
        config.after_runtime_init = &configure_log;
        return config;
    }
}

LUNA_TEST(VariantUtils, JSON) { json_test(); }
LUNA_TEST(VariantUtils, Diff) { diff_test(); }
LUNA_TEST(VariantUtils, XML) { xml_test(); }

LUNA_TEST_MAIN_WITH_CONFIG(make_run_config())
