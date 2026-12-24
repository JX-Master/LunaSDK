/*!
* This file is a portion of LunaSDK.
* For conditions of distribution and use, see the disclaimer
* and license in LICENSE.txt
*
* @file Reporters.cpp
* @author JXMaster
* @date 2026/12/24
*/
#include <Luna/Runtime/PlatformDefines.hpp>
#define LUNA_TEST_API LUNA_EXPORT
#include "TestInternal.hpp"
#include <Luna/Runtime/Environment.hpp>
#include <Luna/Runtime/StdIO.hpp>
#include <Luna/Runtime/Unicode.hpp>
#include <cstdio>
#include <cstring>

#ifdef LUNA_PLATFORM_WINDOWS
#include <Luna/Runtime/Platform/Windows/MiniWin.hpp>
#else
#include <errno.h>
#include <sys/stat.h>
#endif

namespace Luna
{
    namespace Test
    {
        namespace
        {
            void append_json_escaped(TestString& out, const c8* str, usize len)
            {
                out.push_back('"');
                for(usize i = 0; i < len; ++i)
                {
                    u8 ch = static_cast<u8>(str[i]);
                    switch(ch)
                    {
                    case '\\': out.append("\\\\"); break;
                    case '"': out.append("\\\""); break;
                    case '\b': out.append("\\b"); break;
                    case '\f': out.append("\\f"); break;
                    case '\n': out.append("\\n"); break;
                    case '\r': out.append("\\r"); break;
                    case '\t': out.append("\\t"); break;
                    default:
                        if(ch < 0x20)
                        {
                            append_formatted(out, "\\u%04x", (unsigned)ch);
                        }
                        else
                        {
                            out.push_back(static_cast<c8>(ch));
                        }
                        break;
                    }
                }
                out.push_back('"');
            }

            void append_json_string(TestString& out, const TestString& str)
            {
                append_json_escaped(out, str.data(), str.size());
            }

            void append_json_cstr(TestString& out, const c8* str)
            {
                const c8* s = str ? str : "";
                append_json_escaped(out, s, std::strlen(s));
            }

            void append_xml_escaped(TestString& out, const c8* str, usize len)
            {
                for(usize i = 0; i < len; ++i)
                {
                    u8 ch = static_cast<u8>(str[i]);
                    switch(ch)
                    {
                    case '&': out.append("&amp;"); break;
                    case '<': out.append("&lt;"); break;
                    case '>': out.append("&gt;"); break;
                    case '"': out.append("&quot;"); break;
                    case '\'': out.append("&apos;"); break;
                    case '\n':
                    case '\r':
                    case '\t':
                        out.push_back(static_cast<c8>(ch));
                        break;
                    default:
                        if(ch < 0x20)
                        {
                            append_formatted(out, "\\x%02X", (unsigned)ch);
                        }
                        else
                        {
                            out.push_back(static_cast<c8>(ch));
                        }
                        break;
                    }
                }
            }

            void append_xml_string(TestString& out, const TestString& str)
            {
                append_xml_escaped(out, str.data(), str.size());
            }

            void append_xml_cstr(TestString& out, const c8* str)
            {
                const c8* s = str ? str : "";
                append_xml_escaped(out, s, std::strlen(s));
            }

