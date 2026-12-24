/*!
* This file is a portion of LunaSDK.
* For conditions of distribution and use, see the disclaimer
* and license in LICENSE.txt
*
* @file TestInternal.hpp
* @author JXMaster
* @date 2026/12/24
*/
#pragma once
#include "../DeathTest.hpp"
#include "../MemoryLeak.hpp"
#include "../Registry.hpp"
#include "../Runner.hpp"
#include <Luna/Runtime/SpinLock.hpp>

namespace Luna
{
    namespace Test
    {
        struct TraceRecord
        {
            TestString file;
            u32 line = 0;
            TestString message;
        };

        struct FailureRecord
        {
            FailureKind kind = FailureKind::expect_failed;
            TestString file;
            u32 line = 0;
            TestString expression;
            TestString message;
            TestString expected;
            TestString actual;
            TestVector<TraceRecord> traces;
        };

        enum class TestOutcome : u8
        {
            passed = 0,
            failed = 1,
            skipped = 2,
        };

        struct TestResultRecord
        {
            const TestCaseNode* node = nullptr;
            TestString full_name;
            TestOutcome outcome = TestOutcome::passed;
            TestString skip_reason;
            f64 duration_ms = 0.0;
            u32 repeat_iteration = 0;
            TestVector<FailureRecord> failures;
        };

        struct RunnerOptions
        {
            bool show_help = false;
            bool list_only = false;
            bool list_json = false;
            bool run_disabled = false;
            bool shuffle = false;
            bool fail_fast = false;
            bool break_on_fail = false;
            bool check_leaks = false;
            bool has_seed = false;
            bool is_death_child = false;
            u32 repeat = 1;
            u64 seed = 0;
            u32 death_index = 0;
            ReporterKind reporter = ReporterKind::text;
            ColorMode color = ColorMode::auto_detect;
            TestString filter;
            TestString include_tags;
            TestString exclude_tags;
            TestString report_file;
            TestString death_child_name;
        };

        struct RunSummary
        {
            TestString suite_name;
            u32 total_registered = 0;
            u32 total_selected = 0;
            u32 total_executed = 0;
            u32 passed = 0;
            u32 failed = 0;
            u32 skipped = 0;
            u32 disabled_skipped = 0;
            u64 seed = 0;
            bool shuffled = false;
            f64 total_duration_ms = 0.0;
            TestVector<TestResultRecord> results;
        };

        struct ActiveTestContext
        {
            SpinLock lock;
            bool active = false;
            bool break_on_fail = false;
            bool skipped = false;
            TestString full_name;
            TestString skip_reason;
            TestVector<FailureRecord> failures;
        };

        struct DeathChildState
        {
            bool is_child = false;
            u32 target_index = 0;
            u32 current_index = 0;
            TestString test_full_name;
        };

        // Shared internal state accessors.
        ActiveTestContext& get_active_test_context();
        DeathChildState& get_death_child_state();

        // Registry helpers.
        TestVector<const TestCaseNode*> collect_sorted_tests();
        TestVector<TestEnvironment*> collect_environments();
        TestString make_full_test_name(const TestCaseNode* node);
        void split_tags(const c8* tags_str, TestVector<TestString>& out_tags);
        bool tags_match(const c8* test_tags, const TestString& include_tags, const TestString& exclude_tags);
        bool wildcard_match(const c8* pattern, const c8* text);
        bool filter_match(const TestString& filter, const TestString& full_name);

        // Reporter helpers.
        void report_list_text(const TestVector<const TestCaseNode*>& tests);
        void report_list_json(const TestVector<const TestCaseNode*>& tests);
        void build_text_report(const RunSummary& summary, TestString& out);
        void emit_text_report(const RunSummary& summary, ColorMode color_mode, FILE* out_stream, bool allow_color);
        void build_json_report(const RunSummary& summary, TestString& out);
        void build_junit_report(const RunSummary& summary, TestString& out);
        bool write_text_file(const c8* path, const c8* data, usize size, TestString& out_error);
        const c8* failure_kind_name(FailureKind kind);
    }
}
