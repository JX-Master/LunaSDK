/*!
* This file is a portion of LunaSDK.
* For conditions of distribution and use, see the disclaimer
* and license in LICENSE.txt
*
* @file ModuleTest.cpp
* @date 2026/12/13
*/
#include "TestCommon.hpp"
#include <Luna/Runtime/Module.hpp>
#include <cstdio>

namespace Luna
{
    namespace
    {
        struct TestModule : Module
        {
            c8 m_name[32];
            Module* m_dependency = nullptr;
            Span<TestModule> m_register_on_init;
            u32 m_init_count = 0;

            TestModule()
            {
                static u32 next_id = 0;
                snprintf(m_name, sizeof(m_name), "RuntimeTestModule%u", next_id++);
            }
            const c8* get_name() override { return m_name; }
            RV on_register() override
            {
                if (m_dependency) return add_dependency_module(this, m_dependency);
                return ok;
            }
            RV on_init() override
            {
                lutest(!m_dependency || is_module_initialized(m_dependency));
                lutest(m_init_count == 0);
                ++m_init_count;
                for (auto& module : m_register_on_init)
                {
                    lupanic_if_failed(add_module(&module));
                }
                return ok;
            }
        };
        struct FailingModule : Module
        {
            const c8* get_name() override { return "RuntimeTestFailingModule"; }
            RV on_init() override
            {
                return set_error(E_BAD_ARGUMENTS, "custom module init error");
            }
        };
    }

    void module_test()
    {
        // Grow the registry while earlier on_register callbacks are still on the stack.
        static TestModule chain[32];
        Module* root = nullptr;
        for (auto& module : chain)
        {
            module.m_dependency = root;
            root = &module;
        }
        lupanic_if_failed(add_module(root));
        lupanic_if_failed(init_modules());
        for (auto& module : chain) lutest(is_module_initialized(&module));

        // Grow it again from a dependency's on_init while its parent is being initialized.
        static TestModule parent;
        static TestModule dependency;
        constexpr usize num_extra_modules = 64;
        static TestModule extra_modules[num_extra_modules];
        parent.m_dependency = &dependency;
        dependency.m_register_on_init = Span<TestModule>(extra_modules, num_extra_modules);
        lupanic_if_failed(add_module(&parent));
        lupanic_if_failed(init_module(&parent));
        lutest(is_module_initialized(&parent));
        lutest(is_module_initialized(&dependency));
        for (auto& module : extra_modules) lutest(!is_module_initialized(&module));
        lupanic_if_failed(init_modules());
        for (auto& module : extra_modules) lutest(module.m_init_count == 1);

        // A failing on_init that returns set_error(...) must preserve its underlying error code and message.
        static FailingModule failing;
        lupanic_if_failed(add_module(&failing));
        RV fail_res = init_module(&failing);
        lutest(failed(fail_res));
        lutest(fail_res.errcode() == E_ERROR_OBJECT);
        lutest(unwrap_errcode(fail_res.errcode()) == E_BAD_ARGUMENTS);
        lutest(strstr(explain(fail_res.errcode()), "custom module init error") != nullptr);
        lutest(!is_module_initialized(&failing));
        remove_module(&failing);
        get_error().reset();
    }
}
