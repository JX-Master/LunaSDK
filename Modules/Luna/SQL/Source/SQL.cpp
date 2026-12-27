/*!
* This file is a portion of LunaSDK.
* For conditions of distribution and use, see the disclaimer
* and license in LICENSE.txt
*
* @file SQL.cpp
* @author JXMaster
* @date 2026/12/27
*/
#include <Luna/Runtime/PlatformDefines.hpp>
#define LUNA_SQL_API LUNA_EXPORT
#include "SQLImpl.hpp"
#include <Luna/Runtime/Thread.hpp>
#include <Luna/Runtime/Time.hpp>
#include <climits>
#include <cstdio>
#include <cstring>
#include "SQL.meta.generated.hpp"

namespace Luna::SQL
{
    namespace
    {
        ResultCode map_sqlite_error(int rc)
        {
            switch(rc & 0xFF)
            {
            case SQLITE_ERROR: return E_SYNTAX_ERROR;
            case SQLITE_CONSTRAINT: return E_CONSTRAINT_VIOLATION;
            case SQLITE_CORRUPT:
            case SQLITE_NOTADB: return E_CORRUPT;
            case SQLITE_READONLY: return E_READONLY;
            case SQLITE_MISMATCH: return E_MISMATCH;
            case SQLITE_MISUSE: return E_MISUSE;
            case SQLITE_SCHEMA: return E_SCHEMA_CHANGED;
            case SQLITE_AUTH: return E_AUTH_DENIED;
            case SQLITE_BUSY:
            case SQLITE_LOCKED: return E_BUSY;
            case SQLITE_NOMEM: return E_OUT_OF_MEMORY;
            case SQLITE_IOERR:
            case SQLITE_FULL:
            case SQLITE_NOLFS: return E_IO_ERROR;
            case SQLITE_PERM: return E_ACCESS_DENIED;
            case SQLITE_CANTOPEN: return E_NOT_FOUND;
            case SQLITE_TOOBIG: return E_DATA_TOO_BIG;
            case SQLITE_RANGE: return E_OUT_OF_RANGE;
            case SQLITE_INTERRUPT: return E_INTERRUPTED;
            case SQLITE_ABORT:
            case SQLITE_INTERNAL:
            case SQLITE_PROTOCOL:
            case SQLITE_FORMAT:
            default: return E_FAILURE;
            }
        }

        ResultCode sqlite_failure(int rc, sqlite3* db, const c8* fallback = nullptr)
        {
            ResultCode code = map_sqlite_error(rc);
            const c8* detail = nullptr;
            if(db) detail = sqlite3_errmsg(db);
            if(!detail || !detail[0]) detail = sqlite3_errstr(rc);
            if(!detail || !detail[0]) detail = fallback ? fallback : "Unknown SQLite error.";
            return set_error(code, "SQL: %s", detail);
        }

        bool is_ascii_whitespace(c8 ch)
        {
            return ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n' || ch == '\f' || ch == '\v';
        }

