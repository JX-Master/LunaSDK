/*!
* This file is a portion of LunaSDK.
* For conditions of distribution and use, see the disclaimer
* and license in LICENSE.txt
*
* @file Runner.cpp
* @author JXMaster
* @date 2026/12/24
*/
#include <Luna/Runtime/PlatformDefines.hpp>
#define LUNA_TEST_API LUNA_EXPORT
#include "TestInternal.hpp"
#include <Luna/Runtime/Assert.hpp>
#include <Luna/Runtime/Debug.hpp>
#include <Luna/Runtime/Module.hpp>
#include <Luna/Runtime/Runtime.hpp>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#if defined(LUNA_PLATFORM_WINDOWS)
#include <Luna/Runtime/Platform/Windows/MiniWin.hpp>
#elif defined(LUNA_PLATFORM_APPLE)
#include <mach/mach_time.h>
#else
#include <time.h>
#endif

namespace Luna
{
    namespace Test
    {
        namespace
        {
            u64 monotonic_ns()
            {
#if defined(LUNA_PLATFORM_WINDOWS)
                static LARGE_INTEGER freq = []() {
                    LARGE_INTEGER f{};
                    ::QueryPerformanceFrequency(&f);
                    return f;
                }();
                LARGE_INTEGER counter{};
                ::QueryPerformanceCounter(&counter);
                if(freq.QuadPart <= 0) return 0;
                return static_cast<u64>((static_cast<long double>(counter.QuadPart) * 1000000000.0L) / static_cast<long double>(freq.QuadPart));
#elif defined(LUNA_PLATFORM_APPLE)
                static mach_timebase_info_data_t info = []() {
                    mach_timebase_info_data_t i{};
                    mach_timebase_info(&i);
                    return i;
                }();
                u64 t = mach_absolute_time();
                return info.denom ? (t * info.numer) / info.denom : t;
#else
                struct timespec spec{};
                clock_gettime(CLOCK_MONOTONIC, &spec);
                return static_cast<u64>(spec.tv_sec) * 1000000000ULL + static_cast<u64>(spec.tv_nsec);
#endif
            }

            u64 splitmix64(u64& state)
            {
                u64 z = (state += 0x9E3779B97F4A7C15ULL);
                z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
                z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
                return z ^ (z >> 31);
            }

            void shuffle_tests(TestVector<const TestCaseNode*>& tests, u64 seed)
            {
                u64 state = seed;
                for(usize i = tests.size(); i > 1; --i)
                {
                    usize j = static_cast<usize>(splitmix64(state) % static_cast<u64>(i));
                    const TestCaseNode* tmp = tests[i - 1];
                    tests[i - 1] = tests[j];
                    tests[j] = tmp;
                }
            }

            bool parse_u32_arg(const c8* str, u32& out_value)
            {
                if(!str || !str[0] || str[0] == '-') return false;
                char* end = nullptr;
                unsigned long val = std::strtoul(str, &end, 10);
                if(!end || *end != '\0') return false;
                out_value = static_cast<u32>(val);
                return true;
            }

            bool parse_u64_arg(const c8* str, u64& out_value)
            {
                if(!str || !str[0] || str[0] == '-') return false;
                char* end = nullptr;
                unsigned long long val = std::strtoull(str, &end, 10);
                if(!end || *end != '\0') return false;
                out_value = static_cast<u64>(val);
                return true;
            }

            TestString derive_suite_name(const RunConfig& config, int argc, const char* argv[])
            {
                if(config.suite_name && config.suite_name[0])
                {
                    return TestString(config.suite_name);
                }
                if(argc > 0 && argv && argv[0] && argv[0][0])
                {
                    const c8* path = argv[0];
                    const c8* base = path;
                    for(const c8* p = path; *p; ++p)
                    {
                        if(*p == '/' || *p == '\\') base = p + 1;
                    }
                    const c8* dot = std::strrchr(base, '.');
                    if(dot && dot > base)
                    {
                        TestString stem;
                        stem.assign(base, static_cast<usize>(dot - base));
                        return stem;
                    }
                    return TestString(base);
                }
                return TestString("LunaTest");
            }

