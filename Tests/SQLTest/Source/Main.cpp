/*!
* This file is a portion of LunaSDK.
* For conditions of distribution and use, see the disclaimer
* and license in LICENSE.txt
*
* @file Main.cpp
* @author JXMaster
* @date 2026/12/27
*/
#include <Luna/Runtime/File.hpp>
#include <Luna/Runtime/Module.hpp>
#include <Luna/Runtime/Path.hpp>
#include <Luna/Runtime/Runtime.hpp>
#include <Luna/Runtime/Time.hpp>
#include <Luna/SQL/SQL.hpp>
#include <Luna/Test/Test.hpp>
#include <cmath>
#include <cstdio>
#include <cstring>

using namespace Luna;
using namespace Luna::SQL;

namespace
{
    template <typename _Ty>
    _Ty must(R<_Ty> result)
    {
        lupanic_if_failed(result);
        return move(result.get());
    }

    Path make_temp_dir(const c8* prefix)
    {
        const c8* cwd = get_current_dir();
        Path dir(cwd);
        release_current_dir(cwd);
        c8 name[128];
        std::snprintf(name, sizeof(name), "%s_%llu", prefix, (unsigned long long)get_ticks());
        dir.push_back(name);
        String encoded = dir.encode();
        RV created = create_dir(encoded.c_str());
        if(failed(created) && unwrap_errcode(created.errcode()) != E_ALREADY_EXISTS)
        {
            lupanic_if_failed(created);
        }
        return dir;
    }

    void remove_file_quiet(const Path& path)
    {
        String encoded = path.encode();
        (void)delete_file(encoded.c_str());
    }

    void remove_sqlite_files(const Path& db_path)
    {
        remove_file_quiet(db_path);
        Path wal_path = db_path;
        wal_path.append_extension("wal");
        String wal = db_path.encode();
        wal.append("-wal");
        (void)delete_file(wal.c_str());
        String shm = db_path.encode();
        shm.append("-shm");
        (void)delete_file(shm.c_str());
    }

    Path child_path(const Path& dir, const c8* name)
    {
        Path path = dir;
        path.push_back(name);
        return path;
    }

    struct TempDirGuard
    {
        Path dir;
        Vector<Path> db_files;
        Vector<Path> extra_files;

        ~TempDirGuard()
        {
            for(const Path& db : db_files) remove_sqlite_files(db);
            for(const Path& file : extra_files) remove_file_quiet(file);
            String encoded = dir.encode();
            (void)delete_file(encoded.c_str());
        }
    };

    Module* const g_sql_modules[] = { module_sql() };

    Test::RunConfig make_sql_run_config()
    {
        Test::RunConfig config;
        config.suite_name = "SQLTest";
        config.modules = { g_sql_modules, sizeof(g_sql_modules) / sizeof(g_sql_modules[0]) };
        return config;
    }
}

