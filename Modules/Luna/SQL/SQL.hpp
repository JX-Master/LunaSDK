/*!
* This file is a portion of LunaSDK.
* For conditions of distribution and use, see the disclaimer
* and license in LICENSE.txt
*
* @file SQL.hpp
* @author JXMaster
* @date 2026/12/27
*/
#pragma once
#include <Luna/Runtime/Error.hpp>
#include <Luna/Runtime/Interface.hpp>
#include <Luna/Runtime/Module.hpp>
#include <Luna/Runtime/Ref.hpp>
#include <Luna/Runtime/Result.hpp>
#include <Luna/Runtime/Span.hpp>
#include <Luna/Runtime/String.hpp>
#include "SQL.generated.hpp"

#ifndef LUNA_SQL_API
#define LUNA_SQL_API
#endif

namespace Luna
{
    namespace SQL
    {
        //! @addtogroup SQL SQL
        //! Embedded relational SQL database operations backed by SQLite.
        //! @{

        //! The SQL module error category identifier.
        inline constexpr errcat_t ERROR_CATEGORY = make_error_category(ErrorDomain::LUNA_SDK, LunaErrorCategory::SQL);
        //! A SQL statement could not be parsed due to a syntax error.
        inline constexpr ResultCode E_SYNTAX_ERROR = make_error_code(ErrorDomain::LUNA_SDK, LunaErrorCategory::SQL, -1);
        //! A SQL constraint (PRIMARY KEY, UNIQUE, FOREIGN KEY, NOT NULL, or CHECK) was violated.
        inline constexpr ResultCode E_CONSTRAINT_VIOLATION = make_error_code(ErrorDomain::LUNA_SDK, LunaErrorCategory::SQL, -2);
        //! The database file is malformed or is not a valid SQLite database.
        inline constexpr ResultCode E_CORRUPT = make_error_code(ErrorDomain::LUNA_SDK, LunaErrorCategory::SQL, -3);
        //! A write operation was attempted on a read-only database connection or file.
        inline constexpr ResultCode E_READONLY = make_error_code(ErrorDomain::LUNA_SDK, LunaErrorCategory::SQL, -4);
        //! A value's data type did not match the column or operation requirement.
        inline constexpr ResultCode E_MISMATCH = make_error_code(ErrorDomain::LUNA_SDK, LunaErrorCategory::SQL, -5);
        //! An operation was invoked incorrectly or in an invalid state.
        inline constexpr ResultCode E_MISUSE = make_error_code(ErrorDomain::LUNA_SDK, LunaErrorCategory::SQL, -6);
        //! The database schema changed before the statement could execute.
        inline constexpr ResultCode E_SCHEMA_CHANGED = make_error_code(ErrorDomain::LUNA_SDK, LunaErrorCategory::SQL, -7);
        //! Authorization for the SQL operation was denied.
        inline constexpr ResultCode E_AUTH_DENIED = make_error_code(ErrorDomain::LUNA_SDK, LunaErrorCategory::SQL, -8);

        //! Specifies how a database file is opened.
        enum class OpenMode : u8
        {
            //! Opens an existing database in read-only mode.
            read_only,
            //! Opens an existing database for reading and writing.
            read_write,
            //! Opens a database for reading and writing, creating it if it does not exist.
            read_write_create
        };

        //! Selects the SQLite journal mode applied when opening a writable database.
        enum class JournalMode : u8
        {
            //! Keeps the database's existing or default journal mode unchanged.
            keep_default,
            //! Uses rollback journaling in DELETE mode.
            delete_mode,
            //! Uses Write-Ahead Logging (WAL) for improved concurrent reader/writer access.
            wal,
            //! Stores rollback journals in memory.
            memory
        };

        //! Selects the locking behavior when starting a transaction.
        enum class TransactionMode : u8
        {
            //! Acquires locks lazily on the first read or write statement.
            deferred,
            //! Acquires a RESERVED write lock immediately when the transaction begins.
            immediate,
            //! Acquires an EXCLUSIVE lock immediately when the transaction begins.
            exclusive
        };