            void print_help(const c8* exe_name)
            {
                std::fprintf(stdout,
                    "Usage: %s [options]\n"
                    "\n"
                    "Options:\n"
                    "  --help, -h               Show this help message.\n"
                    "  --list                   List matching test cases.\n"
                    "  --list-json              List matching test cases as JSON.\n"
                    "  --filter <pattern>       Wildcard filter (*, ?, comma/colon, -exclude).\n"
                    "  --tag <tags>             Include tests matching any comma-separated tag.\n"
                    "  --exclude-tag <tags>     Exclude tests matching any comma-separated tag.\n"
                    "  --run-disabled           Include disabled tests.\n"
                    "  --repeat <N>             Repeat selected tests N times (default: 1).\n"
                    "  --shuffle                Shuffle test execution order.\n"
                    "  --seed <u64>             Seed used when --shuffle is enabled.\n"
                    "  --fail-fast              Stop executing remaining tests after first failure.\n"
                    "  --break-on-fail          Trigger debug_break when a debugger is attached.\n"
                    "  --check-leaks            Fail tests with Luna heap leaks (requires memory profiler).\n"
                    "  --color <auto|always|never>\n"
                    "                           ANSI color output policy (default: auto).\n"
                    "  --reporter <text|json|junit>\n"
                    "                           Report format (default: text).\n"
                    "  --report-file <path>     Write report output to a file.\n",
                    (exe_name && exe_name[0]) ? exe_name : "test");
                std::fflush(stdout);
            }

            bool parse_args(int argc, const char* argv[], RunnerOptions& opts, TestString& out_error)
            {
                for(int i = 1; i < argc; ++i)
                {
                    const c8* arg = argv[i];
                    auto require_value = [&](const c8* flag) -> const c8* {
                        if(i + 1 >= argc)
                        {
                            append_formatted(out_error, "Option '%s' requires a value.", flag);
                            return nullptr;
                        }
                        return argv[++i];
                    };

                    if(std::strcmp(arg, "--help") == 0 || std::strcmp(arg, "-h") == 0)
                    {
                        opts.show_help = true;
                    }
                    else if(std::strcmp(arg, "--list") == 0)
                    {
                        opts.list_only = true;
                    }
                    else if(std::strcmp(arg, "--list-json") == 0)
                    {
                        opts.list_json = true;
                    }
                    else if(std::strcmp(arg, "--run-disabled") == 0)
                    {
                        opts.run_disabled = true;
                    }
                    else if(std::strcmp(arg, "--shuffle") == 0)
                    {
                        opts.shuffle = true;
                    }
                    else if(std::strcmp(arg, "--fail-fast") == 0)
                    {
                        opts.fail_fast = true;
                    }
                    else if(std::strcmp(arg, "--break-on-fail") == 0)
                    {
                        opts.break_on_fail = true;
                    }
                    else if(std::strcmp(arg, "--check-leaks") == 0)
                    {
                        opts.check_leaks = true;
                    }
                    else if(std::strcmp(arg, "--filter") == 0)
                    {
                        const c8* val = require_value("--filter");
                        if(!val) return false;
                        opts.filter = val;
                    }
                    else if(std::strcmp(arg, "--tag") == 0)
                    {
                        const c8* val = require_value("--tag");
                        if(!val) return false;
                        if(!opts.include_tags.empty()) opts.include_tags.push_back(',');
                        opts.include_tags.append(val);
                    }
                    else if(std::strcmp(arg, "--exclude-tag") == 0)
                    {
                        const c8* val = require_value("--exclude-tag");
                        if(!val) return false;
                        if(!opts.exclude_tags.empty()) opts.exclude_tags.push_back(',');
                        opts.exclude_tags.append(val);
                    }
                    else if(std::strcmp(arg, "--repeat") == 0)
                    {
                        const c8* val = require_value("--repeat");
                        if(!val) return false;
                        u32 rep = 0;
                        if(!parse_u32_arg(val, rep) || rep == 0)
                        {
                            append_formatted(out_error, "Invalid value for '--repeat': '%s' (expected >= 1).", val);
                            return false;
                        }
                        opts.repeat = rep;
                    }
                    else if(std::strcmp(arg, "--seed") == 0)
                    {
                        const c8* val = require_value("--seed");
                        if(!val) return false;
                        u64 seed = 0;
                        if(!parse_u64_arg(val, seed))
                        {
                            append_formatted(out_error, "Invalid value for '--seed': '%s'.", val);
                            return false;
                        }
                        opts.seed = seed;
                        opts.has_seed = true;
                    }
                    else if(std::strcmp(arg, "--color") == 0)
                    {
                        const c8* val = require_value("--color");
                        if(!val) return false;
                        if(std::strcmp(val, "auto") == 0) opts.color = ColorMode::auto_detect;
                        else if(std::strcmp(val, "always") == 0) opts.color = ColorMode::always;
                        else if(std::strcmp(val, "never") == 0) opts.color = ColorMode::never;
                        else
                        {
                            append_formatted(out_error, "Invalid value for '--color': '%s' (expected auto, always, or never).", val);
                            return false;
                        }
                    }
                    else if(std::strcmp(arg, "--reporter") == 0)
                    {
                        const c8* val = require_value("--reporter");
                        if(!val) return false;
                        if(std::strcmp(val, "text") == 0) opts.reporter = ReporterKind::text;
                        else if(std::strcmp(val, "json") == 0) opts.reporter = ReporterKind::json;
                        else if(std::strcmp(val, "junit") == 0) opts.reporter = ReporterKind::junit;
                        else
                        {
                            append_formatted(out_error, "Invalid value for '--reporter': '%s' (expected text, json, or junit).", val);
                            return false;
                        }
                    }
                    else if(std::strcmp(arg, "--report-file") == 0)
                    {
                        const c8* val = require_value("--report-file");
                        if(!val) return false;
                        opts.report_file = val;
                    }
                    else if(std::strcmp(arg, "--luna-test-death-child") == 0)
                    {
                        const c8* val = require_value("--luna-test-death-child");
                        if(!val) return false;
                        opts.is_death_child = true;
                        opts.death_child_name = val;
                    }
                    else if(std::strcmp(arg, "--luna-test-death-index") == 0)
                    {
                        const c8* val = require_value("--luna-test-death-index");
                        if(!val) return false;
                        u32 idx = 0;
                        if(!parse_u32_arg(val, idx))
                        {
                            append_formatted(out_error, "Invalid value for '--luna-test-death-index': '%s'.", val);
                            return false;
                        }
                        opts.death_index = idx;
                    }
                    else
                    {
                        append_formatted(out_error, "Unknown option: '%s'. Use --help for usage.", arg);
                        return false;
                    }
                }
                return true;
            }

