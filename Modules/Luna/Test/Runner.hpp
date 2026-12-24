/*!
* This file is a portion of LunaSDK.
* For conditions of distribution and use, see the disclaimer
* and license in LICENSE.txt
*
* @file Runner.hpp
* @author JXMaster
* @date 2026/12/24
*/
#pragma once
#include "TestConfig.hpp"

namespace Luna
{
    namespace Test
    {
        //! @addtogroup Test
        //! @{

        //! Parses command-line options, runs all selected tests, emits reports, and returns a process exit code.
        //! @param[in] argc Argument count from `main` / `luna_main`.
        //! @param[in] argv Argument vector from `main` / `luna_main`.
        //! @param[in] config Optional runner configuration describing modules and lifecycle hooks.
        //! @return Returns `0` when all executed tests pass (including when filters match zero tests),
        //! `1` if any test or environment setup fails, or `2` on invalid command-line arguments or report write errors.
        LUNA_TEST_API i32 run_tests(int argc, const char* argv[], const RunConfig& config = {});

        //! @}
    }
}
