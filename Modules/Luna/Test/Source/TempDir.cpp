/*!
* This file is a portion of LunaSDK.
* For conditions of distribution and use, see the disclaimer
* and license in LICENSE.txt
*
* @file TempDir.cpp
* @author JXMaster
* @date 2026/12/24
*/
#include <Luna/Runtime/PlatformDefines.hpp>
#define LUNA_TEST_API LUNA_EXPORT
#include "../TempDir.hpp"
#include "../Formatter.hpp"
#include <Luna/Runtime/Atomic.hpp>
#include <Luna/Runtime/File.hpp>
#include <Luna/Runtime/Guid.hpp>
#include <Luna/Runtime/Process.hpp>
#include <Luna/Runtime/Runtime.hpp>
#include <cstring>

namespace Luna
{
    namespace Test
    {
        namespace
        {
            u64 g_temp_dir_counter = 0;

            TestString join_native_path(const TestString& base, const c8* child)
            {
                TestString out = base;
                if(!child || !child[0]) return out;
                while(!out.empty() && (out.back() == '/' || out.back() == '\\'))
                {
                    out.pop_back();
                }
#ifdef LUNA_PLATFORM_WINDOWS
                out.push_back('\\');
#else
                out.push_back('/');
#endif
                while(*child == '/' || *child == '\\')
                {
                    ++child;
                }
                out.append(child);
                return out;
            }
        }

        ScopedTempDir::ScopedTempDir(const c8* prefix)
        {
            if(!Luna::is_initialized())
            {
                m_error = E_BAD_CALLING_TIME;
                return;
            }
            const c8* temp_base = get_temp_dir();
            if(!temp_base || !temp_base[0])
            {
                if(temp_base) release_temp_dir(temp_base);
                m_error = E_BAD_PLATFORM_CALL;
                return;
            }
            TestString base_str(temp_base);
            release_temp_dir(temp_base);

            TestString dir_name;
            dir_name.append((prefix && prefix[0]) ? prefix : "LunaTest");
            dir_name.push_back('_');

            auto uuid_res = new_uuid_v4();
            if(succeeded(uuid_res))
            {
                c8 guid[GUID_STRING_LENGTH + 1] = {};
                if(succeeded(encode_guid(uuid_res.get(), guid, GUID_STRING_LENGTH)))
                {
                    dir_name.append(guid, GUID_STRING_LENGTH);
                }
                else
                {
                    u64 seq = atom_inc_u64(&g_temp_dir_counter);
                    append_formatted(dir_name, "%llu_%llu",
                        (unsigned long long)get_current_process_id(),
                        (unsigned long long)seq);
                }
            }
            else
            {
                u64 seq = atom_inc_u64(&g_temp_dir_counter);
                append_formatted(dir_name, "%llu_%llu",
                    (unsigned long long)get_current_process_id(),
                    (unsigned long long)seq);
            }

            TestString full_path = join_native_path(base_str, dir_name.c_str());
            RV r = create_dir_recursive(full_path.c_str());
            if(succeeded(r))
            {
                m_path = move(full_path);
                m_created = true;
                m_error = ResultCode(0);
            }
            else
            {
                m_error = r.errcode();
            }
        }

        ScopedTempDir::ScopedTempDir(ScopedTempDir&& rhs) noexcept :
            m_path(move(rhs.m_path)),
            m_error(rhs.m_error),
            m_created(rhs.m_created),
            m_keep(rhs.m_keep)
        {
            rhs.m_created = false;
            rhs.m_keep = false;
            rhs.m_error = ResultCode(0);
        }

        ScopedTempDir& ScopedTempDir::operator=(ScopedTempDir&& rhs) noexcept
        {
            if(this == &rhs) return *this;
            if(m_created && !m_keep && Luna::is_initialized() && !m_path.empty())
            {
                auto _ = delete_file_recursive(m_path.c_str());
            }
            m_path = move(rhs.m_path);
            m_error = rhs.m_error;
            m_created = rhs.m_created;
            m_keep = rhs.m_keep;
            rhs.m_created = false;
            rhs.m_keep = false;
            rhs.m_error = ResultCode(0);
            return *this;
        }

        ScopedTempDir::~ScopedTempDir()
        {
            if(m_created && !m_keep && Luna::is_initialized() && !m_path.empty())
            {
                auto _ = delete_file_recursive(m_path.c_str());
            }
        }

        Path ScopedTempDir::path() const
        {
            return Path(m_path.c_str());
        }

        TestString ScopedTempDir::child_path(const c8* relative_path) const
        {
            return join_native_path(m_path, relative_path);
        }
    }
}
