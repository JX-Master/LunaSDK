/*!
* This file is a portion of LunaSDK.
* For conditions of distribution and use, see the disclaimer
* and license in LICENSE.txt
*
* @file WindowMain.hpp
* @author JXMaster
* @date 2026/12/24
*/
#pragma once
#ifndef LUNA_WINDOW_CONSOLE_MAIN
#define LUNA_WINDOW_CONSOLE_MAIN
#endif
#include <Luna/Window/AppMain.hpp>
#include "Test.hpp"

//! Defines a console-mode `luna_main` entry point for Window-dependent test executables.
#define LUNA_WINDOW_TEST_MAIN_WITH_CONFIG(_config) \
    int luna_main(int argc, const char* argv[]) \
    { \
        return ::Luna::Test::run_tests(argc, argv, (_config)); \
    }

//! Defines a console-mode `luna_main` entry point with default @ref Luna::Test::RunConfig.
#define LUNA_WINDOW_TEST_MAIN() \
    LUNA_WINDOW_TEST_MAIN_WITH_CONFIG(::Luna::Test::RunConfig{})