        //! Dynamic storage class reported for one result column value.
        enum class ColumnType : u8
        {
            //! SQL `NULL`.
            null_value = 0,
            //! 64-bit signed integer.
            integer = 1,
            //! 64-bit IEEE floating-point number.
            real = 2,
            //! UTF-8 text string.
            text = 3,
            //! Raw binary byte sequence.
            blob = 4
        };

        //! Connection-level options applied when opening a database.
        struct DatabaseOptions
        {
            //! Maximum time in milliseconds to wait when the database is locked or busy.
            u32 busy_timeout_ms = 5000;
            //! Journal mode to apply on writable connections. Ignored for read-only connections.
            JournalMode journal_mode = JournalMode::keep_default;
            //! Whether SQLite foreign-key constraints are enforced on this connection.
            bool foreign_keys = true;
            //! Enables SQLite URI filename interpretation (for example `file:...`).
            bool allow_uri = false;
        };

        struct IDatabase;

        //! @interface IStatement
        //! Represents one compiled single SQL statement bound to an @ref IDatabase connection.
        //! @details Each statement retains a strong reference to its owning database. Calls on a
        //! statement and its owning database must be externally serialized.
        struct [[Luna::interface("{d5c3ca7a-f1bb-4521-98c7-3350626a778a}")]] IStatement : virtual Interface
        {
            //! Gets the owning database connection.
            virtual IDatabase* get_database() = 0;

            //! Checks whether this statement has not been closed.
            virtual bool is_open() = 0;

            //! Gets the highest parameter index declared in this statement.
            virtual u32 get_parameter_count() = 0;

            //! Finds the 1-based parameter index for a named parameter (for example `":id"`, `"@id"`, or `"$id"`).
            //! @param[in] name Null-terminated parameter name including its SQL prefix.
            //! @return Returns the 1-based parameter index, or @ref E_NOT_FOUND if absent.
            virtual R<u32> find_parameter(const c8* name) = 0;

            //! Binds SQL `NULL` to the 1-based parameter @p index.
            virtual RV bind_null(u32 index) = 0;

            //! Binds a signed 64-bit integer to the 1-based parameter @p index.
            virtual RV bind_i64(u32 index, i64 value) = 0;

            //! Binds a 64-bit floating-point value to the 1-based parameter @p index.
            virtual RV bind_f64(u32 index, f64 value) = 0;

            //! Binds a UTF-8 text value to the 1-based parameter @p index.
            //! @param[in] index The 1-based parameter index.
            //! @param[in] value Non-null pointer to UTF-8 bytes.
            //! @param[in] size Byte length of @p value, or @ref USIZE_MAX to use `strlen(value)`.
            //! @details The bytes are copied immediately by SQLite.
            virtual RV bind_text(u32 index, const c8* value, usize size = USIZE_MAX) = 0;

            //! Binds a raw byte sequence to the 1-based parameter @p index.
            //! @details The bytes are copied immediately by SQLite. An empty span binds a zero-length
            //! non-null BLOB rather than SQL `NULL`.
            virtual RV bind_blob(u32 index, Span<const byte_t> value) = 0;

            //! Executes the statement until either a result row is available or execution finishes.
            //! @return Returns `true` if a row is available to read, `false` when execution completes,
            //! or an error code on failure.
            virtual R<bool> step() = 0;

            //! Resets this statement so it can be executed again without losing bound parameter values.
            virtual RV reset() = 0;

            //! Resets all bound parameters on this statement back to SQL `NULL`.
            virtual RV clear_bindings() = 0;

            //! Finalizes this statement and releases its reference to the owning database.
            //! @details Calling `close()` on an already closed statement succeeds with @ref ok.
            virtual RV close() = 0;

            //! Gets the number of columns in the statement's result set.
            virtual u32 get_column_count() = 0;

            //! Gets the name of the 0-based result column @p index, or an empty string if out of range.
            virtual const c8* get_column_name(u32 index) = 0;

            //! Gets the dynamic storage class of the 0-based column @p index on the current row.
            virtual ColumnType get_column_type(u32 index) = 0;

            //! Returns whether the 0-based column @p index is SQL `NULL` on the current row.
            virtual bool is_column_null(u32 index) = 0;

            //! Reads the 0-based column @p index on the current row as a signed 64-bit integer.
            virtual i64 get_column_i64(u32 index) = 0;

