The `SQL` module provides an embedded, ACID-compliant relational SQL database backed by SQLite. It supports parameterized queries, foreign-key enforcement, explicit and RAII transactions, named savepoints, Write-Ahead Logging (WAL), and consistent online backups without requiring an external database server or a system SQLite installation.

SQLite is downloaded as a pinned source SDK into `SDKs` by setup and compiled statically by LunaBuild. The public API is declared in `Luna/SQL/SQL.hpp` and contains no SQLite headers or native types.

## Concepts

A **database connection** is an `IDatabase` object returned by `open_database` or `open_memory_database`. It owns the underlying SQLite connection and provides DDL/batch execution (`execute`), single-statement compilation (`prepare`), transaction and savepoint control, row-change statistics, and online backup (`backup_to`).

A **prepared statement** is an `IStatement` object representing strictly one compiled SQL statement. It retains a strong reference to its owning `IDatabase`, preventing the database from being destroyed while the statement is alive. Parameters use 1-based indexing (with inline named-parameter helpers such as `bind_named_i64`). Result columns use 0-based indexing and report their dynamic storage class via `ColumnType`.

A **transaction guard** (`Transaction`) is a non-copyable, movable stack RAII helper. It begins a transaction via `Transaction::begin` and automatically rolls back on destruction unless `commit()` or `rollback()` has already completed.

**Connection options** (`DatabaseOptions`) configure `busy_timeout_ms`, `journal_mode` (`keep_default`, `delete_mode`, `wal`, `memory`), `foreign_keys` (enabled by default), and `allow_uri`.

**Storage classes and empty values**:
- `ColumnType::null_value` maps to SQL `NULL`.
- `ColumnType::integer` stores signed 64-bit integers (`i64`). Store unsigned 64-bit identifiers such as GUIDs as 16-byte `BLOB` values rather than splitting them into signed integers.
- `ColumnType::real` stores 64-bit IEEE floating-point numbers (`f64`).
- `ColumnType::text` stores UTF-8 strings (`Span<const c8>`).
- `ColumnType::blob` stores raw binary bytes (`Span<const byte_t>`). Empty non-null spans bind as zero-length `BLOB` values rather than SQL `NULL`.

## Programming guide

### Build and initialization

Run `setup.bat` on Windows or `setup.sh` on macOS to install the pinned SQLite source SDK under `SDKs`. Declare `DependsOn("Runtime", "SQL")` in your LunaBuild target, include `<Luna/SQL/SQL.hpp>`, and register `module_sql()` before calling `init_modules()`.

```cpp
lupanic_if_failed(Luna::init());
lupanic_if_failed(Luna::add_modules({Luna::module_sql()}));
lupanic_if_failed(Luna::init_modules());
```

### Opening connections and configuring options

Use `open_database(path, mode, options)` for file-backed databases or `open_memory_database(options)` for private in-memory databases. `OpenMode::read_only` opens an existing database without write access; `OpenMode::read_write_create` creates the file if missing.

Extended SQLite result codes are enabled automatically. On writable connections, `foreign_keys` and `journal_mode` pragmas are applied during open.

### Executing statements and binding parameters

- Use `IDatabase::execute(sql)` for DDL, pragmas, and multi-statement scripts that return no rows.
- Use `IDatabase::prepare(sql)` for parameterized queries and reusable DML statements. `prepare()` enforces strictly one statement; null, empty, comment-only, oversized, and multi-statement strings return explicit errors.
- Bind parameters with 1-based indices (`bind_null`, `bind_i64`, `bind_f64`, `bind_text`, `bind_blob`) or named helpers (`bind_named_*`). Bound text and BLOB buffers are copied immediately by SQLite.
- Call `step()` repeatedly until it returns `false`. When `step()` returns `true`, read columns with 0-based getters. Returned `Span` values from `get_column_text` and `get_column_blob` borrow internal SQLite memory and remain valid only until the next `step()`, `reset()`, `close()`, or type conversion on that column.
- Reuse a compiled statement with `reset()`, optionally followed by `clear_bindings()`.

### Transactions and savepoints

