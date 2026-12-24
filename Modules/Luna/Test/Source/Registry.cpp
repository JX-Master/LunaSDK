/*!
* This file is a portion of LunaSDK.
* For conditions of distribution and use, see the disclaimer
* and license in LICENSE.txt
*
* @file Registry.cpp
* @author JXMaster
* @date 2026/12/24
*/
#include <Luna/Runtime/PlatformDefines.hpp>
#define LUNA_TEST_API LUNA_EXPORT
#include "TestInternal.hpp"
#include <cctype>
#include <cstring>

namespace Luna
{
    namespace Test
    {
        namespace
        {
            TestCaseNode* g_test_head = nullptr;
            TestEnvironmentNode* g_env_head = nullptr;
            TestVector<TestEnvironment*>* g_dynamic_envs = nullptr;
            SpinLock g_registry_lock;

            i32 compare_cstr(const c8* a, const c8* b)
            {
                const c8* sa = a ? a : "";
                const c8* sb = b ? b : "";
                return std::strcmp(sa, sb);
            }

            i32 compare_cstr_ci(const c8* a, const c8* b)
            {
                const unsigned char* pa = reinterpret_cast<const unsigned char*>(a ? a : "");
                const unsigned char* pb = reinterpret_cast<const unsigned char*>(b ? b : "");
                while(*pa && *pb)
                {
                    int ca = std::tolower(*pa);
                    int cb = std::tolower(*pb);
                    if(ca != cb) return ca < cb ? -1 : 1;
                    ++pa;
                    ++pb;
                }
                if(*pa == *pb) return 0;
                return *pa < *pb ? -1 : 1;
            }

            bool test_node_less(const TestCaseNode* a, const TestCaseNode* b)
            {
                i32 c = compare_cstr(a->suite, b->suite);
                if(c != 0) return c < 0;
                c = compare_cstr(a->name, b->name);
                if(c != 0) return c < 0;
                c = compare_cstr(a->file, b->file);
                if(c != 0) return c < 0;
                return a->line < b->line;
            }

            bool wildcard_match_span(const c8* pat, const c8* pat_end, const c8* text)
            {
                const c8* p = pat;
                const c8* t = text;
                const c8* star = nullptr;
                const c8* match = nullptr;

                while(*t)
                {
                    if(p < pat_end && (*p == '?' || *p == *t))
                    {
                        ++p;
                        ++t;
                    }
                    else if(p < pat_end && *p == '*')
                    {
                        star = p++;
                        match = t;
                    }
                    else if(star)
                    {
                        p = star + 1;
                        t = ++match;
                    }
                    else
                    {
                        return false;
                    }
                }
                while(p < pat_end && *p == '*')
                {
                    ++p;
                }
                return p == pat_end;
            }
        }

        LUNA_TEST_API void register_test(TestCaseNode* node)
        {
            if(!node) return;
            LockGuard guard(g_registry_lock);
            node->next = g_test_head;
            g_test_head = node;
        }

        LUNA_TEST_API void register_environment(TestEnvironmentNode* node)
        {
            if(!node || !node->environment) return;
            LockGuard guard(g_registry_lock);
            node->next = g_env_head;
            g_env_head = node;
        }

        LUNA_TEST_API void add_environment(TestEnvironment* environment)
        {
            if(!environment) return;
            LockGuard guard(g_registry_lock);
            if(!g_dynamic_envs)
            {
                void* mem = std::malloc(sizeof(TestVector<TestEnvironment*>));
                g_dynamic_envs = new (mem) TestVector<TestEnvironment*>();
            }
            g_dynamic_envs->push_back(environment);
        }

        TestVector<const TestCaseNode*> collect_sorted_tests()
        {
            TestVector<const TestCaseNode*> list;
            {
                LockGuard guard(g_registry_lock);
                for(const TestCaseNode* node = g_test_head; node != nullptr; node = node->next)
                {
                    list.push_back(node);
                }
            }
            // Insertion sort avoids pulling in <algorithm> and handles duplicate-free deterministic ordering cleanly.
            for(usize i = 1; i < list.size(); ++i)
            {
                const TestCaseNode* key = list[i];
                usize j = i;
                while(j > 0 && test_node_less(key, list[j - 1]))
                {
                    list[j] = list[j - 1];
                    --j;
                }
                list[j] = key;
            }
            return list;
        }

