/*!
* This file is a portion of LunaSDK.
* For conditions of distribution and use, see the disclaimer
* and license in LICENSE.txt
*
* @file Database.cpp
* @author JXMaster
* @date 2026/12/27
*/
#include <Luna/Runtime/PlatformDefines.hpp>
#define LUNA_SQL_API LUNA_EXPORT
#include "Database.hpp"
#include "SQL.meta.generated.hpp"
#include <Luna/Runtime/Module.hpp>
#include <sqlite3.h>

namespace Luna
{
    struct SQLModule : Module
    {
        const c8* get_name() override { return "SQL"; }
        RV on_init() override
        {
            Meta::register_SQL_types();
            return ok;
        }
    };

    LUNA_SQL_API Module* module_sql()
    {
        static SQLModule module;
        return &module;
    }
}

namespace Luna::SQL
{
    static ResultCode translate(int code)
    {
        switch(code & 255)
        {
        case SQLITE_BUSY:
        case SQLITE_LOCKED: return E_BUSY;
        case SQLITE_RANGE:
        case SQLITE_MISUSE: return E_BAD_ARGUMENTS;
        case SQLITE_READONLY:
        case SQLITE_PERM: return E_ACCESS_DENIED;
        case SQLITE_CANTOPEN:
        case SQLITE_FULL:
        case SQLITE_IOERR: return E_IO_ERROR;
        default: return E_BAD_DATA;
        }
    }

    static RV status(int code)
    {
        if(code == SQLITE_OK) return ok;
        return set_error(translate(code), "SQLite %d: %s", code, sqlite3_errstr(code));
    }

    Database::~Database()
    {
        if(handle) sqlite3_close_v2(handle);
    }

    LUNA_SQL_API R<Ref<IDatabase>> open_database(const c8* filename, OpenMode mode)
    {
        if(!filename || !*filename) return E_BAD_ARGUMENTS;
        int flags;
        switch(mode)
        {
        case OpenMode::read_only: flags = SQLITE_OPEN_READONLY; break;
        case OpenMode::read_write: flags = SQLITE_OPEN_READWRITE; break;
        case OpenMode::create: flags = SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE; break;
        default: return E_BAD_ARGUMENTS;
        }
        auto db = new_object<Database>();
        lutry
        {
            luexp(status(sqlite3_open_v2(filename, &db->handle, flags, nullptr)));
            if(mode != OpenMode::read_only && sqlite3_db_readonly(db->handle, "main")) return E_ACCESS_DENIED;
            luexp(status(sqlite3_db_config(db->handle, SQLITE_DBCONFIG_DEFENSIVE, 1, nullptr)));
            luexp(db->exec("PRAGMA trusted_schema=OFF; PRAGMA foreign_keys=ON;"));
        }
        lucatchret;
        return Ref<IDatabase>(db);
    }

    RV Database::exec(const c8* sql)
    {
        if(!sql) return E_BAD_ARGUMENTS;
        return status(sqlite3_exec(handle, sql, nullptr, nullptr, nullptr));
    }

    i64 Database::changes() { return sqlite3_changes64(handle); }

    R<Ref<IStatement>> Database::prepare(const c8* sql)
    {
        if(!sql) return E_BAD_ARGUMENTS;
        auto s = new_object<Statement>();
        s->owner = this;
        const char* tail = nullptr;
        int rc = sqlite3_prepare_v2(handle, sql, -1, &s->stmt, &tail);
        if(rc != SQLITE_OK) return translate(rc);
        if(!s->stmt || tail[strspn(tail, " \t\r\n")]) return E_BAD_ARGUMENTS;
        return Ref<IStatement>(s);
    }

    Statement::~Statement() { sqlite3_finalize(stmt); }
    RV Statement::bind_null(i32 i) { return status(sqlite3_bind_null(stmt, i)); }
    RV Statement::bind_integer(i32 i, i64 v) { return status(sqlite3_bind_int64(stmt, i, v)); }
    RV Statement::bind_real(i32 i, f64 v) { return status(sqlite3_bind_double(stmt, i, v)); }

    RV Statement::bind_text(i32 i, const c8* v, usize size)
    {
        if(!v) return E_BAD_ARGUMENTS;
        return status(sqlite3_bind_text64(stmt, i, v, size == USIZE_MAX ? strlen(v) : size, SQLITE_TRANSIENT, SQLITE_UTF8));
    }

    RV Statement::bind_blob(i32 i, Span<const u8> v)
    {
        if(v.empty()) return status(sqlite3_bind_zeroblob(stmt, i, 0));
        if(!v.data()) return E_BAD_ARGUMENTS;
        return status(sqlite3_bind_blob64(stmt, i, v.data(), v.size(), SQLITE_TRANSIENT));
    }

    R<bool> Statement::step()
    {
        if(finished) return E_BAD_CALLING_TIME;
        int rc = sqlite3_step(stmt);
        if(rc == SQLITE_ROW) return true;
        finished = true;
        if(rc == SQLITE_DONE) return false;
        return set_error(translate(rc), "SQLite step %d: %s", rc, sqlite3_errstr(rc));
    }

    RV Statement::reset()
    {
        finished = false;
        int rc = sqlite3_reset(stmt);
        int cleared = sqlite3_clear_bindings(stmt);
        return status(rc == SQLITE_OK ? cleared : rc);
    }

    i32 Statement::column_count() { return sqlite3_column_count(stmt); }
    ValueType Statement::column_type(i32 i)
    {
        if(i < 0 || i >= sqlite3_data_count(stmt)) return ValueType::null_value;
        switch(sqlite3_column_type(stmt, i))
        {
        case SQLITE_INTEGER: return ValueType::integer;
        case SQLITE_FLOAT: return ValueType::real;
        case SQLITE_TEXT: return ValueType::text;
        case SQLITE_BLOB: return ValueType::blob;
        default: return ValueType::null_value;
        }
    }
    i64 Statement::integer(i32 i) { return sqlite3_column_int64(stmt, i); }
    f64 Statement::real(i32 i) { return sqlite3_column_double(stmt, i); }
    String Statement::text(i32 i)
    {
        auto p = (const c8*)sqlite3_column_text(stmt, i);
        return p ? String(p, (usize)sqlite3_column_bytes(stmt, i)) : String();
    }
    Span<const u8> Statement::blob(i32 i)
    {
        auto p = (const u8*)sqlite3_column_blob(stmt, i);
        return {p, (usize)sqlite3_column_bytes(stmt, i)};
    }
}
