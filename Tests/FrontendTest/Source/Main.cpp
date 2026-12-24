/*!
* This file is a portion of LunaSDK.
* For conditions of distribution and use, see the disclaimer
* and license in LICENSE.txt
*
* @file Main.cpp
* @author JXMaster
* @date 2026/8/13
*/
#include <Luna/Frontend/Frontend.hpp>
#include <Luna/Runtime/Assert.hpp>
#include <Luna/Runtime/Memory.hpp>
#include <Luna/Runtime/Module.hpp>
#include <Luna/Runtime/Runtime.hpp>
#include <Luna/Test/Main.hpp>

using namespace Luna;
using namespace Luna::Frontend;

#define lutest luexpect_true

namespace
{
    struct TrackedUserdata
    {
        usize* destructor_count;
    };

    void destroy_tracked_userdata(void* data)
    {
        TrackedUserdata* tracked = (TrackedUserdata*)data;
        ++(*tracked->destructor_count);
        memdelete(tracked);
    }

    struct CountingHandler
    {
        usize* copy_count;

        CountingHandler(usize* copy_count) : copy_count(copy_count) {}

        CountingHandler(const CountingHandler& rhs) : copy_count(rhs.copy_count)
        {
            ++(*copy_count);
        }

        CountingHandler(CountingHandler&& rhs) : copy_count(rhs.copy_count) {}

        R<Variant> operator()(IFrontend*, const Variant& params)
        {
            return params;
        }
    };

    void resource_data_test()
    {
        Ref<IFrontend> frontend = new_frontend();
        lutest(frontend->get_resource_type("/data") == ResourceType::null);

        lupanic_if_failed(frontend->set_resource_data("/data", Variant((i64)42)));
        lutest(frontend->get_resource_type("/data") == ResourceType::data);
        auto data = frontend->get_resource_data("/data");
        lutest(data.valid());
        lutest(data.get().type() == VariantType::number);
        lutest(data.get().number_type() == VariantNumberType::number_i64);
        lutest(data.get().inum() == 42);

        RV duplicate = frontend->set_resource_data("/data", Variant((i64)43));
        lutest(failed(duplicate));
        lutest(duplicate.errcode() == E_ALREADY_EXISTS);
        data = frontend->get_resource_data("/data");
        lutest(data.valid() && data.get().inum() == 42);

        lupanic_if_failed(frontend->set_resource_data("/data", Variant((i64)43), true));
        data = frontend->get_resource_data("/data");
        lutest(data.valid() && data.get().inum() == 43);

        auto missing = frontend->get_resource_data("/missing");
        lutest(!missing.valid());
        lutest(missing.errcode() == Frontend::E_RESOURCE_NOT_FOUND);

        RV empty_url = frontend->set_resource_data(Name(), Variant());
        lutest(failed(empty_url));
        lutest(empty_url.errcode() == E_BAD_ARGUMENTS);

        lupanic_if_failed(frontend->remove_resource("/data"));
        lutest(frontend->get_resource_type("/data") == ResourceType::null);
        lupanic_if_failed(frontend->remove_resource("/data"));
        RV empty_remove = frontend->remove_resource(Name());
        lutest(failed(empty_remove));
        lutest(empty_remove.errcode() == E_BAD_ARGUMENTS);
    }

    void resource_userdata_lifetime_test()
    {
        usize destructor_count = 0;
        Ref<IFrontend> frontend = new_frontend();

        TrackedUserdata* first = memnew<TrackedUserdata>(&destructor_count);
        lupanic_if_failed(frontend->set_resource_userdata(
            "/userdata", first, destroy_tracked_userdata));
        auto userdata = frontend->get_resource_userdata("/userdata");
        lutest(userdata.valid());
        lutest(userdata.get() == first);

        TrackedUserdata* rejected = memnew<TrackedUserdata>(&destructor_count);
        RV duplicate = frontend->set_resource_userdata(
            "/userdata", rejected, destroy_tracked_userdata);
        lutest(failed(duplicate));
        lutest(duplicate.errcode() == E_ALREADY_EXISTS);
        lutest(destructor_count == 0);
        destroy_tracked_userdata(rejected);
        lutest(destructor_count == 1);

        lupanic_if_failed(frontend->set_resource_data("/userdata", Variant(true), true));
        lutest(destructor_count == 2);
        auto wrong_type = frontend->get_resource_userdata("/userdata");
        lutest(!wrong_type.valid());
        lutest(wrong_type.errcode() == Frontend::E_TYPE_MISMATCH);

        TrackedUserdata* second = memnew<TrackedUserdata>(&destructor_count);
        lupanic_if_failed(frontend->set_resource_userdata(
            "/userdata", second, destroy_tracked_userdata, true));
        lupanic_if_failed(frontend->remove_resource("/userdata"));
        lutest(destructor_count == 3);

        TrackedUserdata* third = memnew<TrackedUserdata>(&destructor_count);
        lupanic_if_failed(frontend->set_resource_userdata(
            "/userdata", third, destroy_tracked_userdata));
        frontend.reset();
        lutest(destructor_count == 4);
    }