            bool ensure_parent_directory(const c8* file_path, TestString& out_error)
            {
                if(!file_path || !file_path[0])
                {
                    out_error = "Report file path is empty.";
                    return false;
                }
                const c8* last_sep = nullptr;
                for(const c8* p = file_path; *p; ++p)
                {
                    if(*p == '/' || *p == '\\')
                    {
                        last_sep = p;
                    }
                }
                if(!last_sep || last_sep == file_path)
                {
                    return true;
                }
                TestString dir;
                dir.assign(file_path, static_cast<usize>(last_sep - file_path));

#ifdef LUNA_PLATFORM_WINDOWS
                usize wlen = utf8_to_utf16_len(dir.c_str()) + 1;
                wchar_t* wdir = static_cast<wchar_t*>(std::malloc(sizeof(wchar_t) * wlen));
                if(!wdir)
                {
                    out_error = "Out of memory allocating directory buffer.";
                    return false;
                }
                utf8_to_utf16(reinterpret_cast<c16*>(wdir), wlen, dir.c_str());
                // Create each intermediate prefix.
                for(wchar_t* p = wdir; *p; ++p)
                {
                    if(*p == L'/' || *p == L'\\')
                    {
                        // Skip drive root (e.g. "C:\").
                        if(p == wdir || (p == wdir + 2 && wdir[1] == L':'))
                        {
                            continue;
                        }
                        wchar_t saved = *p;
                        *p = L'\0';
                        ::CreateDirectoryW(wdir, nullptr);
                        *p = saved;
                    }
                }
                BOOL ok_dir = ::CreateDirectoryW(wdir, nullptr);
                DWORD err = ok_dir ? ERROR_SUCCESS : ::GetLastError();
                std::free(wdir);
                if(!ok_dir && err != ERROR_ALREADY_EXISTS)
                {
                    append_formatted(out_error, "Failed to create report directory '%s' (Win32 error %lu).", dir.c_str(), (unsigned long)err);
                    return false;
                }
                return true;
#else
                for(usize i = 1; i < dir.size(); ++i)
                {
                    if(dir[i] == '/')
                    {
                        dir[i] = '\0';
                        ::mkdir(dir.c_str(), 0755);
                        dir[i] = '/';
                    }
                }
                if(::mkdir(dir.c_str(), 0755) != 0 && errno != EEXIST)
                {
                    append_formatted(out_error, "Failed to create report directory '%s' (errno %d).", dir.c_str(), errno);
                    return false;
                }
                return true;
#endif
            }

            bool should_use_color(ColorMode mode, bool allow_color)
            {
                if(!allow_color || mode == ColorMode::never) return false;
                if(mode == ColorMode::always) return true;
                const c8* no_color = get_environment_variable("NO_COLOR");
                bool has_no_color = (no_color != nullptr);
                release_environment_variable_string(no_color);
                if(has_no_color) return false;
                if(!is_standard_stream_tty(StandardStream::output)) return false;
                return enable_standard_stream_virtual_terminal(StandardStream::output);
            }

            void format_failure_details(const FailureRecord& f, TestString& out)
            {
                if(!f.expression.empty())
                {
                    append_formatted(out, "    expr     : %s\n", f.expression.c_str());
                }
                if(!f.expected.empty())
                {
                    append_formatted(out, "    expected : %s\n", f.expected.c_str());
                }
                if(!f.actual.empty())
                {
                    append_formatted(out, "    actual   : %s\n", f.actual.c_str());
                }
                if(!f.message.empty())
                {
                    append_formatted(out, "    message  : %s\n", f.message.c_str());
                }
                for(const TraceRecord& trace : f.traces)
                {
                    append_formatted(out, "    trace    : %s:%u: %s\n",
                        trace.file.c_str(), trace.line, trace.message.c_str());
                }
            }
        }

        void report_list_text(const TestVector<const TestCaseNode*>& tests)
        {
            for(const TestCaseNode* node : tests)
            {
                TestString full = make_full_test_name(node);
                std::fprintf(stdout, "%s", full.c_str());
                if(node->options.tags && node->options.tags[0])
                {
                    std::fprintf(stdout, " [tags: %s]", node->options.tags);
                }
                if(node->options.runtime_policy == RuntimePolicy::manual)
                {
                    std::fprintf(stdout, " [manual-runtime]");
                }
                if(node->options.disabled)
                {
                    std::fprintf(stdout, " [disabled]");
                }
                std::fprintf(stdout, "\n");
            }
            std::fflush(stdout);
        }