LUNA_TEST(SQL, MemoryCRUDAndTypes)
{
    auto db = must(open_memory_database());
    luassert_always(db->is_open());

    lupanic_if_failed(db->execute(
        "CREATE TABLE items ("
        "id INTEGER PRIMARY KEY AUTOINCREMENT,"
        "guid BLOB NOT NULL UNIQUE,"
        "name TEXT NOT NULL,"
        "qty INTEGER NOT NULL,"
        "ratio REAL NOT NULL,"
        "note TEXT NULL,"
        "payload BLOB NULL"
        ");"));

    auto insert_stmt = must(db->prepare(
        "INSERT INTO items (guid, name, qty, ratio, note, payload) "
        "VALUES (:guid, :name, :qty, :ratio, :note, :payload);"));
    luassert_always(insert_stmt->is_open());
    luassert_always(insert_stmt->get_database() == db.get());
    luassert_always(insert_stmt->get_parameter_count() == 6);
    luexpect_err(insert_stmt->find_parameter(":missing"), E_NOT_FOUND);

    // Row 1: UTF-8 text, INT64_MAX, non-empty 16-byte GUID blob, NULL note & payload.
    const byte_t guid1[16] = {
        0x01, 0x23, 0x45, 0x67, 0x89, 0xAB, 0xCD, 0xEF,
        0xFE, 0xDC, 0xBA, 0x98, 0x76, 0x54, 0x32, 0x10
    };
    const c8* utf8_name = "\xE8\x8E\xAB\xE5\x90\x89\xE6\x89\x98"; // "莫吉托"
    lupanic_if_failed(insert_stmt->bind_named_blob(":guid", Span<const byte_t>(guid1, 16)));
    lupanic_if_failed(insert_stmt->bind_named_text(":name", utf8_name));
    lupanic_if_failed(insert_stmt->bind_named_i64(":qty", I64_MAX));
    lupanic_if_failed(insert_stmt->bind_named_f64(":ratio", 3.141592653589793));
    lupanic_if_failed(insert_stmt->bind_named_null(":note"));
    lupanic_if_failed(insert_stmt->bind_named_null(":payload"));
    luassert_always(!must(insert_stmt->step()));
    luassert_always(db->get_last_insert_rowid() == 1);
    luassert_always(db->get_changes() == 1);

    // Row 2: Statement reuse with reset() + clear_bindings(), INT64_MIN, empty non-null text & BLOB.
    lupanic_if_failed(insert_stmt->reset());
    lupanic_if_failed(insert_stmt->clear_bindings());
    const byte_t guid2[16] = { 0x10, 0x20, 0x30, 0x40, 0x50, 0x60, 0x70, 0x80, 0x90, 0xA0, 0xB0, 0xC0, 0xD0, 0xE0, 0xF0, 0xFF };
    lupanic_if_failed(insert_stmt->bind_blob(1, Span<const byte_t>(guid2, 16)));
    lupanic_if_failed(insert_stmt->bind_text(2, "empty_case"));
    lupanic_if_failed(insert_stmt->bind_i64(3, I64_MIN));
    lupanic_if_failed(insert_stmt->bind_f64(4, -0.5));
    lupanic_if_failed(insert_stmt->bind_text(5, "", 0));
    lupanic_if_failed(insert_stmt->bind_blob(6, Span<const byte_t>()));
    luassert_always(!must(insert_stmt->step()));
    luassert_always(db->get_last_insert_rowid() == 2);

    auto select_stmt = must(db->prepare(
        "SELECT id, guid, name, qty, ratio, note, payload FROM items ORDER BY id ASC;"));
    luassert_always(select_stmt->get_column_count() == 7);
    luassert_always(!std::strcmp(select_stmt->get_column_name(1), "guid"));
    luassert_always(!std::strcmp(select_stmt->get_column_name(99), ""));

    // Verify Row 1.
    luassert_always(must(select_stmt->step()));
    luassert_always(select_stmt->get_column_type(0) == ColumnType::integer);
    luassert_always(select_stmt->get_column_i64(0) == 1);
    luassert_always(select_stmt->get_column_type(1) == ColumnType::blob);
    Span<const byte_t> out_guid1 = select_stmt->get_column_blob(1);
    luassert_always(out_guid1.size() == 16 && !std::memcmp(out_guid1.data(), guid1, 16));
    luassert_always(select_stmt->get_column_type(2) == ColumnType::text);
    Span<const c8> out_name = select_stmt->get_column_text(2);
    luassert_always(out_name.size() == std::strlen(utf8_name) && !std::memcmp(out_name.data(), utf8_name, out_name.size()));
    luassert_always(select_stmt->get_column_i64(3) == I64_MAX);
    luassert_always(std::fabs(select_stmt->get_column_f64(4) - 3.141592653589793) < 1e-12);
    luassert_always(select_stmt->is_column_null(5));
    luassert_always(select_stmt->get_column_type(5) == ColumnType::null_value);
    luassert_always(select_stmt->is_column_null(6));
    luassert_always(select_stmt->get_column_type(6) == ColumnType::null_value);

    // Verify Row 2: empty text and empty BLOB must NOT be reported as SQL NULL.
    luassert_always(must(select_stmt->step()));
    luassert_always(select_stmt->get_column_i64(0) == 2);
    luassert_always(select_stmt->get_column_i64(3) == I64_MIN);
    luassert_always(std::fabs(select_stmt->get_column_f64(4) - (-0.5)) < 1e-12);
    luassert_always(!select_stmt->is_column_null(5));
    luassert_always(select_stmt->get_column_type(5) == ColumnType::text);
    luassert_always(select_stmt->get_column_text(5).size() == 0);
    luassert_always(!select_stmt->is_column_null(6));
    luassert_always(select_stmt->get_column_type(6) == ColumnType::blob);
    luassert_always(select_stmt->get_column_blob(6).size() == 0);

    // No more rows.
    luassert_always(!must(select_stmt->step()));
    luassert_always(select_stmt->is_column_null(0));

    // Statement close and database close.
    luexpect_err(db->close(), E_BUSY);
    lupanic_if_failed(insert_stmt->close());
    lupanic_if_failed(select_stmt->close());
    lupanic_if_failed(db->close());
    lupanic_if_failed(db->close()); // Idempotent.
    luassert_always(!db->is_open());
}