    void invocation_test()
    {
        Ref<IFrontend> frontend = new_frontend();
        usize handler_copy_count = 0;
        FunctionHandler echo_handler = CountingHandler(&handler_copy_count);
        lupanic_if_failed(frontend->set_resource_function("/echo", move(echo_handler)));
        usize copy_count_before_invoke = handler_copy_count;

        Variant params(VariantType::object);
        params["value"] = Variant((i64)7);
        auto result = frontend->invoke("/echo", params);
        lutest(result.valid());
        lutest(result.get() == params);
        lutest(handler_copy_count == copy_count_before_invoke);

        FunctionHandler empty_handler;
        RV empty_function = frontend->set_resource_function("/empty", move(empty_handler));
        lutest(failed(empty_function));
        lutest(empty_function.errcode() == E_BAD_ARGUMENTS);

        RV empty_url = frontend->set_resource_function(
            Name(), FunctionHandler(CountingHandler(&handler_copy_count)));
        lutest(failed(empty_url));
        lutest(empty_url.errcode() == E_BAD_ARGUMENTS);

        auto missing = frontend->invoke("/missing", Variant());
        lutest(!missing.valid());
        lutest(missing.errcode() == Frontend::E_METHOD_NOT_FOUND);

        lupanic_if_failed(frontend->set_resource_data("/not-a-function", Variant()));
        auto not_a_function = frontend->invoke("/not-a-function", Variant());
        lutest(!not_a_function.valid());
        lutest(not_a_function.errcode() == Frontend::E_METHOD_NOT_FOUND);

        lupanic_if_failed(frontend->set_resource_function(
            "/failure",
            FunctionHandler([](IFrontend*, const Variant&) -> R<Variant>
            {
                return E_BAD_DATA;
            })));
        auto failure = frontend->invoke("/failure", Variant());
        lutest(!failure.valid());
        lutest(failure.errcode() == E_BAD_DATA);
    }

    void nested_invocation_test()
    {
        Ref<IFrontend> frontend = new_frontend();
        lupanic_if_failed(frontend->set_resource_function(
            "/inner",
            FunctionHandler([](IFrontend*, const Variant& params) -> R<Variant>
            {
                return params;
            })));
        lupanic_if_failed(frontend->set_resource_function(
            "/outer",
            FunctionHandler([](IFrontend* frontend, const Variant& params) -> R<Variant>
            {
                return frontend->invoke("/inner", params);
            })));

        Variant params((i64)9);
        auto nested_result = frontend->invoke("/outer", params);
        lutest(nested_result.valid());
        lutest(nested_result.get().inum() == 9);

        lupanic_if_failed(frontend->set_resource_function(
            "/register-data",
            FunctionHandler([](IFrontend* frontend, const Variant& params) -> R<Variant>
            {
                RV result = frontend->set_resource_data("/created-in-handler", Variant(params));
                if(failed(result)) return result.errcode();
                return Variant();
            })));
        auto registration_result = frontend->invoke("/register-data", params);
        lutest(registration_result.valid());
        auto created_data = frontend->get_resource_data("/created-in-handler");
        lutest(created_data.valid());
        lutest(created_data.get().inum() == 9);
    }

    void self_modifying_handler_test()
    {
        Ref<IFrontend> frontend = new_frontend();
        lupanic_if_failed(frontend->set_resource_function(
            "/self-remove",
            FunctionHandler([](IFrontend* frontend, const Variant&) -> R<Variant>
            {
                RV result = frontend->remove_resource("/self-remove");
                if(failed(result)) return result.errcode();
                return Variant((i64)1);
            })));

        auto remove_result = frontend->invoke("/self-remove", Variant());
        lutest(remove_result.valid());
        lutest(remove_result.get().inum() == 1);
        lutest(frontend->get_resource_type("/self-remove") == ResourceType::null);

        lupanic_if_failed(frontend->set_resource_function(
            "/self-overwrite",
            FunctionHandler([](IFrontend* frontend, const Variant&) -> R<Variant>
            {
                RV result = frontend->set_resource_function(
                    "/self-overwrite",
                    FunctionHandler([](IFrontend*, const Variant&) -> R<Variant>
                    {
                        return Variant((i64)2);
                    }),
                    true);
                if(failed(result)) return result.errcode();
                return Variant((i64)1);
            })));

        auto first_result = frontend->invoke("/self-overwrite", Variant());
        lutest(first_result.valid());
        lutest(first_result.get().inum() == 1);
        auto second_result = frontend->invoke("/self-overwrite", Variant());
        lutest(second_result.valid());
        lutest(second_result.get().inum() == 2);
    }
}

namespace
{
    Module* const g_modules[] = { module_frontend() };

    Test::RunConfig make_run_config()
    {
        Test::RunConfig config;
        config.suite_name = "FrontendTest";
        config.modules = { g_modules, sizeof(g_modules) / sizeof(g_modules[0]) };
        return config;
    }
}

LUNA_TEST(Frontend, ResourceData) { resource_data_test(); }
LUNA_TEST(Frontend, ResourceUserdataLifetime) { resource_userdata_lifetime_test(); }
LUNA_TEST(Frontend, Invocation) { invocation_test(); }
LUNA_TEST(Frontend, NestedInvocation) { nested_invocation_test(); }
LUNA_TEST(Frontend, SelfModifyingHandler) { self_modifying_handler_test(); }

LUNA_TEST_MAIN_WITH_CONFIG(make_run_config())
