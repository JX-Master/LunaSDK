/*!
* This file is a portion of LunaSDK.
* For conditions of distribution and use, see the disclaimer
* and license in LICENSE.txt
*
* @file DeathAndCliTest.cpp
* @author JXMaster
* @date 2026/12/24
*/
#include <Luna/Test/Test.hpp>
#include <Luna/Runtime/Assert.hpp>
#include <Luna/Runtime/File.hpp>
#include <Luna/Runtime/String.hpp>

using namespace Luna;

namespace
{
    Test::TestString read_file_text(const c8* path)
    {
        Test::TestString out;
        auto f = open_file(path, FileOpenFlag::read, FileCreationMode::open_existing);
        if(failed(f)) return out;
        auto data = load_file_data(f.get());
        if(failed(data) || data.get().empty()) return out;
        out.assign(reinterpret_cast<const c8*>(data.get().data()), data.get().size());
        return out;
    }
}

LUNA_TEST(Death, MultipleChecksInSingleTest)
{
    luexpect_death(luassert_always(false), "Assertion Failed");
    lurequire_death(lupanic_msg_always("custom death boom"), "custom death boom");
}

LUNA_TEST(Death, SurvivingChildCausesFailure)
{
        const c8* args[] = { "--run-disabled", "--filter", "SelfChild.SurvivingDeathTest" };
        Test::DeathTestResult res = Test::run_self_subprocess({ args, sizeof(args) / sizeof(args[0]) });
    lurequire_true(res.launched);
    luexpect_false(res.timed_out);
    luexpect_eq(res.status.exit_code, 1);
    luexpect_true(res.stdout_text.find("exited with code 0") != Test::TestString::npos);
}

LUNA_TEST(Cli, ListAndFiltering)
{
    {
        const c8* args[] = { "--list", "--filter", "Assertions.*" };
        Test::DeathTestResult res = Test::run_self_subprocess({ args, sizeof(args) / sizeof(args[0]) });
        lurequire_true(res.launched);
        luexpect_eq(res.status.exit_code, 0);
        luexpect_true(res.stdout_text.find("Assertions.BooleanAndComparisons") != Test::TestString::npos);
        luexpect_true(res.stdout_text.find("Death.") == Test::TestString::npos);
    }
    {
        const c8* args[] = { "--list-json", "--tag", "fixture" };
        Test::DeathTestResult res = Test::run_self_subprocess({ args, sizeof(args) / sizeof(args[0]) });
        lurequire_true(res.launched);
        luexpect_eq(res.status.exit_code, 0);
        luexpect_true(res.stdout_text.find("\"tests\":[") != Test::TestString::npos);
        luexpect_true(res.stdout_text.find("SampleFixture.SupportsTagsAndOptions") != Test::TestString::npos);
        luexpect_true(res.stdout_text.find("Assertions.") == Test::TestString::npos);
    }
    {
        const c8* args[] = { "--list", "--tag", "fixture", "--exclude-tag", "fixture" };
        Test::DeathTestResult res = Test::run_self_subprocess({ args, sizeof(args) / sizeof(args[0]) });
        lurequire_true(res.launched);
        luexpect_eq(res.status.exit_code, 0);
        luexpect_true(res.stdout_text.empty());
    }
    {
        const c8* args[] = { "--filter", "NoSuchSuite.*" };
        Test::DeathTestResult res = Test::run_self_subprocess({ args, sizeof(args) / sizeof(args[0]) });
        lurequire_true(res.launched);
        luexpect_eq(res.status.exit_code, 0);
        luexpect_true(res.stdout_text.find("0 tests matched") != Test::TestString::npos);
    }
}

LUNA_TEST(Cli, FailureModesRaiiAndFailFast)
{
    {
        const c8* args[] = { "--run-disabled", "--filter", "SelfChild.MultipleExpectFailures" };
        Test::DeathTestResult res = Test::run_self_subprocess({ args, sizeof(args) / sizeof(args[0]) });
        lurequire_true(res.launched);
        luexpect_eq(res.status.exit_code, 1);
        luexpect_true(res.stdout_text.find("checking multiple failures") != Test::TestString::npos);
        luexpect_true(res.stdout_text.find("first diff at offset 1") != Test::TestString::npos);
    }
    {
        const c8* args[] = { "--run-disabled", "--filter", "SelfChild.RequireUnwindsRaii" };
        Test::DeathTestResult res = Test::run_self_subprocess({ args, sizeof(args) / sizeof(args[0]) });
        lurequire_true(res.launched);
        luexpect_eq(res.status.exit_code, 1);
        luexpect_true(res.stderr_text.find("RAII_GUARD_DESTROYED") != Test::TestString::npos);
        luexpect_true(res.stderr_text.find("SHOULD_NOT_REACH_AFTER_REQUIRE") == Test::TestString::npos);
    }
    {
        const c8* args[] = { "--run-disabled", "--tag", "fail-fast", "--fail-fast" };
        Test::DeathTestResult res = Test::run_self_subprocess({ args, sizeof(args) / sizeof(args[0]) });
        lurequire_true(res.launched);
        luexpect_eq(res.status.exit_code, 1);
        luexpect_true(res.stdout_text.find("1 ran, 0 passed, 1 failed") != Test::TestString::npos);
    }
    if(Test::ScopedMemoryLeakCheck::is_profiler_enabled())
    {
        const c8* args[] = { "--run-disabled", "--filter", "SelfChild.IntentionalMemoryLeak", "--check-leaks" };
        Test::DeathTestResult res = Test::run_self_subprocess({ args, sizeof(args) / sizeof(args[0]) });
        lurequire_true(res.launched);
        luexpect_eq(res.status.exit_code, 1);
        luexpect_true(res.stdout_text.find("memory_leak") != Test::TestString::npos);
    }
}

LUNA_TEST(Cli, RepeatShuffleAndStructuredReports)
{
    Test::ScopedTempDir temp("LunaTestCliReports");
    lurequire_true(temp.valid());

    Test::TestString json_path = temp.child_path("reports/result.json");
    Test::TestString junit_path = temp.child_path("reports/result.xml");

    {
        const c8* args[] = {
            "--filter", "Assertions.*",
            "--repeat", "2",
            "--shuffle",
            "--seed", "12345",
            "--reporter", "json",
            "--report-file", json_path.c_str()
        };
        Test::DeathTestResult res = Test::run_self_subprocess({ args, sizeof(args) / sizeof(args[0]) });
        lurequire_true(res.launched);
        luexpect_eq(res.status.exit_code, 0);
        Test::TestString json = read_file_text(json_path.c_str());
        luexpect_true(json.find("\"seed\":12345") != Test::TestString::npos);
        luexpect_true(json.find("\"executed\":8") != Test::TestString::npos);
        luexpect_true(json.find("\"failed\":0") != Test::TestString::npos);
    }
    {
        const c8* args[] = {
            "--filter", "Assertions.*",
            "--reporter", "junit",
            "--report-file", junit_path.c_str()
        };
        Test::DeathTestResult res = Test::run_self_subprocess({ args, sizeof(args) / sizeof(args[0]) });
        lurequire_true(res.launched);
        luexpect_eq(res.status.exit_code, 0);
        Test::TestString xml = read_file_text(junit_path.c_str());
        luexpect_true(xml.find("<testsuites") != Test::TestString::npos);
        luexpect_true(xml.find("<testsuite") != Test::TestString::npos);
        luexpect_true(xml.find("tests=\"4\"") != Test::TestString::npos);
        luexpect_true(xml.find("failures=\"0\"") != Test::TestString::npos);
    }
}
