/*!
* This file is a portion of LunaSDK.
* For conditions of distribution and use, see the disclaimer
* and license in LICENSE.txt
*
* @file AssertionsTest.cpp
* @author JXMaster
* @date 2026/12/24
*/
#include <Luna/Test/Test.hpp>
#include <Luna/Runtime/Error.hpp>
#include <Luna/Runtime/Guid.hpp>
#include <Luna/Runtime/Name.hpp>
#include <Luna/Runtime/Path.hpp>
#include <Luna/Runtime/Runtime.hpp>
#include <Luna/Runtime/String.hpp>
#include <cmath>
#include <limits>

namespace
{
    struct CustomPoint
    {
        Luna::i32 x = 0;
        Luna::i32 y = 0;
        bool operator==(const CustomPoint& rhs) const { return x == rhs.x && y == rhs.y; }
        bool operator!=(const CustomPoint& rhs) const { return !(*this == rhs); }
    };
}

namespace Luna
{
    namespace Test
    {
        template <>
        struct ValueFormatter<CustomPoint>
        {
            static void format(const CustomPoint& pt, TestString& out)
            {
                append_formatted(out, "CustomPoint(%d, %d)", (int)pt.x, (int)pt.y);
            }
        };
    }
}

using namespace Luna;

namespace
{
    R<i32> make_ok_value(i32 v) { return v; }
    R<i32> make_err_value(ResultCode code) { return code; }
    R<i32> make_error_object_value(ResultCode code, const c8* msg)
    {
        return set_error(code, "%s", msg);
    }
    RV make_informative_success() { return RV(S_ALREADY_INITIALIZED); }
}

LUNA_TEST(Assertions, BooleanAndComparisons)
{
    luexpect(true);
    luexpect_true(1 + 1 == 2);
    luexpect_false(1 + 1 == 3);
    lurequire_true(true);
    lurequire_false(false);

    // Mixed signed / unsigned comparisons.
    i32 neg = -1;
    u32 pos = 1;
    luexpect_ne(neg, pos);
    luexpect_lt(neg, pos);
    luexpect_le(neg, pos);
    luexpect_gt(pos, neg);
    luexpect_ge(pos, neg);

    i32 zero_s = 0;
    u64 zero_u = 0;
    luexpect_eq(zero_s, zero_u);
    lurequire_eq(42, 42u);
    lurequire_ne(41, 42);
    lurequire_lt(1, 2);
    lurequire_le(2, 2);
    lurequire_gt(3, 2);
    lurequire_ge(3, 3);
}

LUNA_TEST(Assertions, StringsBytesAndNear)
{
    String luna_str("LunaSDK");
    Test::TestString test_str("LunaSDK");
    luexpect_eq(luna_str, "LunaSDK");
    luexpect_eq("LunaSDK", luna_str);
    luexpect_eq(luna_str, test_str);
    luexpect_ne(luna_str, "Other");

    luexpect_streq("abc", "abc");
    luexpect_streq(static_cast<const c8*>(nullptr), static_cast<const c8*>(nullptr));
    luexpect_strne("abc", "def");
    luexpect_strne("abc", static_cast<const c8*>(nullptr));
    lurequire_streq("xyz", "xyz");
    lurequire_strne("xyz", "uvw");

    const u8 a[] = { 0x01, 0x02, 0x03, 0x04 };
    const u8 b[] = { 0x01, 0x02, 0x03, 0x04 };
    luexpect_bytes_eq(a, sizeof(a), b, sizeof(b));
    lurequire_bytes_eq(a, sizeof(a), b, sizeof(b));

    luexpect_near(1.0 / 3.0, 0.3333333, 1e-6);
    lurequire_near(2.5f, 2.5001f, 1e-3);
}

// Disabled from per-test leak checks because set_error() retains the thread-local Error::message buffer until overwritten or Luna::close().
LUNA_TEST_EX(Assertions, ResultAndErrorHelpers, { .check_memory_leaks = false })
{
    luexpect_ok(ok);
    luexpect_ok(make_ok_value(7));
    luexpect_ok(make_informative_success());
    lurequire_ok(make_ok_value(9));

    lurequire_unwrap(val, make_ok_value(123));
    luexpect_eq(val, 123);

    luexpect_failed(E_NOT_FOUND);
    luexpect_failed(make_err_value(E_BAD_ARGUMENTS));
    lurequire_failed(make_err_value(E_TIMEOUT));

    luexpect_err(make_err_value(E_NOT_FOUND), E_NOT_FOUND);
    lurequire_err(make_error_object_value(E_ACCESS_DENIED, "no permission"), E_ACCESS_DENIED);

    luexpect_status(make_informative_success(), S_ALREADY_INITIALIZED);
    lurequire_status(make_err_value(E_BAD_DATA), E_BAD_DATA);
}

// Disabled from per-test leak checks because Name interning and thread-local Error::message persist until Luna::close().
LUNA_TEST_EX(Assertions, FormattersAndScopedTrace, { .check_memory_leaks = false })
{
    CustomPoint p1{ 3, 4 };
    CustomPoint p2{ 3, 4 };
    luexpect_eq(p1, p2);
    luexpect_eq(Test::format_value(p1), "CustomPoint(3, 4)");

    Name n("TestName");
    Path p("/alpha/beta");
    Guid g("{11111111-2222-3333-4444-555555555555}");
    luexpect_eq(Test::format_value(n), "\"TestName\"");
    luexpect_true(Test::format_value(p).find("alpha/beta") != Test::TestString::npos);
    luexpect_eq(Test::format_value(g), "{11111111-2222-3333-4444-555555555555}");

    luscoped_trace("outer trace scope");
    {
        luscoped_trace(String("inner string trace"));
        luexpect_eq(1, 1);
    }

    Test::TestString raw_err;
    Test::format_result_code(make_error_object_value(E_NOT_FOUND, "missing entry").errcode(), raw_err);
    luexpect_true(raw_err.find("not_found") != Test::TestString::npos);
    luexpect_true(raw_err.find("missing entry") != Test::TestString::npos);
}