LUNA_TEST(SQL, TransactionsAndSavepoints)
{
    auto db = must(open_memory_database());
    lupanic_if_failed(db->execute("CREATE TABLE t (id INTEGER PRIMARY KEY, val TEXT NOT NULL);"));

    auto count_rows = [&](i64 expected)
    {
        auto stmt = must(db->prepare("SELECT COUNT(*) FROM t;"));
        luassert_always(must(stmt->step()));
        luassert_always(stmt->get_column_i64(0) == expected);
    };

    // Explicit begin/rollback.
    luassert_always(!db->is_in_transaction());
    lupanic_if_failed(db->begin_transaction(TransactionMode::immediate));
    luassert_always(db->is_in_transaction());
    lupanic_if_failed(db->execute("INSERT INTO t (val) VALUES ('rolled_back');"));
    lupanic_if_failed(db->rollback());
    luassert_always(!db->is_in_transaction());
    count_rows(0);

    // Explicit begin/commit.
    lupanic_if_failed(db->begin_transaction(TransactionMode::deferred));
    lupanic_if_failed(db->execute("INSERT INTO t (val) VALUES ('committed');"));
    lupanic_if_failed(db->commit());
    count_rows(1);

    // RAII Transaction auto-rollback on scope exit.
    {
        auto tx = must(Transaction::begin(db.get(), TransactionMode::exclusive));
        luassert_always(tx.active());
        lupanic_if_failed(db->execute("INSERT INTO t (val) VALUES ('auto_rollback');"));
    }
    luassert_always(!db->is_in_transaction());
    count_rows(1);

    // RAII Transaction explicit commit.
    {
        auto tx = must(Transaction::begin(db.get()));
        lupanic_if_failed(db->execute("INSERT INTO t (val) VALUES ('raii_commit');"));
        lupanic_if_failed(tx.commit());
        luassert_always(!tx.active());
    }
    count_rows(2);

    // Nested savepoints and rollback to savepoint.
    lupanic_if_failed(db->begin_transaction());
    lupanic_if_failed(db->execute("INSERT INTO t (val) VALUES ('outer');"));
    lupanic_if_failed(db->savepoint("sp_inner_1"));
    lupanic_if_failed(db->execute("INSERT INTO t (val) VALUES ('inner');"));
    lupanic_if_failed(db->rollback_to_savepoint("sp_inner_1"));
    lupanic_if_failed(db->release_savepoint("sp_inner_1"));
    lupanic_if_failed(db->commit());
    count_rows(3);

    // Invalid savepoint names must be rejected.
    luexpect_err(db->savepoint(""), E_BAD_ARGUMENTS);
    luexpect_err(db->savepoint("1bad"), E_BAD_ARGUMENTS);
    luexpect_err(db->savepoint("bad; DROP TABLE t;"), E_BAD_ARGUMENTS);
    luexpect_err(db->release_savepoint("bad-name"), E_BAD_ARGUMENTS);
    luexpect_err(db->rollback_to_savepoint("bad name"), E_BAD_ARGUMENTS);
    count_rows(3);
}

