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
#include <Luna/Runtime/Ref.hpp>
#include <Luna/Runtime/Result.hpp>
#include <Luna/Runtime/String.hpp>
#include "SQL.generated.hpp"

#ifndef LUNA_SQL_API
#define LUNA_SQL_API
#endif

namespace Luna
{
    struct Module;
    //! Registers the SQL interfaces and SQLite backend.
    LUNA_SQL_API Module* module_sql();
}

namespace Luna::SQL
{
    //! Access policy for a UTF-8 database filename.
    enum class OpenMode : u8
    {
        read_only,      //!< Requires an existing file.
        read_write,     //!< Requires an existing writable file.
        create,         //!< Opens or creates a writable file.
    };

    //! SQLite storage class of a result column.
    enum class ValueType : u8
    {
        null_value, //!< SQL NULL or an invalid column.
        integer,    //!< Signed 64-bit integer.
        real,       //!< Double precision number.
        text,       //!< UTF-8 text.
        blob,       //!< Binary bytes.
    };

    //! @interface IStatement
    //! Prepared statement retaining its connection. Use on the connection owner thread.
    //! Bind parameters starting at one. Read zero-based columns only after step returns true.
    struct [[Luna::interface("{B8C99CFE-1FAF-4961-B9A4-A543C96B4C89}")]] IStatement : virtual Interface
    {
        //! Binds SQL NULL.
        virtual RV bind_null(i32 index) = 0;
        //! Binds a signed integer.
        virtual RV bind_integer(i32 index, i64 value) = 0;
        //! Binds a floating point value.
        virtual RV bind_real(i32 index, f64 value) = 0;
        //! Copies UTF-8 bytes. USIZE_MAX selects a null terminated string.
        virtual RV bind_text(i32 index, const c8* value, usize size = USIZE_MAX) = 0;
        //! Copies bytes, preserving an empty BLOB as distinct from NULL.
        virtual RV bind_blob(i32 index, Span<const u8> value) = 0;
        //! Returns true for a row and false at completion. Reset before reuse.
        virtual R<bool> step() = 0;
        //! Rewinds and clears bindings. Reports any error from the previous execution.
        virtual RV reset() = 0;
        //! Returns the number of result columns.
        virtual i32 column_count() = 0;
        //! Inspects the storage class before conversion.
        virtual ValueType column_type(i32 index) = 0;
        //! Converts the column to an integer.
        virtual i64 integer(i32 index) = 0;
        //! Converts the column to double precision.
        virtual f64 real(i32 index) = 0;
        //! Returns a copy of the text or an empty string for NULL.
        virtual String text(i32 index) = 0;
        //! Returns a view valid until conversion, step, reset or destruction.
        virtual Span<const u8> blob(i32 index) = 0;
    };

    //! @interface IDatabase
    //! One synchronous connection. Serialize access including all derived statements.
    struct [[Luna::interface("{2911B3F1-7428-452F-A199-C3C108FE6879}")]] IDatabase : virtual Interface
    {
        //! Executes trusted SQL, including scripts and transaction control.
        virtual RV exec(const c8* sql) = 0;
        //! Compiles a single SQL statement for parameter binding or queries.
        virtual R<Ref<IStatement>> prepare(const c8* sql) = 0;
        //! Returns the number of rows changed by the last direct write.
        virtual i64 changes() = 0;
    };

    //! Opens a file or a private in-memory database with the special filename :memory:.
    //! The connection closes when its last reference and statement are released.
    LUNA_SQL_API R<Ref<IDatabase>> open_database(const c8* filename, OpenMode mode = OpenMode::create);
}
