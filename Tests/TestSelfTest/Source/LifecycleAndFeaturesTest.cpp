/*!
* This file is a portion of LunaSDK.
* For conditions of distribution and use, see the disclaimer
* and license in LICENSE.txt
*
* @file LifecycleAndFeaturesTest.cpp
* @author JXMaster
* @date 2026/12/24
*/
#include <Luna/Test/Test.hpp>
#include <Luna/Runtime/File.hpp>
#include <Luna/Runtime/Memory.hpp>
#include <Luna/Runtime/Runtime.hpp>
#include <Luna/Runtime/Thread.hpp>
#include <cstdio>

using namespace Luna;

namespace
{
    u32 g_env_setup_count = 0;
    u32 g_env_teardown_count = 0;
    bool g_raii_destroyed_on_require_failure = false;

    class SampleEnvironment : public Test::TestEnvironment
    {
    public:
        const c8* get_name() const override { return "SampleEnvironment"; }
        void set_up() override
        {
            luexpect_true(Luna::is_initialized());
            ++g_env_setup_count;
        }
        void tear_down() override
        {
            ++g_env_teardown_count;
        }
    };

    LUNA_TEST_ENVIRONMENT(SampleEnvironment);

    class SampleFixture : public Test::TestFixture
    {
    public:
        i32 value = 0;
        bool setup_called = false;

        void set_up() override
        {
            value = 42;
            setup_called = true;
        }

        void tear_down() override
        {
            value = -1;
        }
    };

    struct RaIIFlagGuard
    {
        bool* flag;
        explicit RaIIFlagGuard(bool* f) : flag(f) {}
        ~RaIIFlagGuard()
        {
            *flag = true;
            std::fprintf(stderr, "RAII_GUARD_DESTROYED\n");
            std::fflush(stderr);
        }
    };

    struct ThreadCheckArgs
    {
        i32 id = 0;
    };

    void thread_expect_worker(void* userdata)
    {
        auto* args = static_cast<ThreadCheckArgs*>(userdata);
        for(i32 i = 0; i < 64; ++i)
        {
            luexpect_eq(args->id + i, args->id + i);
        }
    }
}

LUNA_TEST_F(SampleFixture, RunsSetupAndBody)
{
    luexpect_true(setup_called);
    luexpect_eq(value, 42);
    luexpect_ge(g_env_setup_count, 1u);
}

LUNA_TEST_F_EX(SampleFixture, SupportsTagsAndOptions, { .tags = "unit,fixture" })
{
    luexpect_eq(value, 42);
}

LUNA_TEST_EX(Lifecycle, ManualRuntimeControl, { .tags = "lifecycle", .runtime_policy = ::Luna::Test::RuntimePolicy::manual })
{
    // Runner must close Runtime before entering a manual test.
    luexpect_false(Luna::is_initialized());
    lurequire_ok(Luna::init());
    luexpect_true(Luna::is_initialized());
    Luna::close();
    luexpect_false(Luna::is_initialized());
}

LUNA_TEST(Lifecycle, AutoInitRestoredAfterManual)
{
    luexpect_true(Luna::is_initialized());
    luexpect_ge(g_env_setup_count, 1u);
}

LUNA_TEST(Features, ScopedTempDirLifecycle)
{
    Test::TestString auto_path;
    {
        Test::ScopedTempDir dir("LunaTestAuto");
        lurequire_true(dir.valid());
        lurequire_ok(dir.errcode());
        auto_path = dir.c_str();
        luexpect_ok(get_file_attribute(auto_path.c_str()));

        Test::TestString file_path = dir.child_path("sample.txt");
        lurequire_unwrap(file, open_file(file_path.c_str(), FileOpenFlag::write, FileCreationMode::create_always));
        const c8* content = "hello temp";
        lurequire_ok(file->write(content, 10));
        file.reset();
        luexpect_ok(get_file_attribute(file_path.c_str()));
    }
    luexpect_err(get_file_attribute(auto_path.c_str()), E_NOT_FOUND);

    Test::TestString kept_path;
    {
        Test::ScopedTempDir kept("LunaTestKept");
        lurequire_true(kept.valid());
        kept_path = kept.c_str();
        kept.keep(true);
    }
    luexpect_ok(get_file_attribute(kept_path.c_str()));
    luexpect_ok(delete_file_recursive(kept_path.c_str()));
}

