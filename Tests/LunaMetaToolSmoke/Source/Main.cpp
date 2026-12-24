/*!
* This file is a portion of LunaSDK.
* For conditions of distribution and use, see the disclaimer
* and license in LICENSE.txt
*
* @file Main.cpp
* @author JXMaster
* @date 2026/12/24
*/
#include "MetaSmoke.hpp"
#include "MetaSmokeEmpty.hpp"
#include "LunaMetaToolSmoke.meta.generated.hpp"
#include <Luna/Runtime/Ref.hpp>
#include <Luna/Runtime/Reflection.hpp>
#include <Luna/Test/Main.hpp>

LUNA_TEST(LunaMetaToolSmoke, ReflectionMetadata)
{
    Luna::MetaToolSmoke::MetaSmokeStruct value;
    (void)Luna::Meta::StructMetaData<Luna::MetaToolSmoke::MetaSmokeStruct>::__guid;
    static_assert(Luna::Meta::StructMetaData<Luna::MetaToolSmoke::MetaSmokeStruct>::__properties[0].offset == 0);
    (void)Luna::Meta::EnumMetadata<Luna::MetaToolSmoke::MetaSmokeEnum>::__guid;
    static_assert(Luna::Meta::EnumMetadata<Luna::MetaToolSmoke::MetaSmokeEnum>::__options[1].value == 1);
    Luna::Meta::register_LunaMetaToolSmoke_types();

    luexpect_true(Luna::typeof<Luna::MetaToolSmoke::MetaSmokeStruct>());

    auto noncopyable_type = Luna::typeof<Luna::MetaToolSmoke::MetaSmokeNonCopyable>();
    lurequire_true(noncopyable_type);
    luexpect_false(Luna::is_type_copy_constructable(noncopyable_type));
    luexpect_false(Luna::is_type_move_constructable(noncopyable_type));
    luexpect_false(Luna::is_type_copy_assignable(noncopyable_type));
    luexpect_false(Luna::is_type_move_assignable(noncopyable_type));

    auto plain_base_type = Luna::typeof<Luna::MetaToolSmoke::MetaSmokeStructWithPlainBase>();
    lurequire_true(plain_base_type);
    luexpect_false(Luna::get_base_type(plain_base_type));

    auto reflected_base_type = Luna::typeof<Luna::MetaToolSmoke::MetaSmokeReflectedBase>();
    lurequire_true(reflected_base_type);

    auto derived_type = Luna::typeof<Luna::MetaToolSmoke::MetaSmokeDerivedStruct>();
    lurequire_true(derived_type);
    luexpect_eq(Luna::get_base_type(derived_type), reflected_base_type);

    auto boxed_type = Luna::typeof<Luna::MetaToolSmoke::MetaSmokeBoxed>();
    lurequire_true(boxed_type);
    luexpect_true(Luna::is_interface_implemented_by_type(boxed_type, Luna::Meta::InterfaceMetaData<Luna::MetaToolSmoke::IMetaSmokeInterface>::__guid));
    {
        auto boxed = Luna::new_object<Luna::MetaToolSmoke::MetaSmokeBoxed>();
        auto iface = Luna::query_interface<Luna::MetaToolSmoke::IMetaSmokeInterface>(boxed.get());
        lurequire_true(iface);
        luexpect_eq(iface->marker(), 42);
    }

    auto helper_boxed_type = Luna::typeof<Luna::MetaToolSmoke::MetaSmokeBoxedWithHelperBase>();
    lurequire_true(helper_boxed_type);
    luexpect_true(Luna::is_interface_implemented_by_type(helper_boxed_type, Luna::Meta::InterfaceMetaData<Luna::MetaToolSmoke::IMetaSmokeInterface>::__guid));
    luexpect_true(Luna::is_interface_implemented_by_type(helper_boxed_type, Luna::Meta::InterfaceMetaData<Luna::MetaToolSmoke::IMetaSmokeHelperInterface>::__guid));
    {
        auto boxed = Luna::new_object<Luna::MetaToolSmoke::MetaSmokeBoxedWithHelperBase>();
        auto iface = Luna::query_interface<Luna::MetaToolSmoke::IMetaSmokeInterface>(boxed.get());
        lurequire_true(iface);
        luexpect_eq(iface->marker(), 84);
        auto helper_iface = Luna::query_interface<Luna::MetaToolSmoke::IMetaSmokeHelperInterface>(boxed.get());
        lurequire_true(helper_iface);
        luexpect_eq(helper_iface->helper_marker(), 24);
    }

    (void)Luna::typeof<Luna::MetaToolSmoke::MetaSmokeEnum>();
    luexpect_eq(value.value, 0);
}

LUNA_TEST_MAIN()