        bool is_sql_identifier_start(c8 ch)
        {
            return (ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z') || ch == '_';
        }

        bool is_sql_identifier_char(c8 ch)
        {
            return is_sql_identifier_start(ch) || (ch >= '0' && ch <= '9');
        }

        RV validate_savepoint_name(const c8* name)
        {
            if(!name || !name[0] || !is_sql_identifier_start(name[0]))
            {
                return set_error(E_BAD_ARGUMENTS,
                    "SQL: Savepoint name must start with an ASCII letter or underscore.");
            }
            usize length = 1;
            while(name[length])
            {
                if(length >= 128)
                {
                    return set_error(E_BAD_ARGUMENTS,
                        "SQL: Savepoint name must not exceed 128 bytes.");
                }
                if(!is_sql_identifier_char(name[length]))
                {
                    return set_error(E_BAD_ARGUMENTS,
                        "SQL: Savepoint name must contain only ASCII letters, digits, or underscores.");
                }
                ++length;
            }
            return ok;
        }

        bool has_trailing_sql(const c8* cursor, const c8* end)
        {
            while(cursor < end)
            {
                c8 ch = *cursor;
                if(is_ascii_whitespace(ch))
                {
                    ++cursor;
                    continue;
                }
                if(ch == '-' && cursor + 1 < end && cursor[1] == '-')
                {
                    cursor += 2;
                    while(cursor < end && *cursor != '\n') ++cursor;
                    continue;
                }
                if(ch == '/' && cursor + 1 < end && cursor[1] == '*')
                {
                    cursor += 2;
                    while(cursor + 1 < end && !(cursor[0] == '*' && cursor[1] == '/')) ++cursor;
                    if(cursor + 1 >= end) return true;
                    cursor += 2;
                    continue;
                }
                return true;
            }
            return false;
        }

        const c8* journal_mode_pragma(JournalMode mode)
        {
            switch(mode)
            {
            case JournalMode::delete_mode: return "PRAGMA journal_mode = DELETE;";
            case JournalMode::wal: return "PRAGMA journal_mode = WAL;";
            case JournalMode::memory: return "PRAGMA journal_mode = MEMORY;";
            case JournalMode::keep_default:
            default: return nullptr;
            }
        }
    }

    Database::~Database()
    {
        if(m_db)
        {
            sqlite3_close_v2(m_db);
            m_db = nullptr;
        }
    }

    RV Database::init(const c8* path, OpenMode mode, const DatabaseOptions& options)
    {
        if(!path || !path[0])
        {
            return set_error(E_BAD_ARGUMENTS, "SQL: Database path must not be empty.");
        }
        int flags = 0;
        switch(mode)
        {
        case OpenMode::read_only:
            flags = SQLITE_OPEN_READONLY;
            break;
        case OpenMode::read_write:
            flags = SQLITE_OPEN_READWRITE;
            break;
        case OpenMode::read_write_create:
            flags = SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE;
            break;
        default:
            return E_BAD_ARGUMENTS;
        }
        if(options.allow_uri) flags |= SQLITE_OPEN_URI;

        sqlite3* db = nullptr;
        int rc = sqlite3_open_v2(path, &db, flags, nullptr);
        if(rc != SQLITE_OK)
        {
            ResultCode error = sqlite_failure(rc, db, "Failed to open database.");
            if(db) sqlite3_close_v2(db);
            return error;
        }
        m_db = db;
        m_busy_timeout_ms = options.busy_timeout_ms;

        sqlite3_extended_result_codes(m_db, 1);
        int timeout_ms = options.busy_timeout_ms > (u32)INT_MAX ? INT_MAX : (int)options.busy_timeout_ms;
        rc = sqlite3_busy_timeout(m_db, timeout_ms);
        if(rc != SQLITE_OK)
        {
            ResultCode error = sqlite_failure(rc, m_db);
            sqlite3_close_v2(m_db);
            m_db = nullptr;
            return error;
        }

        RV pragma_result = execute(options.foreign_keys ? "PRAGMA foreign_keys = ON;" : "PRAGMA foreign_keys = OFF;");
        if(failed(pragma_result))
        {
            ResultCode error = pragma_result.errcode();
            sqlite3_close_v2(m_db);
            m_db = nullptr;
            return error;
        }

        if(mode != OpenMode::read_only && options.journal_mode != JournalMode::keep_default)
        {
            const c8* pragma = journal_mode_pragma(options.journal_mode);
            if(pragma)
            {
                pragma_result = execute(pragma);
                if(failed(pragma_result))
                {
                    ResultCode error = pragma_result.errcode();
                    sqlite3_close_v2(m_db);
                    m_db = nullptr;
                    return error;
                }
            }
        }
        return ok;
    }

    bool Database::is_open()
    {
        return m_db != nullptr;
    }