        TestVector<TestEnvironment*> collect_environments()
        {
            TestVector<TestEnvironment*> envs;
            {
                LockGuard guard(g_registry_lock);
                for(TestEnvironmentNode* node = g_env_head; node != nullptr; node = node->next)
                {
                    if(node->environment)
                    {
                        envs.push_back(node->environment);
                    }
                }
                // Reverse intrusive-list order so environments register in deterministic forward order.
                for(usize i = 0, j = envs.size(); i < j; ++i)
                {
                    --j;
                    TestEnvironment* tmp = envs[i];
                    envs[i] = envs[j];
                    envs[j] = tmp;
                }
                if(g_dynamic_envs)
                {
                    for(TestEnvironment* env : *g_dynamic_envs)
                    {
                        if(env) envs.push_back(env);
                    }
                }
            }
            return envs;
        }

        TestString make_full_test_name(const TestCaseNode* node)
        {
            TestString full;
            if(node)
            {
                if(node->suite) full.append(node->suite);
                full.push_back('.');
                if(node->name) full.append(node->name);
            }
            return full;
        }

        void split_tags(const c8* tags_str, TestVector<TestString>& out_tags)
        {
            out_tags.clear();
            if(!tags_str || !tags_str[0]) return;
            const c8* cur = tags_str;
            while(*cur)
            {
                while(*cur && (*cur == ',' || *cur == ';' || std::isspace(static_cast<unsigned char>(*cur))))
                {
                    ++cur;
                }
                const c8* start = cur;
                while(*cur && *cur != ',' && *cur != ';')
                {
                    ++cur;
                }
                const c8* end = cur;
                while(end > start && std::isspace(static_cast<unsigned char>(*(end - 1))))
                {
                    --end;
                }
                if(end > start)
                {
                    TestString tag;
                    tag.assign(start, static_cast<usize>(end - start));
                    out_tags.push_back(move(tag));
                }
            }
        }

        static bool tag_list_contains(const TestVector<TestString>& list, const c8* needle)
        {
            for(const TestString& item : list)
            {
                if(compare_cstr_ci(item.c_str(), needle) == 0)
                {
                    return true;
                }
            }
            return false;
        }

        bool tags_match(const c8* test_tags, const TestString& include_tags, const TestString& exclude_tags)
        {
            TestVector<TestString> parsed_test_tags;
            split_tags(test_tags, parsed_test_tags);

            if(!include_tags.empty())
            {
                TestVector<TestString> required;
                split_tags(include_tags.c_str(), required);
                if(!required.empty())
                {
                    bool matched_any = false;
                    for(const TestString& req : required)
                    {
                        if(tag_list_contains(parsed_test_tags, req.c_str()))
                        {
                            matched_any = true;
                            break;
                        }
                    }
                    if(!matched_any) return false;
                }
            }

            if(!exclude_tags.empty())
            {
                TestVector<TestString> excluded;
                split_tags(exclude_tags.c_str(), excluded);
                for(const TestString& ex : excluded)
                {
                    if(tag_list_contains(parsed_test_tags, ex.c_str()))
                    {
                        return false;
                    }
                }
            }

            return true;
        }

        bool wildcard_match(const c8* pattern, const c8* text)
        {
            if(!pattern || !text) return false;
            return wildcard_match_span(pattern, pattern + std::strlen(pattern), text);
        }

        bool filter_match(const TestString& filter, const TestString& full_name)
        {
            if(filter.empty()) return true;
            const c8* str = filter.c_str();
            const c8* dash = std::strchr(str, '-');
            const c8* pos_end = dash ? dash : (str + filter.size());
            const c8* neg_start = dash ? (dash + 1) : nullptr;

            bool has_positive = false;
            bool matched_positive = false;
            const c8* cur = str;
            while(cur < pos_end)
            {
                const c8* sep = cur;
                while(sep < pos_end && *sep != ':' && *sep != ',') ++sep;
                if(sep > cur)
                {
                    has_positive = true;
                    if(wildcard_match_span(cur, sep, full_name.c_str()))
                    {
                        matched_positive = true;
                    }
                }
                cur = (sep < pos_end) ? (sep + 1) : sep;
            }

            if(has_positive && !matched_positive)
            {
                return false;
            }

            if(neg_start)
            {
                cur = neg_start;
                while(*cur)
                {
                    const c8* sep = cur;
                    while(*sep && *sep != ':' && *sep != ',') ++sep;
                    if(sep > cur && wildcard_match_span(cur, sep, full_name.c_str()))
                    {
                        return false;
                    }
                    cur = *sep ? (sep + 1) : sep;
                }
            }

            return true;
        }
    }
}
