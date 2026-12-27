## Status
Approved.

## Last updated
2026/12/27

## Background
LunaSDK applications need an embedded, ACID-compliant relational SQL database without requiring external database servers or system SQLite installations. Applications such as local POS terminals, asset tools, and desktop editors benefit from parameterized queries, foreign-key enforcement, transactions, savepoints, WAL concurrency, and consistent online backups.

Consistent with LunaSDK's third-party dependency strategy (used by `Zip` and `TLS`), third-party C library sources must not be committed into the LunaSDK repository and third-party headers must remain completely hidden from LunaSDK's public API.

## Decision
Introduce a `SQL` module (`Modules/Luna/SQL`, namespace `Luna::SQL`) depending only on `Runtime` and a pinned SQLite source SDK target (`sqlite`).

### Third-party dependency integration
- Pin upstream `sqlite-autoconf-3550000` (SQLite 3.55.0) in `Tools/LunaSetup/SourceSdks.json`:
  - URL: `https://www.sqlite.org/2026/sqlite-autoconf-3550000.tar.gz`
  - SHA-256: `1d9c4569215c99f8e8e1c4a8aa405a89105de45bb1ce010a6bfba9dfa74049e8`
- Download and verify the archive via `setup.bat` / `setup.sh` into the ignored `SDKs/sqlite-autoconf-3550000` directory. Do not commit SQLite source code to Git.
- Declare `SQLiteTargetRules` (`Kind = BuildTargetKind.StaticLibrary`) in `ThirdParty.Target.cs`, compiling `sqlite3.c` statically even in shared-module builds.
- Compile SQLite with explicit, deterministic flags:
  - `SQLITE_THREADSAFE=1` (serialized library safety for concurrent independent connections across threads)
  - `SQLITE_DEFAULT_FOREIGN_KEYS=1` (foreign-key enforcement enabled by default)
  - `SQLITE_DQS=0` (disallow double-quoted string literals to catch identifier mistakes)
  - `SQLITE_USE_URI=1` (enable URI filename support when requested by the caller)
  - `SQLITE_ENABLE_FTS5` (built-in full-text search)
  - `SQLITE_OMIT_DEPRECATED` (exclude deprecated SQLite APIs)
  - `SQLITE_DEFAULT_MEMSTATUS=0` (avoid global mutex contention on memory statistics)

### Error handling
Allocate permanent category ID `LunaErrorCategory::SQL = 10` in `Modules/Luna/Runtime/Error.hpp` (domain `ErrorDomain::LUNA_SDK`). Expose `Luna::SQL::ERROR_CATEGORY` and static `ResultCode` constants (`E_SYNTAX_ERROR`, `E_CONSTRAINT_VIOLATION`, `E_CORRUPT`, `E_READONLY`, `E_MISMATCH`, `E_MISUSE`, `E_SCHEMA_CHANGED`, `E_AUTH_DENIED`) in `Modules/Luna/SQL/SQL.hpp`. Register their diagnostic metadata in `SQLModule::on_register()`.

Enable SQLite extended result codes on every connection. Map primary SQLite error codes to `Luna::SQL` or common `Luna` result codes (such as `E_BUSY`, `E_IO_ERROR`, `E_OUT_OF_MEMORY`, `E_ACCESS_DENIED`, `E_NOT_FOUND`, `E_DATA_TOO_BIG`, `E_OUT_OF_RANGE`, `E_INTERRUPTED`) and attach SQLite's diagnostic message via `set_error`.