    RV Database::execute(const c8* sql)
    {
        if(!m_db) return E_BAD_CALLING_TIME;
        if(!sql) return E_BAD_ARGUMENTS;
        c8* errmsg = nullptr;
        int rc = sqlite3_exec(m_db, sql, nullptr, nullptr, &errmsg);
        if(rc != SQLITE_OK)
        {
            ResultCode code = map_sqlite_error(rc);
            if(errmsg && errmsg[0])
            {
                ResultCode result = set_error(code, "SQL: %s", errmsg);
                sqlite3_free(errmsg);
                return result;
            }
            if(errmsg) sqlite3_free(errmsg);
            return sqlite_failure(rc, m_db);
        }
        return ok;
    }

    R<Ref<IStatement>> Database::prepare(const c8* sql, usize sql_size)
    {
        if(!m_db) return E_BAD_CALLING_TIME;
        if(!sql) return set_error(E_BAD_ARGUMENTS, "SQL: SQL string must not be null.");
        usize length = sql_size == USIZE_MAX ? std::strlen(sql) : sql_size;
        if(length == 0)
        {
            return set_error(E_BAD_ARGUMENTS, "SQL: SQL statement must not be empty.");
        }
        if(length > (usize)INT_MAX)
        {
            return set_error(E_DATA_TOO_BIG, "SQL: SQL statement exceeds maximum length.");
        }

        sqlite3_stmt* stmt = nullptr;
        const c8* tail = nullptr;
        int rc = sqlite3_prepare_v2(m_db, sql, (int)length, &stmt, &tail);
        if(rc != SQLITE_OK)
        {
            if(stmt) sqlite3_finalize(stmt);
            return sqlite_failure(rc, m_db);
        }
        if(!stmt)
        {
            return set_error(E_BAD_ARGUMENTS, "SQL: SQL text contains no statement.");
        }
        if(tail && has_trailing_sql(tail, sql + length))
        {
            sqlite3_finalize(stmt);
            return set_error(E_BAD_ARGUMENTS, "SQL: prepare() accepts only a single SQL statement.");
        }

        auto result = new_object<Statement>();
        result->m_db = this;
        result->m_stmt = stmt;
        ++m_open_statements;
        return Ref<IStatement>(result);
    }

    RV Database::begin_transaction(TransactionMode mode)
    {
        switch(mode)
        {
        case TransactionMode::deferred: return execute("BEGIN DEFERRED TRANSACTION;");
        case TransactionMode::immediate: return execute("BEGIN IMMEDIATE TRANSACTION;");
        case TransactionMode::exclusive: return execute("BEGIN EXCLUSIVE TRANSACTION;");
        default: return E_BAD_ARGUMENTS;
        }
    }

    RV Database::commit()
    {
        return execute("COMMIT TRANSACTION;");
    }

    RV Database::rollback()
    {
        return execute("ROLLBACK TRANSACTION;");
    }

    RV Database::savepoint(const c8* name)
    {
        RV valid = validate_savepoint_name(name);
        if(failed(valid)) return valid;
        c8 buffer[160];
        std::snprintf(buffer, sizeof(buffer), "SAVEPOINT %s;", name);
        return execute(buffer);
    }

    RV Database::release_savepoint(const c8* name)
    {
        RV valid = validate_savepoint_name(name);
        if(failed(valid)) return valid;
        c8 buffer[160];
        std::snprintf(buffer, sizeof(buffer), "RELEASE SAVEPOINT %s;", name);
        return execute(buffer);
    }

    RV Database::rollback_to_savepoint(const c8* name)
    {
        RV valid = validate_savepoint_name(name);
        if(failed(valid)) return valid;
        c8 buffer[160];
        std::snprintf(buffer, sizeof(buffer), "ROLLBACK TO SAVEPOINT %s;", name);
        return execute(buffer);
    }

    bool Database::is_in_transaction()
    {
        return m_db && sqlite3_get_autocommit(m_db) == 0;
    }

    i64 Database::get_last_insert_rowid()
    {
        return m_db ? (i64)sqlite3_last_insert_rowid(m_db) : 0;
    }

    i64 Database::get_changes()
    {
        return m_db ? (i64)sqlite3_changes64(m_db) : 0;
    }

