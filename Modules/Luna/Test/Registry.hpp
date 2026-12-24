/*!
* This file is a portion of LunaSDK.
* For conditions of distribution and use, see the disclaimer
* and license in LICENSE.txt
*
* @file Registry.hpp
* @author JXMaster
* @date 2026/12/24
*/
#pragma once
#include "Assertion.hpp"

namespace Luna
{
    namespace Test
    {
        //! @addtogroup Test
        //! @{

        //! Function signature for a registered test entry point.
        using test_fn_t = void();

        //! Intrusive linked-list node representing one registered test case.
        struct TestCaseNode
        {
            const c8* suite = nullptr;
            const c8* name = nullptr;
            const c8* file = nullptr;
            u32 line = 0;
            test_fn_t* fn = nullptr;
            TestOptions options;
            TestCaseNode* next = nullptr;
        };

        //! Links a statically allocated @ref TestCaseNode into the global registry without allocating memory.
        LUNA_TEST_API void register_test(TestCaseNode* node);

        //! Base class for test fixtures registered with @ref LUNA_TEST_F or @ref LUNA_TEST_F_EX.
        class TestFixture
        {
        public:
            virtual ~TestFixture() = default;
            //! Called before each test body executes.
            virtual void set_up() {}
            //! Called after each test body completes (even if an assertion failed or the test skipped).
            virtual void tear_down() {}
        };

        //! Base class for global test environments run once around `auto_init` test execution.
        class TestEnvironment
        {
        public:
            virtual ~TestEnvironment() = default;
            //! Returns a human-readable name for diagnostics.
            virtual const c8* get_name() const { return "TestEnvironment"; }
            //! Called once after Luna Runtime and configured modules are initialized.
            virtual void set_up() {}
            //! Called once before Luna Runtime is closed.
            virtual void tear_down() {}
        };

        //! Intrusive linked-list node representing one global test environment.
        struct TestEnvironmentNode
        {
            TestEnvironment* environment = nullptr;
            TestEnvironmentNode* next = nullptr;
        };

        //! Links a statically allocated @ref TestEnvironmentNode into the global registry without allocating memory.
        LUNA_TEST_API void register_environment(TestEnvironmentNode* node);

        //! Registers an externally owned @ref TestEnvironment pointer.
        LUNA_TEST_API void add_environment(TestEnvironment* environment);

        //! Zero-allocation static registrar for a @ref TestCaseNode.
        struct TestRegistrar
        {
            explicit TestRegistrar(TestCaseNode* node)
            {
                register_test(node);
            }
        };

        //! Zero-allocation static registrar for a @ref TestEnvironmentNode.
        struct EnvironmentRegistrar
        {
            explicit EnvironmentRegistrar(TestEnvironmentNode* node)
            {
                register_environment(node);
            }
        };

        //! @}
    }
}