LUNA_TEST(Features, ScopedMemoryLeakCheckBehavior)
{
    if(!Test::ScopedMemoryLeakCheck::is_profiler_enabled())
    {
        luskip("Memory profiler is disabled in this build.");
    }

    // Balanced allocation inside scope reports zero leaks.
    {
        Test::ScopedMemoryLeakCheck guard(true, luna_u8_string(__FILE__), __LINE__);
        void* p = memalloc(64);
        luexpect_true(p != nullptr);
        memfree(p);
        Test::MemoryLeakStats stats = guard.finish();
        luexpect_eq(stats.leaked_allocations, 0u);
        luexpect_eq(stats.leaked_bytes, 0u);
    }

    // Freeing a pre-existing block must NOT mask a leak created inside the scope.
    void* pre_existing = memalloc(128);
    lurequire_true(pre_existing != nullptr);
    {
        Test::ScopedMemoryLeakCheck guard(false);
        memfree(pre_existing);
        void* leaked = memalloc(48);
        lurequire_true(leaked != nullptr);
        Test::MemoryLeakStats stats = guard.snapshot();
        luexpect_eq(stats.leaked_allocations, 1u);
        luexpect_ge(stats.leaked_bytes, 48u);
        memfree(leaked);
        stats = guard.finish();
        luexpect_eq(stats.leaked_allocations, 0u);
    }
}

LUNA_TEST(Features, MultithreadedAssertions)
{
    Ref<IThread> threads[4];
    ThreadCheckArgs args[4];
    for(i32 i = 0; i < 4; ++i)
    {
        args[i].id = i * 100;
        lurequire_unwrap(t, new_thread(thread_expect_worker, &args[i], "TestSelfAssertWorker"));
        threads[i] = move(t);
    }
    for(i32 i = 0; i < 4; ++i)
    {
        threads[i]->wait();
        threads[i].reset();
    }
}

LUNA_TEST(Features, SkipTestDemo)
{
    luskip("Demonstrating explicit skip status.");
    lufail("Unreachable after luskip.");
}

// Disabled helper tests invoked explicitly by DeathAndCliTest via subprocess.
LUNA_TEST_EX(SelfChild, MultipleExpectFailures, { .tags = "self-child", .disabled = true })
{
    luscoped_trace("checking multiple failures");
    luexpect_eq(1, 2);
    luexpect_streq("alpha", "beta");
    const u8 a[] = { 0x01, 0x02, 0x03 };
    const u8 b[] = { 0x01, 0xFF, 0x03 };
    luexpect_bytes_eq(a, sizeof(a), b, sizeof(b));
}

LUNA_TEST_EX(SelfChild, RequireUnwindsRaii, { .tags = "self-child", .disabled = true })
{
    g_raii_destroyed_on_require_failure = false;
    RaIIFlagGuard guard(&g_raii_destroyed_on_require_failure);
    lurequire_eq(10, 20);
    std::fprintf(stderr, "SHOULD_NOT_REACH_AFTER_REQUIRE\n");
}

LUNA_TEST_EX(SelfChild, IntentionalMemoryLeak, { .tags = "self-child", .disabled = true })
{
    if(!Test::ScopedMemoryLeakCheck::is_profiler_enabled())
    {
        luskip("Memory profiler disabled.");
    }
    void* leaked = memalloc(77);
    (void)leaked;
}

LUNA_TEST_EX(SelfChild, FailFastFirst, { .tags = "self-child,fail-fast", .disabled = true })
{
    luexpect_eq(1, 2);
}

LUNA_TEST_EX(SelfChild, FailFastSecond, { .tags = "self-child,fail-fast", .disabled = true })
{
    luexpect_true(true);
}

LUNA_TEST_EX(SelfChild, SurvivingDeathTest, { .tags = "self-child", .disabled = true })
{
    luexpect_death(
        do { volatile int x = 1; (void)x; } while(0),
        "never printed");
}