            void test_assert_handler(const c8* msg, const c8* file, u32 line, void*)
            {
                ActiveTestContext& ctx = get_active_test_context();
                TestString active_name;
                {
                    LockGuard guard(ctx.lock);
                    active_name = ctx.full_name;
                }
                std::fprintf(stderr, "\n[TEST ASSERT] Assertion failed");
                if(!active_name.empty())
                {
                    std::fprintf(stderr, " in %s", active_name.c_str());
                }
                std::fprintf(stderr, " at %s:%u: %s\n",
                    file ? file : "<unknown>",
                    (unsigned)line,
                    msg ? msg : "<no message>");
                opaque_t frames[32];
                u32 count = stack_backtrace({ frames, 32 });
                if(count > 0)
                {
                    const c8** symbols = stack_backtrace_symbols({ frames, count });
                    if(symbols)
                    {
                        for(u32 i = 0; i < count; ++i)
                        {
                            if(symbols[i])
                            {
                                std::fprintf(stderr, "  #%u %s\n", (unsigned)i, symbols[i]);
                            }
                        }
                        free_backtrace_symbols(symbols);
                    }
                }
                std::fflush(stderr);
                break_if_requested();
                default_assert_fail(msg, file, line);
            }

            struct ScopedAssertConfig
            {
                assert_handler_t* prev_handler = nullptr;
                void* prev_userdata = nullptr;
                bool prev_dialog = true;

                explicit ScopedAssertConfig(bool install_custom_handler)
                {
                    prev_handler = get_assert_handler(&prev_userdata);
                    prev_dialog = is_assert_dialog_enabled();
                    set_assert_dialog_enabled(false);
                    set_assert_handler(install_custom_handler ? test_assert_handler : nullptr, nullptr);
                }