    RV Database::backup_to(IDatabase* destination)
    {
        if(!m_db) return E_BAD_CALLING_TIME;
        auto dst = cast_object<Database>(destination);
        if(!dst || !dst->m_db)
        {
            return set_error(E_BAD_ARGUMENTS, "SQL: Backup destination must be an open SQLite database.");
        }
        if(dst == this)
        {
            return set_error(E_BAD_ARGUMENTS, "SQL: Backup destination must be distinct from the source database.");
        }

        sqlite3_backup* backup = sqlite3_backup_init(dst->m_db, "main", m_db, "main");
        if(!backup)
        {
            return sqlite_failure(sqlite3_errcode(dst->m_db), dst->m_db, "Failed to initialize database backup.");
        }

        const u64 start_ticks = get_ticks();
        const f64 ticks_per_ms = get_ticks_per_second() / 1000.0;
        int rc = SQLITE_OK;
        do
        {
            rc = sqlite3_backup_step(backup, 64);
            if(rc == SQLITE_BUSY || rc == SQLITE_LOCKED)
            {
                const f64 elapsed_ms = ticks_per_ms > 0.0
                    ? (f64)(get_ticks() - start_ticks) / ticks_per_ms
                    : (f64)m_busy_timeout_ms;
                if(elapsed_ms >= (f64)m_busy_timeout_ms) break;
                sleep(10);
            }
        } while(rc == SQLITE_OK || rc == SQLITE_BUSY || rc == SQLITE_LOCKED);

        int finish_rc = sqlite3_backup_finish(backup);
        if(rc != SQLITE_DONE)
        {
            return sqlite_failure(rc, dst->m_db, "Database backup step failed.");
        }
        if(finish_rc != SQLITE_OK)
        {
            return sqlite_failure(finish_rc, dst->m_db, "Database backup failed to finalize.");
        }
        return ok;
    }

    RV Database::close()
    {
        if(!m_db) return ok;
        if(m_open_statements > 0)
        {
            return set_error(E_BUSY,
                "SQL: Cannot close database while %llu statement(s) are still open.",
                (unsigned long long)m_open_statements);
        }
        int rc = sqlite3_close(m_db);
        if(rc != SQLITE_OK)
        {
            return sqlite_failure(rc, m_db, "Failed to close database.");
        }
        m_db = nullptr;
        return ok;
    }

    Statement::~Statement()
    {
        (void)close();
    }

    RV Statement::check_open() const
    {
        if(!m_stmt || !m_db || !m_db->m_db) return E_BAD_CALLING_TIME;
        return ok;
    }

    RV Statement::check_bind_index(u32 index) const
    {
        RV open = check_open();
        if(failed(open)) return open;
        if(index == 0 || index > (u32)sqlite3_bind_parameter_count(m_stmt))
        {
            return E_OUT_OF_RANGE;
        }
        return ok;
    }

    bool Statement::check_column_index(u32 index) const
    {
        return m_stmt && m_has_row && index < (u32)sqlite3_column_count(m_stmt);
    }

    IDatabase* Statement::get_database()
    {
        return m_db.get();
    }

    bool Statement::is_open()
    {
        return m_stmt != nullptr;
    }

    u32 Statement::get_parameter_count()
    {
        return m_stmt ? (u32)sqlite3_bind_parameter_count(m_stmt) : 0;
    }

    R<u32> Statement::find_parameter(const c8* name)
    {
        RV open = check_open();
        if(failed(open)) return open.errcode();
        if(!name || !name[0]) return E_BAD_ARGUMENTS;
        int index = sqlite3_bind_parameter_index(m_stmt, name);
        if(index <= 0) return E_NOT_FOUND;
        return (u32)index;
    }

    RV Statement::bind_null(u32 index)
    {
        RV valid = check_bind_index(index);
        if(failed(valid)) return valid;
        int rc = sqlite3_bind_null(m_stmt, (int)index);
        return rc == SQLITE_OK ? ok : sqlite_failure(rc, m_db->m_db);
    }