        void report_list_json(const TestVector<const TestCaseNode*>& tests)
        {
            TestString out;
            out.append("{\"tests\":[");
            for(usize i = 0; i < tests.size(); ++i)
            {
                const TestCaseNode* node = tests[i];
                if(i > 0) out.push_back(',');
                TestString full = make_full_test_name(node);
                TestVector<TestString> tags;
                split_tags(node->options.tags, tags);
                out.append("{\"name\":");
                append_json_string(out, full);
                out.append(",\"suite\":");
                append_json_cstr(out, node->suite);
                out.append(",\"case\":");
                append_json_cstr(out, node->name);
                out.append(",\"file\":");
                append_json_cstr(out, node->file);
                append_formatted(out, ",\"line\":%u,\"runtime_policy\":\"%s\",\"disabled\":%s,\"tags\":[",
                    (unsigned)node->line,
                    node->options.runtime_policy == RuntimePolicy::manual ? "manual" : "auto_init",
                    node->options.disabled ? "true" : "false");
                for(usize t = 0; t < tags.size(); ++t)
                {
                    if(t > 0) out.push_back(',');
                    append_json_string(out, tags[t]);
                }
                out.append("]}");
            }
            out.append("]}\n");
            std::fwrite(out.data(), 1, out.size(), stdout);
            std::fflush(stdout);
        }

        void build_text_report(const RunSummary& summary, TestString& out)
        {
            out.clear();
            if(summary.total_selected == 0)
            {
                append_formatted(out, "[==========] 0 tests matched filters (%u registered, %u disabled).\n",
                    (unsigned)summary.total_registered,
                    (unsigned)summary.disabled_skipped);
                return;
            }
            append_formatted(out, "[==========] Running %u test(s) from %s.\n",
                (unsigned)summary.total_executed,
                summary.suite_name.empty() ? "TestSuite" : summary.suite_name.c_str());
            if(summary.shuffled)
            {
                append_formatted(out, "[  SEED    ] %llu\n", (unsigned long long)summary.seed);
            }
            for(const TestResultRecord& r : summary.results)
            {
                if(r.outcome == TestOutcome::passed)
                {
                    append_formatted(out, "[  PASSED  ] %s (%.2f ms)\n", r.full_name.c_str(), r.duration_ms);
                }
                else if(r.outcome == TestOutcome::skipped)
                {
                    append_formatted(out, "[  SKIPPED ] %s", r.full_name.c_str());
                    if(!r.skip_reason.empty())
                    {
                        append_formatted(out, " (%s)", r.skip_reason.c_str());
                    }
                    append_formatted(out, " (%.2f ms)\n", r.duration_ms);
                }
                else
                {
                    append_formatted(out, "[  FAILED  ] %s (%.2f ms)\n", r.full_name.c_str(), r.duration_ms);
                    for(const FailureRecord& f : r.failures)
                    {
                        append_formatted(out, "  %s:%u: [%s]\n",
                            f.file.c_str(), (unsigned)f.line, failure_kind_name(f.kind));
                        format_failure_details(f, out);
                    }
                }
            }
            append_formatted(out, "[==========] %u ran, %u passed, %u failed, %u skipped (%.2f ms).\n",
                (unsigned)summary.total_executed,
                (unsigned)summary.passed,
                (unsigned)summary.failed,
                (unsigned)summary.skipped,
                summary.total_duration_ms);
        }

        void emit_text_report(const RunSummary& summary, ColorMode color_mode, FILE* out_stream, bool allow_color)
        {
            bool use_color = should_use_color(color_mode, allow_color);
            const c8* c_green = use_color ? "\x1b[32m" : "";
            const c8* c_red = use_color ? "\x1b[31m" : "";
            const c8* c_yellow = use_color ? "\x1b[33m" : "";
            const c8* c_reset = use_color ? "\x1b[0m" : "";

            if(summary.total_selected == 0)
            {
                std::fprintf(out_stream, "[==========] 0 tests matched filters (%u registered, %u disabled).\n",
                    (unsigned)summary.total_registered,
                    (unsigned)summary.disabled_skipped);
                std::fflush(out_stream);
                return;
            }

            std::fprintf(out_stream, "[==========] Running %u test(s) from %s.\n",
                (unsigned)summary.total_executed,
                summary.suite_name.empty() ? "TestSuite" : summary.suite_name.c_str());
            if(summary.shuffled)
            {
                std::fprintf(out_stream, "[  SEED    ] %llu\n", (unsigned long long)summary.seed);
            }

            for(const TestResultRecord& r : summary.results)
            {
                if(r.outcome == TestOutcome::passed)
                {
                    std::fprintf(out_stream, "%s[  PASSED  ]%s %s (%.2f ms)\n",
                        c_green, c_reset, r.full_name.c_str(), r.duration_ms);
                }
                else if(r.outcome == TestOutcome::skipped)
                {
                    std::fprintf(out_stream, "%s[  SKIPPED ]%s %s",
                        c_yellow, c_reset, r.full_name.c_str());
                    if(!r.skip_reason.empty())
                    {
                        std::fprintf(out_stream, " (%s)", r.skip_reason.c_str());
                    }
                    std::fprintf(out_stream, " (%.2f ms)\n", r.duration_ms);
                }
                else
                {
                    std::fprintf(out_stream, "%s[  FAILED  ]%s %s (%.2f ms)\n",
                        c_red, c_reset, r.full_name.c_str(), r.duration_ms);
                    for(const FailureRecord& f : r.failures)
                    {
                        std::fprintf(out_stream, "  %s:%u: [%s]\n",
                            f.file.c_str(), (unsigned)f.line, failure_kind_name(f.kind));
                        TestString details;
                        format_failure_details(f, details);
                        std::fwrite(details.data(), 1, details.size(), out_stream);
                    }
                }
            }

            std::fprintf(out_stream, "[==========] %u ran, %u passed, %u failed, %u skipped (%.2f ms).\n",
                (unsigned)summary.total_executed,
                (unsigned)summary.passed,
                (unsigned)summary.failed,
                (unsigned)summary.skipped,
                summary.total_duration_ms);
            std::fflush(out_stream);
        }