### Public API and contracts
Declare the public interface in `Modules/Luna/SQL/SQL.hpp` without exposing `<sqlite3.h>` types:
- Enumerations: `OpenMode`, `JournalMode`, `TransactionMode`, `ColumnType`.
- `DatabaseOptions`: `busy_timeout_ms` (default `5000`), `journal_mode` (default `JournalMode::keep_default`), `foreign_keys` (default `true`), `allow_uri` (default `false`).
- `IDatabase`: `is_open`, `execute` (multi-statement SQL without result rows), `prepare` (strictly single-statement SQL), `begin_transaction`, `commit`, `rollback`, `savepoint`, `release_savepoint`, `rollback_to_savepoint`, `is_in_transaction`, `get_last_insert_rowid`, `get_changes`, `backup_to` (consistent online backup via `sqlite3_backup_*`), and `close`.
- `IStatement`: `get_database`, `is_open`, `get_parameter_count`, `find_parameter`, 1-based indexed parameter binding (`bind_null`, `bind_i64`, `bind_f64`, `bind_text`, `bind_blob`), inline named-parameter convenience wrappers, `step`, `reset`, `clear_bindings`, `close`, and 0-based column accessors (`get_column_count`, `get_column_name`, `get_column_type`, `is_column_null`, `get_column_i64`, `get_column_f64`, `get_column_text`, `get_column_blob`).
- `Transaction`: non-copyable, movable stack RAII guard that automatically rolls back an active transaction on destruction unless explicitly committed or rolled back.
- Module entry points: `open_database`, `open_memory_database`, `get_sqlite_version`, and `module_sql()`.

### Ownership, validation, and threading
- Each `IStatement` retains a strong `Ref<IDatabase>` to its owning connection so the database cannot be destroyed while statements remain alive.
- `IDatabase::close()` returns `E_BUSY` while any unclosed `IStatement` references that connection; it is idempotent when already closed.
- Calls on any single `IDatabase` instance and its `IStatement` objects must be externally serialized. Independent `IDatabase` connections opened against the same WAL-mode database may be used concurrently across threads.
- `IDatabase::prepare()` rejects null, empty, comment/whitespace-only, oversized (`> INT_MAX`), and multi-statement SQL strings with explicit errors.
- `bind_text` and `bind_blob` copy bound buffers via `SQLITE_TRANSIENT`. Empty non-null BLOBs bind a zero-length non-null sentinel pointer so SQLite stores an empty `BLOB` rather than `NULL`.
- `savepoint`, `release_savepoint`, and `rollback_to_savepoint` validate savepoint names as ASCII `[A-Za-z_][A-Za-z0-9_]*` (length `<= 128`) before issuing SQL to prevent SQL injection.
- `backup_to` validates distinct open `Database` instances using `cast_object<Database>` (no RTTI), steps pages while honoring `SQLITE_BUSY` / `SQLITE_LOCKED` within the source `busy_timeout_ms`, and always finalizes the backup handle.

## Impact
Applications gain an embedded, portable, ACID-compliant SQL engine across LunaSDK platforms with zero system SQLite dependencies and strict ABI isolation from SQLite internals.

`Modules/Luna/Runtime/Error.hpp` permanently reserves `LunaErrorCategory::SQL = 10`. `ThirdParty.Target.cs` adds the static `sqlite` library target, and `Tools/LunaSetup/SourceSdks.json` pins `sqlite-autoconf-3550000`. Consumers link `SQL` (and initialize `module_sql()`), which initializes and shuts down SQLite cleanly with the module lifecycle.

Because `IDatabase` exposes SQLite semantics directly rather than a lowest-common-denominator multi-engine abstraction, applications targeting remote SQL servers (such as MySQL or PostgreSQL) use separate client layers.

## Alternatives considered
### Expose `sqlite3.h` directly to consumers
Exposing SQLite's C API would couple application code to SQLite handle lifetimes, error-code conventions, `SQLITE_TRANSIENT` pitfalls, and C header pollution, and would prevent replacing or upgrading compilation flags centrally.

### Vendor `sqlite3.c` and `sqlite3.h` into Git
Checking multi-megabyte generated C amalgamation files into Git bloats repository history and diverges from the existing `SourceSdks.json` setup pipeline already used for `libzip`, `zlib`, and `mbedtls`.

### Build a generic multi-backend SQL driver abstraction upfront
Abstracting across embedded SQLite and network SQL databases (PostgreSQL/MySQL) without a second backend requirement would introduce unnecessary indirection, hide useful SQLite capabilities (such as WAL and online `sqlite3_backup_*`), and complicate error and type mapping.

## Version history
* **2026/12/27** Proposed and approved. Introduced `Luna::SQL` backed by pinned `sqlite-autoconf-3550000` (SQLite 3.55.0).