    RV Statement::bind_i64(u32 index, i64 value)
    {
        RV valid = check_bind_index(index);
        if(failed(valid)) return valid;
        int rc = sqlite3_bind_int64(m_stmt, (int)index, (sqlite3_int64)value);
        return rc == SQLITE_OK ? ok : sqlite_failure(rc, m_db->m_db);
    }

    RV Statement::bind_f64(u32 index, f64 value)
    {
        RV valid = check_bind_index(index);
        if(failed(valid)) return valid;
        int rc = sqlite3_bind_double(m_stmt, (int)index, value);
        return rc == SQLITE_OK ? ok : sqlite_failure(rc, m_db->m_db);
    }

    RV Statement::bind_text(u32 index, const c8* value, usize size)
    {
        RV valid = check_bind_index(index);
        if(failed(valid)) return valid;
        if(!value) return E_BAD_ARGUMENTS;
        usize length = size == USIZE_MAX ? std::strlen(value) : size;
        int rc = sqlite3_bind_text64(
            m_stmt,
            (int)index,
            value,
            (sqlite3_uint64)length,
            SQLITE_TRANSIENT,
            SQLITE_UTF8);
        return rc == SQLITE_OK ? ok : sqlite_failure(rc, m_db->m_db);
    }

    RV Statement::bind_blob(u32 index, Span<const byte_t> value)
    {
        RV valid = check_bind_index(index);
        if(failed(valid)) return valid;
        static constexpr byte_t EMPTY_SENTINEL = 0;
        const void* data = value.empty() ? &EMPTY_SENTINEL : value.data();
        int rc = sqlite3_bind_blob64(
            m_stmt,
            (int)index,
            data,
            (sqlite3_uint64)value.size(),
            SQLITE_TRANSIENT);
        return rc == SQLITE_OK ? ok : sqlite_failure(rc, m_db->m_db);
    }

    R<bool> Statement::step()
    {
        RV open = check_open();
        if(failed(open)) return open.errcode();
        int rc = sqlite3_step(m_stmt);
        if(rc == SQLITE_ROW)
        {
            m_has_row = true;
            return true;
        }
        m_has_row = false;
        if(rc == SQLITE_DONE) return false;
        return sqlite_failure(rc, m_db->m_db);
    }

    RV Statement::reset()
    {
        RV open = check_open();
        if(failed(open)) return open;
        m_has_row = false;
        int rc = sqlite3_reset(m_stmt);
        return rc == SQLITE_OK ? ok : sqlite_failure(rc, m_db->m_db);
    }

    RV Statement::clear_bindings()
    {
        RV open = check_open();
        if(failed(open)) return open;
        int rc = sqlite3_clear_bindings(m_stmt);
        return rc == SQLITE_OK ? ok : sqlite_failure(rc, m_db->m_db);
    }

    RV Statement::close()
    {
        if(!m_stmt) return ok;
        m_has_row = false;
        sqlite3_finalize(m_stmt);
        m_stmt = nullptr;
        if(m_db)
        {
            luassert(m_db->m_open_statements > 0);
            --m_db->m_open_statements;
            m_db.reset();
        }
        return ok;
    }

    u32 Statement::get_column_count()
    {
        return m_stmt ? (u32)sqlite3_column_count(m_stmt) : 0;
    }

    const c8* Statement::get_column_name(u32 index)
    {
        if(!m_stmt || index >= (u32)sqlite3_column_count(m_stmt)) return "";
        const c8* name = sqlite3_column_name(m_stmt, (int)index);
        return name ? name : "";
    }

    ColumnType Statement::get_column_type(u32 index)
    {
        if(!check_column_index(index)) return ColumnType::null_value;
        switch(sqlite3_column_type(m_stmt, (int)index))
        {
        case SQLITE_INTEGER: return ColumnType::integer;
        case SQLITE_FLOAT: return ColumnType::real;
        case SQLITE_TEXT: return ColumnType::text;
        case SQLITE_BLOB: return ColumnType::blob;
        case SQLITE_NULL:
        default: return ColumnType::null_value;
        }
    }