        void build_json_report(const RunSummary& summary, TestString& out)
        {
            out.clear();
            out.append("{\"suite\":");
            append_json_string(out, summary.suite_name);
            append_formatted(out,
                ",\"registered\":%u,\"selected\":%u,\"executed\":%u,\"passed\":%u,\"failed\":%u,\"skipped\":%u,\"disabled_skipped\":%u,\"shuffled\":%s,\"seed\":%llu,\"duration_ms\":%.3f,\"results\":[",
                (unsigned)summary.total_registered,
                (unsigned)summary.total_selected,
                (unsigned)summary.total_executed,
                (unsigned)summary.passed,
                (unsigned)summary.failed,
                (unsigned)summary.skipped,
                (unsigned)summary.disabled_skipped,
                summary.shuffled ? "true" : "false",
                (unsigned long long)summary.seed,
                summary.total_duration_ms);

            for(usize i = 0; i < summary.results.size(); ++i)
            {
                const TestResultRecord& r = summary.results[i];
                if(i > 0) out.push_back(',');
                const c8* status = r.outcome == TestOutcome::passed ? "passed"
                    : (r.outcome == TestOutcome::skipped ? "skipped" : "failed");
                out.append("{\"name\":");
                append_json_string(out, r.full_name);
                out.append(",\"suite\":");
                append_json_cstr(out, r.node ? r.node->suite : "");
                out.append(",\"case\":");
                append_json_cstr(out, r.node ? r.node->name : "");
                append_formatted(out, ",\"status\":\"%s\",\"duration_ms\":%.3f,\"iteration\":%u",
                    status, r.duration_ms, (unsigned)r.repeat_iteration);
                if(!r.skip_reason.empty())
                {
                    out.append(",\"skip_reason\":");
                    append_json_string(out, r.skip_reason);
                }
                out.append(",\"failures\":[");
                for(usize fi = 0; fi < r.failures.size(); ++fi)
                {
                    const FailureRecord& f = r.failures[fi];
                    if(fi > 0) out.push_back(',');
                    out.append("{\"kind\":");
                    append_json_cstr(out, failure_kind_name(f.kind));
                    out.append(",\"file\":");
                    append_json_string(out, f.file);
                    append_formatted(out, ",\"line\":%u,\"expression\":", (unsigned)f.line);
                    append_json_string(out, f.expression);
                    out.append(",\"expected\":");
                    append_json_string(out, f.expected);
                    out.append(",\"actual\":");
                    append_json_string(out, f.actual);
                    out.append(",\"message\":");
                    append_json_string(out, f.message);
                    out.append(",\"traces\":[");
                    for(usize ti = 0; ti < f.traces.size(); ++ti)
                    {
                        const TraceRecord& t = f.traces[ti];
                        if(ti > 0) out.push_back(',');
                        out.append("{\"file\":");
                        append_json_string(out, t.file);
                        append_formatted(out, ",\"line\":%u,\"message\":", (unsigned)t.line);
                        append_json_string(out, t.message);
                        out.push_back('}');
                    }
                    out.append("]}");
                }
                out.append("]}");
            }
            out.append("]}\n");
        }

