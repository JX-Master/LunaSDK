/*!
* This file is a portion of LunaSDK.
* For conditions of distribution and use, see the disclaimer
* and license in LICENSE.txt
*
* @file SQLImpl.hpp
* @author JXMaster
* @date 2026/12/27
*/
#pragma once
#include "../SQL.hpp"
#include <sqlite3.h>
#include "SQLImpl.generated.hpp"

namespace Luna::SQL
{
    struct [[Luna::struct("{97d65fe8-b25b-401a-8f7e-3019c4e2b618}")]] Database : IDatabase
    {
        luiimpl();
        sqlite3* m_db = nullptr;
        usize m_open_statements = 0;
        u32 m_busy_timeout_ms = 0;

        ~Database();
        RV init(const c8* path, OpenMode mode, const DatabaseOptions& options);

        bool is_open() override;
        RV execute(const c8* sql) override;
        R<Ref<IStatement>> prepare(const c8* sql, usize sql_size) override;
        RV begin_transaction(TransactionMode mode) override;
        RV commit() override;
        RV rollback() override;
        RV savepoint(const c8* name) override;
        RV release_savepoint(const c8* name) override;
        RV rollback_to_savepoint(const c8* name) override;
        bool is_in_transaction() override;
        i64 get_last_insert_rowid() override;
        i64 get_changes() override;
        RV backup_to(IDatabase* destination) override;
        RV close() override;
    };

    struct [[Luna::struct("{085e9766-75ce-4126-92eb-2d8d3e41f3fb}")]] Statement : IStatement
    {
        luiimpl();
        Ref<Database> m_db;
        sqlite3_stmt* m_stmt = nullptr;
        bool m_has_row = false;

        ~Statement();
        RV check_open() const;
        RV check_bind_index(u32 index) const;
        bool check_column_index(u32 index) const;

        IDatabase* get_database() override;
        bool is_open() override;
        u32 get_parameter_count() override;
        R<u32> find_parameter(const c8* name) override;
        RV bind_null(u32 index) override;
        RV bind_i64(u32 index, i64 value) override;
        RV bind_f64(u32 index, f64 value) override;
        RV bind_text(u32 index, const c8* value, usize size) override;
        RV bind_blob(u32 index, Span<const byte_t> value) override;
        R<bool> step() override;
        RV reset() override;
        RV clear_bindings() override;
        RV close() override;
        u32 get_column_count() override;
        const c8* get_column_name(u32 index) override;
        ColumnType get_column_type(u32 index) override;
        bool is_column_null(u32 index) override;
        i64 get_column_i64(u32 index) override;
        f64 get_column_f64(u32 index) override;
        Span<const c8> get_column_text(u32 index) override;
        Span<const byte_t> get_column_blob(u32 index) override;
    };
}