                ~ScopedAssertConfig()
                {
                    set_assert_handler(prev_handler, prev_userdata);
                    set_assert_dialog_enabled(prev_dialog);
                }
            };

            struct RuntimeSession
            {
                bool runtime_up = false;
                bool envs_up = false;
                TestVector<TestEnvironment*> started_envs;

                bool bring_up(const RunConfig& config, const TestVector<TestEnvironment*>& envs, TestString& out_error)
                {
                    if(runtime_up) return true;
                    RV init_r = Luna::init();
                    if(failed(init_r))
                    {
                        out_error = "Luna::init() failed: ";
                        format_result_code(init_r.errcode(), out_error);
                        return false;
                    }
                    runtime_up = true;

                    if(!config.modules.empty())
                    {
                        for(Module* mod : config.modules)
                        {
                            RV add_r = add_module(mod);
                            if(failed(add_r))
                            {
                                out_error = "add_module() failed: ";
                                format_result_code(add_r.errcode(), out_error);
                                tear_down(config);
                                return false;
                            }
                        }
                    }
                    if(config.before_module_init)
                    {
                        config.before_module_init();
                    }
                    if(!config.modules.empty())
                    {
                        RV mod_r = init_modules();
                        if(failed(mod_r))
                        {
                            out_error = "init_modules() failed: ";
                            format_result_code(mod_r.errcode(), out_error);
                            tear_down(config);
                            return false;
                        }
                    }
                    if(config.after_runtime_init)
                    {
                        config.after_runtime_init();
                    }

                    started_envs.clear();
                    for(TestEnvironment* env : envs)
                    {
                        ActiveTestContext& ctx = get_active_test_context();
                        {
                            LockGuard guard(ctx.lock);
                            ctx.active = true;
                            ctx.skipped = false;
                            ctx.full_name = env->get_name();
                            ctx.skip_reason.clear();
                            ctx.failures.clear();
                        }
                        env->set_up();
                        bool failed_env = false;
                        {
                            LockGuard guard(ctx.lock);
                            failed_env = !ctx.failures.empty();
                            ctx.active = false;
                            if(failed_env)
                            {
                                out_error = "TestEnvironment::set_up() failed for ";
                                out_error.append(env->get_name());
                                out_error.append(": ");
                                out_error.append(ctx.failures[0].message.empty() ? ctx.failures[0].expression : ctx.failures[0].message);
                            }
                            ctx.failures.clear();
                        }
                        if(failed_env)
                        {
                            tear_down(config);
                            return false;
                        }
                        started_envs.push_back(env);
                    }
                    envs_up = true;
                    return true;
                }

                void tear_down(const RunConfig& config)
                {
                    if(!runtime_up) return;
                    if(!started_envs.empty())
                    {
                        for(usize i = started_envs.size(); i > 0; --i)
                        {
                            started_envs[i - 1]->tear_down();
                        }
                        started_envs.clear();
                    }
                    envs_up = false;
                    if(config.before_runtime_close)
                    {
                        config.before_runtime_close();
                    }
                    if(Luna::is_initialized())
                    {
                        Luna::close();
                    }
                    runtime_up = false;
                }
            };

            i32 run_death_child(const RunnerOptions& opts, const RunConfig& config)
            {
                ScopedAssertConfig assert_cfg(false);
                TestVector<const TestCaseNode*> all_tests = collect_sorted_tests();
                const TestCaseNode* target = nullptr;
                for(const TestCaseNode* node : all_tests)
                {
                    TestString full = make_full_test_name(node);
                    if(full.compare(opts.death_child_name) == 0)
                    {
                        target = node;
                        break;
                    }
                }
                if(!target)
                {
                    std::fprintf(stderr, "Death-test child could not find test '%s'.\n", opts.death_child_name.c_str());
                    std::fflush(stderr);
                    return 2;
                }

                DeathChildState& state = get_death_child_state();
                state.is_child = true;
                state.target_index = opts.death_index;
                state.current_index = 0;
                state.test_full_name = opts.death_child_name;

                RuntimePolicy policy = target->options.runtime_policy;
                if(policy == RuntimePolicy::auto_init && config.default_runtime_policy == RuntimePolicy::manual)
                {
                    policy = RuntimePolicy::manual;
                }

                RuntimeSession session;
                TestVector<TestEnvironment*> envs = collect_environments();
                if(policy == RuntimePolicy::auto_init)
                {
                    TestString err;
                    if(!session.bring_up(config, envs, err))
                    {
                        std::fprintf(stderr, "%s\n", err.c_str());
                        std::fflush(stderr);
                        return 2;
                    }
                }

                ActiveTestContext& ctx = get_active_test_context();
                {
                    LockGuard guard(ctx.lock);
                    ctx.active = true;
                    ctx.break_on_fail = false;
                    ctx.skipped = false;
                    ctx.full_name = opts.death_child_name;
                    ctx.skip_reason.clear();
                    ctx.failures.clear();
                }

                target->fn();

                session.tear_down(config);
                if(Luna::is_initialized())
                {
                    Luna::close();
                }
                return 0;
            }
        }

