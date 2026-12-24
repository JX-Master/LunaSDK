/*!
* This file is a portion of LunaSDK.
* For conditions of distribution and use, see the disclaimer
* and license in LICENSE.txt
* 
* @file Window.hpp
* @author JXMaster
* @date 2022/10/31
*/
#pragma once
#include <Luna/Runtime/Result.hpp>
#include "../Application.hpp"
namespace Luna
{
    namespace Window
    {
        extern StartupParams g_startup_params;
        extern bool g_window_initialized;
        RV platform_init();
        void platform_close();
        R<Path> platform_get_application_data_dir();
        R<Path> platform_get_application_cache_dir();
    }
}