LUNA_TEST(SQL, ConstraintsAndErrors)
{
    luassert_always(!std::strcmp(get_error_category_name(SQL::ERROR_CATEGORY), "SQL"));
    const c8* version = get_sqlite_version();
    luassert_always(version && version[0]);

    // Foreign keys enabled by default.
    auto fk_on = must(open_memory_database());
    lupanic_if_failed(fk_on->execute(
        "CREATE TABLE parents (id INTEGER PRIMARY KEY);"
        "CREATE TABLE children (id INTEGER PRIMARY KEY, parent_id INTEGER NOT NULL REFERENCES parents(id));"
        "CREATE TABLE rules (id INTEGER PRIMARY KEY, code TEXT NOT NULL UNIQUE, amount INTEGER NOT NULL CHECK(amount >= 0));"));
    luexpect_err(fk_on->execute("INSERT INTO children (parent_id) VALUES (999);"), E_CONSTRAINT_VIOLATION);
    lupanic_if_failed(fk_on->execute("INSERT INTO parents (id) VALUES (1); INSERT INTO children (parent_id) VALUES (1);"));

    // UNIQUE, NOT NULL, CHECK constraints.
    lupanic_if_failed(fk_on->execute("INSERT INTO rules (code, amount) VALUES ('A', 10);"));
    luexpect_err(fk_on->execute("INSERT INTO rules (code, amount) VALUES ('A', 20);"), E_CONSTRAINT_VIOLATION);
    luexpect_err(fk_on->execute("INSERT INTO rules (code, amount) VALUES (NULL, 20);"), E_CONSTRAINT_VIOLATION);
    luexpect_err(fk_on->execute("INSERT INTO rules (code, amount) VALUES ('B', -5);"), E_CONSTRAINT_VIOLATION);

    // Syntax error & prepare() validation.
    luexpect_err(fk_on->execute("SELECT FROM WHERE;"), E_SYNTAX_ERROR);
    luexpect_err(fk_on->prepare(nullptr), E_BAD_ARGUMENTS);
    luexpect_err(fk_on->prepare(""), E_BAD_ARGUMENTS);
    luexpect_err(fk_on->prepare("   -- only a comment\n /* block */ "), E_BAD_ARGUMENTS);
    luexpect_err(fk_on->prepare("SELECT 1; SELECT 2;"), E_BAD_ARGUMENTS);
    // Trailing comments and whitespace after a single statement are allowed.
    {
        auto single = must(fk_on->prepare("SELECT 1; -- trailing comment\n"));
        luassert_always(must(single->step()));
        luassert_always(single->get_column_i64(0) == 1);
    }

    // Foreign keys explicitly disabled.
    DatabaseOptions no_fk_options;
    no_fk_options.foreign_keys = false;
    auto fk_off = must(open_memory_database(no_fk_options));
    lupanic_if_failed(fk_off->execute(
        "CREATE TABLE parents (id INTEGER PRIMARY KEY);"
        "CREATE TABLE children (id INTEGER PRIMARY KEY, parent_id INTEGER NOT NULL REFERENCES parents(id));"
        "INSERT INTO children (parent_id) VALUES (999);"));

    // File-backed error tests: read-only & corrupt file.
    TempDirGuard temp;
    temp.dir = make_temp_dir("sqltest_errors");
    Path valid_db_path = child_path(temp.dir, "valid.sqlite");
    Path bad_db_path = child_path(temp.dir, "not_a_db.sqlite");
    temp.db_files.push_back(valid_db_path);
    temp.extra_files.push_back(bad_db_path);
    {
        auto db = must(open_database(valid_db_path.encode().c_str(), OpenMode::read_write_create));
        lupanic_if_failed(db->execute("CREATE TABLE ro (id INTEGER PRIMARY KEY);"));
    }
    {
        auto ro_db = must(open_database(valid_db_path.encode().c_str(), OpenMode::read_only));
        luexpect_err(ro_db->execute("INSERT INTO ro (id) VALUES (1);"), E_READONLY);
    }
    {
        auto file = must(open_file(bad_db_path.encode().c_str(), FileOpenFlag::write, FileCreationMode::create_always));
        const c8* garbage = "this is definitely not a valid sqlite database file content!";
        lupanic_if_failed(file->write(garbage, std::strlen(garbage)));
        file->flush();
    }
    {
        auto bad = open_database(bad_db_path.encode().c_str(), OpenMode::read_write);
        if(succeeded(bad))
        {
            luexpect_err(bad.get()->execute("SELECT * FROM sqlite_master;"), E_CORRUPT);
        }
        else
        {
            luexpect_err(bad, E_CORRUPT);
        }
    }
}