            //! Reads the 0-based column @p index on the current row as a 64-bit floating-point number.
            virtual f64 get_column_f64(u32 index) = 0;

            //! Reads the 0-based column @p index on the current row as a UTF-8 byte span.
            //! @details The returned span borrows internal SQLite storage and remains valid only until
            //! the next `step()`, `reset()`, `close()`, or column conversion on this statement.
            virtual Span<const c8> get_column_text(u32 index) = 0;

            //! Reads the 0-based column @p index on the current row as a raw byte span.
            //! @details The returned span borrows internal SQLite storage and remains valid only until
            //! the next `step()`, `reset()`, `close()`, or column conversion on this statement.
            virtual Span<const byte_t> get_column_blob(u32 index) = 0;

            //! Convenience wrapper that resolves a named parameter and binds SQL `NULL`.
            RV bind_named_null(const c8* name)
            {
                auto index = find_parameter(name);
                if(failed(index)) return index.errcode();
                return bind_null(index.get());
            }

            //! Convenience wrapper that resolves a named parameter and binds a 64-bit integer.
            RV bind_named_i64(const c8* name, i64 value)
            {
                auto index = find_parameter(name);
                if(failed(index)) return index.errcode();
                return bind_i64(index.get(), value);
            }

            //! Convenience wrapper that resolves a named parameter and binds a 64-bit float.
            RV bind_named_f64(const c8* name, f64 value)
            {
                auto index = find_parameter(name);
                if(failed(index)) return index.errcode();
                return bind_f64(index.get(), value);
            }

            //! Convenience wrapper that resolves a named parameter and binds a UTF-8 text string.
            RV bind_named_text(const c8* name, const c8* value, usize size = USIZE_MAX)
            {
                auto index = find_parameter(name);
                if(failed(index)) return index.errcode();
                return bind_text(index.get(), value, size);
            }

            //! Convenience wrapper that resolves a named parameter and binds a raw BLOB.
            RV bind_named_blob(const c8* name, Span<const byte_t> value)
            {
                auto index = find_parameter(name);
                if(failed(index)) return index.errcode();
                return bind_blob(index.get(), value);
            }
        };

        //! @interface IDatabase
        //! Represents one SQLite database connection.
        //! @details Serialize all operations on a single connection and its statements externally.
        //! Independent connections opened against the same WAL-mode file may be used concurrently across threads.
        struct [[Luna::interface("{04c92fc3-a008-46a8-869a-469d1966f034}")]] IDatabase : virtual Interface
        {
            //! Checks whether this connection is still open.
            virtual bool is_open() = 0;

            //! Executes one or more SQL statements without returning result rows.
            //! @param[in] sql Null-terminated UTF-8 SQL text containing one or more statements.
            virtual RV execute(const c8* sql) = 0;

            //! Compiles strictly one SQL statement into a reusable @ref IStatement.
            //! @param[in] sql UTF-8 SQL text containing a single statement.
            //! @param[in] sql_size Byte length of @p sql, or @ref USIZE_MAX to use `strlen(sql)`.
            //! @details Empty, comment-only, oversized, and multi-statement inputs fail with @ref E_BAD_ARGUMENTS
            //! or @ref E_DATA_TOO_BIG.
            virtual R<Ref<IStatement>> prepare(const c8* sql, usize sql_size = USIZE_MAX) = 0;

            //! Starts a transaction on this connection.
            virtual RV begin_transaction(TransactionMode mode = TransactionMode::deferred) = 0;

            //! Commits the active transaction.
            virtual RV commit() = 0;

            //! Rolls back the active transaction.
            virtual RV rollback() = 0;

            //! Creates a named savepoint inside or starting a transaction.
            //! @param[in] name ASCII identifier matching `[A-Za-z_][A-Za-z0-9_]*` (length <= 128).
            virtual RV savepoint(const c8* name) = 0;

            //! Releases (commits) a previously created savepoint.
            //! @param[in] name ASCII identifier matching `[A-Za-z_][A-Za-z0-9_]*` (length <= 128).
            virtual RV release_savepoint(const c8* name) = 0;

