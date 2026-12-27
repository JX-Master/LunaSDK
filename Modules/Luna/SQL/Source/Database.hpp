/*!
* This file is a portion of LunaSDK.
* For conditions of distribution and use, see the disclaimer
* and license in LICENSE.txt
*
* @file Database.hpp
* @author JXMaster
* @date 2026/12/27
*/
#pragma once
#include "../SQL.hpp"
#include "Database.generated.hpp"

struct sqlite3;
struct sqlite3_stmt;
namespace Luna::SQL
{
    struct [[Luna::struct("{06CB2B2C-96AE-4624-AE87-F445D5C1ABE5}")]] Database : IDatabase
    {
        luiimpl();
        sqlite3* handle = nullptr;
        ~Database();
        RV exec(const c8* sql) override;
        R<Ref<IStatement>> prepare(const c8* sql) override;
        i64 changes() override;
    };

    struct [[Luna::struct("{24598A5E-2EF1-4813-B007-30EA58306A2A}")]] Statement : IStatement
    {
        luiimpl();
        Ref<Database> owner;
        sqlite3_stmt* stmt = nullptr;
        bool finished = false;
        ~Statement();
        RV bind_null(i32 index) override;
        RV bind_integer(i32 index, i64 value) override;
        RV bind_real(i32 index, f64 value) override;
        RV bind_text(i32 index, const c8* value, usize size) override;
        RV bind_blob(i32 index, Span<const u8> value) override;
        R<bool> step() override;
        RV reset() override;
        i32 column_count() override;
        ValueType column_type(i32 index) override;
        i64 integer(i32 index) override;
        f64 real(i32 index) override;
        String text(i32 index) override;
        Span<const u8> blob(i32 index) override;
    };
}