LUNA_TEST(SQL, FileWalConcurrencyAndBackup)
{
    TempDirGuard temp;
    temp.dir = make_temp_dir("sqltest_wal");
    Path src_path = child_path(temp.dir, "source.sqlite");
    Path dst_path = child_path(temp.dir, "backup.sqlite");
    temp.db_files.push_back(src_path);
    temp.db_files.push_back(dst_path);

    DatabaseOptions wal_options;
    wal_options.journal_mode = JournalMode::wal;
    wal_options.busy_timeout_ms = 5000;

    auto writer = must(open_database(src_path.encode().c_str(), OpenMode::read_write_create, wal_options));
    auto mode_stmt = must(writer->prepare("PRAGMA journal_mode;"));
    luassert_always(must(mode_stmt->step()));
    Span<const c8> mode_text = mode_stmt->get_column_text(0);
    luassert_always(mode_text.size() == 3 && !std::memcmp(mode_text.data(), "wal", 3));
    lupanic_if_failed(mode_stmt->close());

    lupanic_if_failed(writer->execute(
        "CREATE TABLE orders (id INTEGER PRIMARY KEY, label TEXT NOT NULL, cents INTEGER NOT NULL);"
        "INSERT INTO orders (label, cents) VALUES ('first', 1200);"));

    // Independent reader connection sees committed WAL writes.
    auto reader = must(open_database(src_path.encode().c_str(), OpenMode::read_only));
    {
        auto stmt = must(reader->prepare("SELECT COUNT(*), SUM(cents) FROM orders;"));
        luassert_always(must(stmt->step()));
        luassert_always(stmt->get_column_i64(0) == 1);
        luassert_always(stmt->get_column_i64(1) == 1200);
    }

    // Commit another row and verify reader observes it.
    lupanic_if_failed(writer->execute("INSERT INTO orders (label, cents) VALUES ('second', 2800);"));
    {
        auto stmt = must(reader->prepare("SELECT COUNT(*), SUM(cents) FROM orders;"));
        luassert_always(must(stmt->step()));
        luassert_always(stmt->get_column_i64(0) == 2);
        luassert_always(stmt->get_column_i64(1) == 4000);
    }

    // Self-backup must fail.
    luexpect_err(writer->backup_to(writer.get()), E_BAD_ARGUMENTS);

    // Online backup to another file database.
    {
        auto file_backup = must(open_database(dst_path.encode().c_str(), OpenMode::read_write_create));
        lupanic_if_failed(writer->backup_to(file_backup.get()));
        auto stmt = must(file_backup->prepare("SELECT COUNT(*), SUM(cents) FROM orders;"));
        luassert_always(must(stmt->step()));
        luassert_always(stmt->get_column_i64(0) == 2);
        luassert_always(stmt->get_column_i64(1) == 4000);
    }

    // Online backup to an in-memory database.
    {
        auto mem_backup = must(open_memory_database());
        lupanic_if_failed(writer->backup_to(mem_backup.get()));
        auto stmt = must(mem_backup->prepare("SELECT label, cents FROM orders ORDER BY id ASC;"));
        luassert_always(must(stmt->step()));
        luassert_always(stmt->get_column_i64(1) == 1200);
        luassert_always(must(stmt->step()));
        luassert_always(stmt->get_column_i64(1) == 2800);
        luassert_always(!must(stmt->step()));
    }
}

int main(int argc, const char** argv)
{
    return Test::run_tests(argc, argv, make_sql_run_config());
}
