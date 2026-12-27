/*!
* This file is a portion of LunaSDK.
* For conditions of distribution and use, see the disclaimer
* and license in LICENSE.txt
*
* @file Main.cpp
* @author JXMaster
* @date 2026/12/27
*/
#include <Luna/SQL/SQL.hpp>
#include <Luna/Test/Test.hpp>
#include <Luna/Runtime/Module.hpp>
using namespace Luna;

LUNA_TEST(SQL, BindAndStep)
{
    auto db = SQL::open_database(":memory:").get();
    luexpect_true(failed(db->prepare("SELECT 1; SELECT 2")));
    auto s = db->prepare("SELECT ?,?,?,?,?").get();
    db.reset();
    u8 data[] = {1, 0, 2};
    lupanic_if_failed(s->bind_integer(1, I64_MAX));
    lupanic_if_failed(s->bind_real(2, 1.5));
    lupanic_if_failed(s->bind_text(3, "a\0b", 3));
    lupanic_if_failed(s->bind_blob(4, {data, 3}));
    lupanic_if_failed(s->bind_null(5));
    data[0] = 42;
    luexpect_true(s->step().get());
    luexpect_true(s->integer(0) == I64_MAX && s->real(1) == 1.5);
    luexpect_true(s->text(2).size() == 3 && s->blob(3)[0] == 1);
    luexpect_true(s->column_type(4) == SQL::ValueType::null_value);
    luexpect_true(!s->step().get() && failed(s->step()));
    lupanic_if_failed(s->reset());
    lupanic_if_failed(s->bind_blob(1, {}));
    luexpect_true(s->step().get() && s->column_type(0) == SQL::ValueType::blob);
    luexpect_true(s->column_type(1) == SQL::ValueType::null_value);
}

LUNA_TEST(SQL, Transactions)
{
    auto db = SQL::open_database(":memory:").get();
    lupanic_if_failed(db->exec("CREATE TABLE t(id INTEGER PRIMARY KEY); BEGIN; INSERT INTO t VALUES(1);"));
    luexpect_true(db->changes() == 1 && failed(db->exec("INSERT INTO t VALUES(1)")));
    lupanic_if_failed(db->exec("ROLLBACK"));
    luexpect_true(!db->prepare("SELECT * FROM t").get()->step().get());
}

int main(int argc, const char** argv)
{
    Module* modules[] = {module_sql()};
    Test::RunConfig config;
    config.suite_name = "SQLTest";
    config.modules = {modules, 1};
    return Test::run_tests(argc, argv, config);
}