            //! Rolls back changes made since the named savepoint without releasing it.
            //! @param[in] name ASCII identifier matching `[A-Za-z_][A-Za-z0-9_]*` (length <= 128).
            virtual RV rollback_to_savepoint(const c8* name) = 0;

            //! Returns whether this connection is currently inside an explicit transaction.
            virtual bool is_in_transaction() = 0;

            //! Gets the rowid of the most recent successful INSERT on this connection.
            virtual i64 get_last_insert_rowid() = 0;

            //! Gets the number of rows modified by the most recent INSERT, UPDATE, or DELETE on this connection.
            virtual i64 get_changes() = 0;

            //! Performs a consistent online backup of this database's `main` schema into @p destination.
            //! @param[in] destination A distinct, open, writable database connection.
            virtual RV backup_to(IDatabase* destination) = 0;

            //! Closes this database connection.
            //! @details Returns @ref E_BUSY if any unclosed @ref IStatement still references this connection.
            //! Closing an already closed connection succeeds with @ref ok.
            virtual RV close() = 0;
        };

        //! Non-copyable RAII guard for an explicit SQLite transaction.
        //! @details Automatically rolls back the transaction on destruction unless @ref commit or @ref rollback
        //! has already completed.
        class Transaction
        {
            IDatabase* m_db = nullptr;
            bool m_active = false;

            Transaction(IDatabase* db, bool active) : m_db(db), m_active(active) {}

        public:
            Transaction() = default;
            Transaction(const Transaction&) = delete;
            Transaction& operator=(const Transaction&) = delete;

            Transaction(Transaction&& rhs) noexcept : m_db(rhs.m_db), m_active(rhs.m_active)
            {
                rhs.m_db = nullptr;
                rhs.m_active = false;
            }

            Transaction& operator=(Transaction&& rhs) noexcept
            {
                if(this != &rhs)
                {
                    if(m_active && m_db) (void)m_db->rollback();
                    m_db = rhs.m_db;
                    m_active = rhs.m_active;
                    rhs.m_db = nullptr;
                    rhs.m_active = false;
                }
                return *this;
            }

            ~Transaction()
            {
                if(m_active && m_db) (void)m_db->rollback();
            }

            //! Starts a new transaction on @p db and returns a guard owning it.
            static R<Transaction> begin(IDatabase* db, TransactionMode mode = TransactionMode::deferred)
            {
                if(!db || !db->is_open()) return E_BAD_ARGUMENTS;
                RV result = db->begin_transaction(mode);
                if(failed(result)) return result.errcode();
                return Transaction(db, true);
            }

            //! Returns whether this guard currently owns an active transaction.
            bool active() const { return m_active; }

            //! Commits the transaction. Clears active state only when commit succeeds.
            RV commit()
            {
                if(!m_active || !m_db) return E_BAD_CALLING_TIME;
                RV result = m_db->commit();
                if(succeeded(result)) m_active = false;
                return result;
            }

            //! Rolls back the transaction.
            RV rollback()
            {
                if(!m_active || !m_db) return E_BAD_CALLING_TIME;
                m_active = false;
                return m_db->rollback();
            }
        };

        //! Opens a file-backed SQLite database connection.
        //! @param[in] path Null-terminated UTF-8 database file path (or URI when @ref DatabaseOptions::allow_uri is true).
        //! @param[in] mode File open mode.
        //! @param[in] options Connection options.
        LUNA_SQL_API R<Ref<IDatabase>> open_database(
            const c8* path,
            OpenMode mode = OpenMode::read_write_create,
            const DatabaseOptions& options = DatabaseOptions());

        //! Opens a private, in-memory SQLite database connection.
        //! @param[in] options Connection options. URI interpretation is ignored for in-memory databases.
        LUNA_SQL_API R<Ref<IDatabase>> open_memory_database(
            const DatabaseOptions& options = DatabaseOptions());

        //! Gets the runtime SQLite library version string (for example `"3.55.0"`).
        LUNA_SQL_API const c8* get_sqlite_version();

        //! @}
    }

    struct Module;
    //! Gets the SQL module. Initialize it before opening databases and release all
    //! database and statement objects before Runtime shutdown.
    LUNA_SQL_API Module* module_sql();
}
