/*!
* This file is a portion of LunaSDK.
* For conditions of distribution and use, see the disclaimer
* and license in LICENSE.txt
*
* @file EnvironmentTest.cpp
* @author JXMaster
* @date 2026/12/24
*/
#include "TestCommon.hpp"
#include <Luna/Runtime/Environment.hpp>
#include <Luna/Runtime/Guid.hpp>
#include <Luna/Runtime/String.hpp>
#include <cstring>

namespace Luna
{
    void environment_test()
    {
        // Validation.
        lutest(get_environment_variable(nullptr) == nullptr);
        lutest(get_environment_variable("") == nullptr);
        lutest(get_environment_variable("BAD=NAME") == nullptr);
        release_environment_variable_string(nullptr);
        lutest(set_environment_variable(nullptr, "v").errcode() == E_BAD_ARGUMENTS);
        lutest(set_environment_variable("", "v").errcode() == E_BAD_ARGUMENTS);
        lutest(set_environment_variable("A=B", "v").errcode() == E_BAD_ARGUMENTS);
        lutest(set_environment_variable("LUNA_TEST_VALID", nullptr).errcode() == E_BAD_ARGUMENTS);
        lutest(remove_environment_variable(nullptr).errcode() == E_BAD_ARGUMENTS);
        lutest(remove_environment_variable("").errcode() == E_BAD_ARGUMENTS);
        lutest(remove_environment_variable("A=B").errcode() == E_BAD_ARGUMENTS);

        auto id = new_uuid_v4();
        lupanic_if_failed(id);
        c8 guid[GUID_STRING_LENGTH + 1] = {};
        lupanic_if_failed(encode_guid(id.get(), guid, GUID_STRING_LENGTH));
        String name("LUNA_RUNTIME_ENV_TEST_");
        for(c8 ch : guid)
        {
            if(ch != '-') name.push_back(ch);
        }

        // Initially absent.
        lutest(get_environment_variable(name.c_str()) == nullptr);
        // Removing a missing variable succeeds.
        lupanic_if_failed(remove_environment_variable(name.c_str()));

        // Set and retrieve UTF-8 value.
        const c8* utf8_value = "hello \xE6\xB5\x8B\xE8\xAF\x95 world";
        lupanic_if_failed(set_environment_variable(name.c_str(), utf8_value));
        const c8* got = get_environment_variable(name.c_str());
        lutest(got != nullptr);
        lutest(strcmp(got, utf8_value) == 0);

        // Snapshot lifetime: overwriting must not invalidate a previously returned pointer.
        lupanic_if_failed(set_environment_variable(name.c_str(), "overwritten"));
        lutest(strcmp(got, utf8_value) == 0);
        release_environment_variable_string(got);

        // Overwrite with empty string: must return non-null "", NOT nullptr.
        lupanic_if_failed(set_environment_variable(name.c_str(), ""));
        const c8* empty_got = get_environment_variable(name.c_str());
        lutest(empty_got != nullptr);
        lutest(empty_got[0] == '\0');
        release_environment_variable_string(empty_got);

        // Remove and confirm absence.
        lupanic_if_failed(remove_environment_variable(name.c_str()));
        lutest(get_environment_variable(name.c_str()) == nullptr);
    }
}
