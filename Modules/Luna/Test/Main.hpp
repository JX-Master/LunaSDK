/*!
* This file is a portion of LunaSDK.
* For conditions of distribution and use, see the disclaimer
* and license in LICENSE.txt
*
* @file Main.hpp
* @author JXMaster
* @date 2026/12/24
*/
#pragma once
#include "Test.hpp"

//! Defines a standard console `main` entry point that runs registered tests with the given @ref Luna::Test::RunConfig.
#define LUNA_TEST_MAIN_WITH_CONFIG(_config) \
    int main(int argc, const char* argv[]) \
    { \
        return ::Luna::Test::run_tests(argc, argv, (_config)); \
    }

//! Defines a standard console `main` entry point that runs registered tests with default configuration.
#define LUNA_TEST_MAIN() \
    LUNA_TEST_MAIN_WITH_CONFIG(::Luna::Test::RunConfig{})