        void build_junit_report(const RunSummary& summary, TestString& out)
        {
            out.clear();
            f64 total_sec = summary.total_duration_ms / 1000.0;
            out.append("<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n");
            append_formatted(out, "<testsuites name=\"");
            append_xml_string(out, summary.suite_name);
            append_formatted(out, "\" tests=\"%u\" failures=\"%u\" errors=\"0\" skipped=\"%u\" time=\"%.6f\">\n",
                (unsigned)summary.total_executed,
                (unsigned)summary.failed,
                (unsigned)summary.skipped,
                total_sec);

            append_formatted(out, "  <testsuite name=\"");
            append_xml_string(out, summary.suite_name);
            append_formatted(out, "\" tests=\"%u\" failures=\"%u\" errors=\"0\" skipped=\"%u\" time=\"%.6f\">\n",
                (unsigned)summary.total_executed,
                (unsigned)summary.failed,
                (unsigned)summary.skipped,
                total_sec);

            for(const TestResultRecord& r : summary.results)
            {
                f64 case_sec = r.duration_ms / 1000.0;
                out.append("    <testcase classname=\"");
                append_xml_cstr(out, r.node ? r.node->suite : summary.suite_name.c_str());
                out.append("\" name=\"");
                append_xml_cstr(out, r.node ? r.node->name : r.full_name.c_str());
                append_formatted(out, "\" time=\"%.6f\"", case_sec);
                if(r.outcome == TestOutcome::passed)
                {
                    out.append(" />\n");
                }
                else if(r.outcome == TestOutcome::skipped)
                {
                    out.append(">\n      <skipped message=\"");
                    append_xml_string(out, r.skip_reason);
                    out.append("\" />\n    </testcase>\n");
                }
                else
                {
                    out.append(">\n");
                    for(const FailureRecord& f : r.failures)
                    {
                        out.append("      <failure type=\"");
                        append_xml_cstr(out, failure_kind_name(f.kind));
                        out.append("\" message=\"");
                        append_xml_string(out, f.expression.empty() ? f.message : f.expression);
                        out.append("\">");
                        TestString body;
                        append_formatted(body, "%s:%u: [%s]\n", f.file.c_str(), (unsigned)f.line, failure_kind_name(f.kind));
                        format_failure_details(f, body);
                        append_xml_string(out, body);
                        out.append("</failure>\n");
                    }
                    out.append("    </testcase>\n");
                }
            }

            out.append("  </testsuite>\n</testsuites>\n");
        }

        bool write_text_file(const c8* path, const c8* data, usize size, TestString& out_error)
        {
            if(!ensure_parent_directory(path, out_error))
            {
                return false;
            }
#ifdef LUNA_PLATFORM_WINDOWS
            usize wlen = utf8_to_utf16_len(path) + 1;
            wchar_t* wpath = static_cast<wchar_t*>(std::malloc(sizeof(wchar_t) * wlen));
            if(!wpath)
            {
                out_error = "Out of memory allocating report path.";
                return false;
            }
            utf8_to_utf16(reinterpret_cast<c16*>(wpath), wlen, path);
            FILE* fp = nullptr;
            errno_t open_err = _wfopen_s(&fp, wpath, L"wb");
            std::free(wpath);
            if(open_err != 0 || !fp)
            {
                append_formatted(out_error, "Failed to open report file '%s' for writing.", path);
                return false;
            }
#else
            FILE* fp = std::fopen(path, "wb");
            if(!fp)
            {
                append_formatted(out_error, "Failed to open report file '%s' for writing.", path);
                return false;
            }
#endif
            usize written = size > 0 ? std::fwrite(data, 1, size, fp) : 0;
            int close_res = std::fclose(fp);
            if(written != size || close_res != 0)
            {
                append_formatted(out_error, "Failed to write complete report file '%s'.", path);
                return false;
            }
            return true;
        }
    }
}