Prefer `SQL::Transaction::begin(db, mode)` so early returns roll back uncommitted work automatically. When calling `commit()`, the active flag is cleared only on success.

Use `savepoint(name)`, `rollback_to_savepoint(name)`, and `release_savepoint(name)` for nested rollback scopes. Savepoint names must be ASCII identifiers matching `[A-Za-z_][A-Za-z0-9_]*` with length at most 128 bytes.

### Concurrency and online backup

Serialize all calls on a single `IDatabase` instance and its `IStatement` objects externally. To access the same file concurrently from multiple threads, open separate `IDatabase` connections with `JournalMode::wal` and an appropriate `busy_timeout_ms`.

Use `source->backup_to(destination)` to copy the `main` database consistently into another open, distinct, writable connection (file-backed or in-memory). The backup runs in bounded page steps and retries `SQLITE_BUSY` / `SQLITE_LOCKED` within the source connection's `busy_timeout_ms`.

### Error handling

Module errors belong to `Luna::SQL::ERROR_CATEGORY` (diagnostic name `"SQL"`). Common SQLite errors map to:
- `E_SYNTAX_ERROR` — invalid SQL syntax
- `E_CONSTRAINT_VIOLATION` — `PRIMARY KEY`, `UNIQUE`, `FOREIGN KEY`, `NOT NULL`, or `CHECK` failure
- `E_CORRUPT` — malformed or non-SQLite database file
- `E_READONLY` — write attempted on a read-only connection
- `E_MISMATCH`, `E_MISUSE`, `E_SCHEMA_CHANGED`, `E_AUTH_DENIED`
- Common `Luna` codes such as `E_BUSY`, `E_IO_ERROR`, `E_OUT_OF_MEMORY`, `E_ACCESS_DENIED`, `E_NOT_FOUND`, `E_DATA_TOO_BIG`, `E_OUT_OF_RANGE`, and `E_INTERRUPTED`

Use `unwrap_errcode` when comparing returned error codes, and `explain(result.errcode())` to inspect the underlying SQLite diagnostic message.

### Shutdown

Close or release every `IStatement` before calling `IDatabase::close()`. Closing a connection with live statements returns `E_BUSY`. Release all SQL objects before `Luna::close()`.

## Code example

```cpp
#include <Luna/Runtime/Module.hpp>
#include <Luna/Runtime/Runtime.hpp>
#include <Luna/SQL/SQL.hpp>

using namespace Luna;
using namespace Luna::SQL;

RV run_sql_example(const c8* db_path, const c8* backup_path)
{
    lutry
    {
        DatabaseOptions options;
        options.journal_mode = JournalMode::wal;
        options.foreign_keys = true;
        options.busy_timeout_ms = 5000;

        lulet(db, open_database(db_path, OpenMode::read_write_create, options));
        luexp(db->execute(
            "CREATE TABLE IF NOT EXISTS notes ("
            "id INTEGER PRIMARY KEY AUTOINCREMENT,"
            "title TEXT NOT NULL,"
            "body TEXT NULL"
            ");"));

        {
            lulet(tx, Transaction::begin(db.get(), TransactionMode::immediate));
            lulet(insert_stmt, db->prepare("INSERT INTO notes (title, body) VALUES (:title, :body);"));
            luexp(insert_stmt->bind_named_text(":title", "Opening Checklist"));
            luexp(insert_stmt->bind_named_null(":body"));
            lulet(has_row, insert_stmt->step());
            (void)has_row;
            luexp(insert_stmt->close());
            luexp(tx.commit());
        }

        lulet(query_stmt, db->prepare("SELECT id, title FROM notes ORDER BY id ASC;"));
        while(true)
        {
            lulet(has_row, query_stmt->step());
            if(!has_row) break;
            i64 id = query_stmt->get_column_i64(0);
            Span<const c8> title = query_stmt->get_column_text(1);
            (void)id;
            (void)title;
        }
        luexp(query_stmt->close());

        lulet(backup_db, open_database(backup_path, OpenMode::read_write_create));
        luexp(db->backup_to(backup_db.get()));
        luexp(backup_db->close());
        luexp(db->close());
    }
    lucatchret;
    return ok;
}
```