        LUNA_TEST_API i32 run_tests(int argc, const char* argv[], const RunConfig& config)
        {
            RunnerOptions opts;
            TestString parse_err;
            if(!parse_args(argc, argv, opts, parse_err))
            {
                std::fprintf(stderr, "Error: %s\n", parse_err.c_str());
                std::fflush(stderr);
                return 2;
            }
            if(opts.show_help)
            {
                print_help((argc > 0 && argv) ? argv[0] : "test");
                return 0;
            }
            if(opts.is_death_child)
            {
                return run_death_child(opts, config);
            }

            ScopedAssertConfig assert_cfg(true);
            TestVector<const TestCaseNode*> all_tests = collect_sorted_tests();
            TestVector<const TestCaseNode*> selected;
            u32 disabled_skipped = 0;

            for(const TestCaseNode* node : all_tests)
            {
                TestString full = make_full_test_name(node);
                if(!filter_match(opts.filter, full)) continue;
                if(!tags_match(node->options.tags, opts.include_tags, opts.exclude_tags)) continue;
                if(node->options.disabled && !opts.run_disabled)
                {
                    ++disabled_skipped;
                    continue;
                }
                selected.push_back(node);
            }

            if(opts.list_json)
            {
                report_list_json(selected);
                return 0;
            }
            if(opts.list_only)
            {
                report_list_text(selected);
                return 0;
            }

            u64 seed = opts.has_seed ? opts.seed : monotonic_ns();
            if(opts.shuffle)
            {
                shuffle_tests(selected, seed);
            }

            RunSummary summary;
            summary.suite_name = derive_suite_name(config, argc, argv);
            summary.total_registered = static_cast<u32>(all_tests.size());
            summary.total_selected = static_cast<u32>(selected.size());
            summary.disabled_skipped = disabled_skipped;
            summary.seed = seed;
            summary.shuffled = opts.shuffle;

            bool check_leaks_global = config.check_memory_leaks || opts.check_leaks;
            TestVector<TestEnvironment*> envs = collect_environments();
            RuntimeSession session;

            u64 suite_start_ns = monotonic_ns();
            bool abort_early = false;
            TestString env_error;

            for(u32 iter = 0; iter < opts.repeat && !abort_early; ++iter)
            {
                for(usize i = 0; i < selected.size() && !abort_early; ++i)
                {
                    const TestCaseNode* node = selected[i];
                    TestString full = make_full_test_name(node);
                    RuntimePolicy policy = node->options.runtime_policy;
                    if(policy == RuntimePolicy::auto_init && config.default_runtime_policy == RuntimePolicy::manual)
                    {
                        policy = RuntimePolicy::manual;
                    }

                    if(policy == RuntimePolicy::manual)
                    {
                        session.tear_down(config);
                        if(Luna::is_initialized())
                        {
                            Luna::close();
                        }
                    }
                    else
                    {
                        if(!session.bring_up(config, envs, env_error))
                        {
                            TestResultRecord fail_rec;
                            fail_rec.node = node;
                            fail_rec.full_name = full;
                            fail_rec.outcome = TestOutcome::failed;
                            fail_rec.repeat_iteration = iter;
                            FailureRecord fr;
                            fr.kind = FailureKind::unexpected_error;
                            fr.file = node->file ? node->file : "";
                            fr.line = node->line;
                            fr.message = env_error;
                            fail_rec.failures.push_back(move(fr));
                            summary.results.push_back(move(fail_rec));
                            ++summary.total_executed;
                            ++summary.failed;
                            abort_early = true;
                            break;
                        }
                    }

                    ActiveTestContext& ctx = get_active_test_context();
                    {
                        LockGuard guard(ctx.lock);
                        ctx.active = true;
                        ctx.break_on_fail = opts.break_on_fail;
                        ctx.skipped = false;
                        ctx.full_name = full;
                        ctx.skip_reason.clear();
                        ctx.failures.clear();
                    }

                    u64 test_start_ns = monotonic_ns();
                    {
                        bool track_leaks = check_leaks_global && node->options.check_memory_leaks &&
                            policy == RuntimePolicy::auto_init && ScopedMemoryLeakCheck::is_profiler_enabled();
                        if(track_leaks)
                        {
                            ScopedMemoryLeakCheck leak_guard(true, node->file, node->line);
                            node->fn();
                        }
                        else
                        {
                            node->fn();
                        }
                    }
                    u64 test_end_ns = monotonic_ns();

                    if(policy == RuntimePolicy::manual && Luna::is_initialized())
                    {
                        record_failure(
                            FailureKind::unexpected_error,
                            node->file,
                            node->line,
                            "manual_runtime_cleanup",
                            "Manual-runtime test returned while Luna Runtime was still initialized; closing automatically.");
                        Luna::close();
                    }

                    TestResultRecord record;
                    record.node = node;
                    record.full_name = full;
                    record.repeat_iteration = iter;
                    record.duration_ms = static_cast<f64>(test_end_ns - test_start_ns) / 1000000.0;

                    {
                        LockGuard guard(ctx.lock);
                        ctx.active = false;
                        if(!ctx.failures.empty())
                        {
                            record.outcome = TestOutcome::failed;
                            record.failures = move(ctx.failures);
                        }
                        else if(ctx.skipped)
                        {
                            record.outcome = TestOutcome::skipped;
                            record.skip_reason = move(ctx.skip_reason);
                        }
                        else
                        {
                            record.outcome = TestOutcome::passed;
                        }
                        ctx.failures.clear();
                        ctx.skip_reason.clear();
                        ctx.full_name.clear();
                    }

                    ++summary.total_executed;
                    if(record.outcome == TestOutcome::passed) ++summary.passed;
                    else if(record.outcome == TestOutcome::skipped) ++summary.skipped;
                    else
                    {
                        ++summary.failed;
                        if(opts.fail_fast) abort_early = true;
                    }
                    summary.results.push_back(move(record));
                }
            }

            session.tear_down(config);
            if(Luna::is_initialized())
            {
                Luna::close();
            }

            u64 suite_end_ns = monotonic_ns();
            summary.total_duration_ms = static_cast<f64>(suite_end_ns - suite_start_ns) / 1000000.0;

            if(!opts.report_file.empty())
            {
                TestString report_data;
                if(opts.reporter == ReporterKind::json)
                {
                    build_json_report(summary, report_data);
                }
                else if(opts.reporter == ReporterKind::junit)
                {
                    build_junit_report(summary, report_data);
                }
                else
                {
                    build_text_report(summary, report_data);
                }

                TestString write_err;
                if(!write_text_file(opts.report_file.c_str(), report_data.data(), report_data.size(), write_err))
                {
                    std::fprintf(stderr, "Error: %s\n", write_err.c_str());
                    std::fflush(stderr);
                    return 2;
                }
                // Also print human-readable summary to stdout for CI / orchestrator visibility.
                emit_text_report(summary, opts.color, stdout, true);
            }
            else
            {
                if(opts.reporter == ReporterKind::json)
                {
                    TestString report_data;
                    build_json_report(summary, report_data);
                    std::fwrite(report_data.data(), 1, report_data.size(), stdout);
                    std::fflush(stdout);
                }
                else if(opts.reporter == ReporterKind::junit)
                {
                    TestString report_data;
                    build_junit_report(summary, report_data);
                    std::fwrite(report_data.data(), 1, report_data.size(), stdout);
                    std::fflush(stdout);
                }
                else
                {
                    emit_text_report(summary, opts.color, stdout, true);
                }
            }

            return summary.failed > 0 ? 1 : 0;
        }
    }
}
