The SQL module opens embedded SQLite databases without a server. A connection owns transaction state. [[SQL Statements]] bind application values and read rows. [[SQL Transactions]] group related writes on one connection.

## Concepts

An `SQL::IDatabase` is a synchronous reference-counted connection. An application can create independent connections to one file. A prepared statement retains its connection until released. Serialize all activity on a connection, including statement access, or give one worker exclusive use of it.

## Programming guide

### Build and initialize

Include `<Luna/SQL/SQL.hpp>` and `<Luna/Runtime/Module.hpp>`. After Runtime initialization register `Luna::module_sql()` using `add_modules` and call `init_modules`. Check both results.

### Choose an open mode

Pass a UTF-8 filename to `SQL::open_database`. Create parent directories first. The default `OpenMode::create` opens an existing database or creates a new one. Use `read_write` to require an existing writable database and `read_only` to prevent writes. The filename `:memory:` creates a private temporary database. Check the returned `R<Ref<IDatabase>>` before use.

Foreign keys and SQLite defensive mode are enabled. Trusted schema and loadable extensions are disabled. Define your schema and check its version in the application. Release results, statements and connections before shutdown or file replacement.