#define LUNA_TEST_DEFINE_CASE(_suite, _name, ...) \
    static void LUNA_TEST_CONCAT(luna_test_fn_, LUNA_TEST_CONCAT(_suite, LUNA_TEST_CONCAT(_, _name)))(); \
    static ::Luna::Test::TestCaseNode LUNA_TEST_CONCAT(luna_test_node_, LUNA_TEST_CONCAT(_suite, LUNA_TEST_CONCAT(_, _name))) = { \
        luna_u8_string(#_suite), \
        luna_u8_string(#_name), \
        luna_u8_string(__FILE__), \
        (::Luna::u32)(__LINE__), \
        &LUNA_TEST_CONCAT(luna_test_fn_, LUNA_TEST_CONCAT(_suite, LUNA_TEST_CONCAT(_, _name))), \
        ::Luna::Test::TestOptions __VA_ARGS__, \
        nullptr \
    }; \
    static ::Luna::Test::TestRegistrar LUNA_TEST_CONCAT(luna_test_reg_, LUNA_TEST_CONCAT(_suite, LUNA_TEST_CONCAT(_, _name)))( \
        &LUNA_TEST_CONCAT(luna_test_node_, LUNA_TEST_CONCAT(_suite, LUNA_TEST_CONCAT(_, _name)))); \
    static void LUNA_TEST_CONCAT(luna_test_fn_, LUNA_TEST_CONCAT(_suite, LUNA_TEST_CONCAT(_, _name)))()

//! Defines and registers a test case.
#define LUNA_TEST(_suite, _name) LUNA_TEST_DEFINE_CASE(_suite, _name, {})

//! Defines and registers a test case with custom @ref Luna::Test::TestOptions.
#define LUNA_TEST_EX(_suite, _name, ...) LUNA_TEST_DEFINE_CASE(_suite, _name, __VA_ARGS__)

#define LUNA_TEST_DEFINE_FIXTURE_CASE(_fixture, _name, ...) \
    struct LUNA_TEST_CONCAT(luna_test_fixture_, LUNA_TEST_CONCAT(_fixture, LUNA_TEST_CONCAT(_, _name))) : public _fixture \
    { \
        void run_test_body(); \
    }; \
    static void LUNA_TEST_CONCAT(luna_test_fn_, LUNA_TEST_CONCAT(_fixture, LUNA_TEST_CONCAT(_, _name)))() \
    { \
        LUNA_TEST_CONCAT(luna_test_fixture_, LUNA_TEST_CONCAT(_fixture, LUNA_TEST_CONCAT(_, _name))) fixture; \
        fixture.set_up(); \
        if(!::Luna::Test::is_current_test_failed() && !::Luna::Test::is_current_test_skipped()) \
        { \
            fixture.run_test_body(); \
        } \
        fixture.tear_down(); \
    } \
    static ::Luna::Test::TestCaseNode LUNA_TEST_CONCAT(luna_test_node_, LUNA_TEST_CONCAT(_fixture, LUNA_TEST_CONCAT(_, _name))) = { \
        luna_u8_string(#_fixture), \
        luna_u8_string(#_name), \
        luna_u8_string(__FILE__), \
        (::Luna::u32)(__LINE__), \
        &LUNA_TEST_CONCAT(luna_test_fn_, LUNA_TEST_CONCAT(_fixture, LUNA_TEST_CONCAT(_, _name))), \
        ::Luna::Test::TestOptions __VA_ARGS__, \
        nullptr \
    }; \
    static ::Luna::Test::TestRegistrar LUNA_TEST_CONCAT(luna_test_reg_, LUNA_TEST_CONCAT(_fixture, LUNA_TEST_CONCAT(_, _name)))( \
        &LUNA_TEST_CONCAT(luna_test_node_, LUNA_TEST_CONCAT(_fixture, LUNA_TEST_CONCAT(_, _name)))); \
    void LUNA_TEST_CONCAT(luna_test_fixture_, LUNA_TEST_CONCAT(_fixture, LUNA_TEST_CONCAT(_, _name)))::run_test_body()

//! Defines and registers a fixture-based test case.
#define LUNA_TEST_F(_fixture, _name) LUNA_TEST_DEFINE_FIXTURE_CASE(_fixture, _name, {})

//! Defines and registers a fixture-based test case with custom @ref Luna::Test::TestOptions.
#define LUNA_TEST_F_EX(_fixture, _name, ...) LUNA_TEST_DEFINE_FIXTURE_CASE(_fixture, _name, __VA_ARGS__)

//! Registers a global @ref Luna::Test::TestEnvironment instance statically without heap allocation.
#define LUNA_TEST_ENVIRONMENT(_env_class) \
    static _env_class LUNA_TEST_CONCAT(luna_test_env_inst_, _env_class); \
    static ::Luna::Test::TestEnvironmentNode LUNA_TEST_CONCAT(luna_test_env_node_, _env_class) = { \
        &LUNA_TEST_CONCAT(luna_test_env_inst_, _env_class), \
        nullptr \
    }; \
    static ::Luna::Test::EnvironmentRegistrar LUNA_TEST_CONCAT(luna_test_env_reg_, _env_class)( \
        &LUNA_TEST_CONCAT(luna_test_env_node_, _env_class))