    bool Statement::is_column_null(u32 index)
    {
        if(!check_column_index(index)) return true;
        return sqlite3_column_type(m_stmt, (int)index) == SQLITE_NULL;
    }

    i64 Statement::get_column_i64(u32 index)
    {
        if(!check_column_index(index)) return 0;
        return (i64)sqlite3_column_int64(m_stmt, (int)index);
    }

    f64 Statement::get_column_f64(u32 index)
    {
        if(!check_column_index(index)) return 0.0;
        return sqlite3_column_double(m_stmt, (int)index);
    }

    Span<const c8> Statement::get_column_text(u32 index)
    {
        if(!check_column_index(index)) return Span<const c8>();
        if(sqlite3_column_type(m_stmt, (int)index) == SQLITE_NULL) return Span<const c8>();
        const unsigned char* text = sqlite3_column_text(m_stmt, (int)index);
        int bytes = sqlite3_column_bytes(m_stmt, (int)index);
        if(!text || bytes <= 0) return Span<const c8>(nullptr, 0);
        return Span<const c8>(reinterpret_cast<const c8*>(text), (usize)bytes);
    }

    Span<const byte_t> Statement::get_column_blob(u32 index)
    {
        if(!check_column_index(index)) return Span<const byte_t>();
        if(sqlite3_column_type(m_stmt, (int)index) == SQLITE_NULL) return Span<const byte_t>();
        const void* data = sqlite3_column_blob(m_stmt, (int)index);
        int bytes = sqlite3_column_bytes(m_stmt, (int)index);
        if(!data || bytes <= 0) return Span<const byte_t>(nullptr, 0);
        return Span<const byte_t>(static_cast<const byte_t*>(data), (usize)bytes);
    }

    LUNA_SQL_API R<Ref<IDatabase>> open_database(
        const c8* path,
        OpenMode mode,
        const DatabaseOptions& options)
    {
        auto db = new_object<Database>();
        RV result = db->init(path, mode, options);
        if(failed(result)) return result.errcode();
        return Ref<IDatabase>(db);
    }

    LUNA_SQL_API R<Ref<IDatabase>> open_memory_database(const DatabaseOptions& options)
    {
        DatabaseOptions memory_options = options;
        memory_options.allow_uri = false;
        return open_database(":memory:", OpenMode::read_write_create, memory_options);
    }

    LUNA_SQL_API const c8* get_sqlite_version()
    {
        return sqlite3_libversion();
    }
}

namespace Luna
{
    struct SQLModule : Module
    {
        const c8* get_name() override { return "SQL"; }

        RV on_register() override
        {
            if(!register_error_category(SQL::ERROR_CATEGORY, "SQL") ||
                !register_error_code(SQL::E_SYNTAX_ERROR, "syntax_error", "A SQL syntax error occurred.") ||
                !register_error_code(SQL::E_CONSTRAINT_VIOLATION, "constraint_violation", "A SQL constraint was violated.") ||
                !register_error_code(SQL::E_CORRUPT, "corrupt", "The database file is malformed or not a database.") ||
                !register_error_code(SQL::E_READONLY, "readonly", "A write was attempted on a read-only database.") ||
                !register_error_code(SQL::E_MISMATCH, "mismatch", "A SQL data type mismatch occurred.") ||
                !register_error_code(SQL::E_MISUSE, "misuse", "The SQL API was used incorrectly.") ||
                !register_error_code(SQL::E_SCHEMA_CHANGED, "schema_changed", "The database schema changed.") ||
                !register_error_code(SQL::E_AUTH_DENIED, "auth_denied", "SQL authorization was denied."))
            {
                return E_ALREADY_EXISTS;
            }
            return ok;
        }

        RV on_init() override
        {
            if(sqlite3_initialize() != SQLITE_OK) return E_BAD_PLATFORM_CALL;
            Meta::register_SQL_types();
            return ok;
        }

        void on_close() override
        {
            sqlite3_shutdown();
        }
    };

    LUNA_SQL_API Module* module_sql()
    {
        static SQLModule module;
        return &module;
    }
}
