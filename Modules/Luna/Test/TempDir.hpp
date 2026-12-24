/*!
* This file is a portion of LunaSDK.
* For conditions of distribution and use, see the disclaimer
* and license in LICENSE.txt
*
* @file TempDir.hpp
* @author JXMaster
* @date 2026/12/24
*/
#pragma once
#include "TestConfig.hpp"
#include <Luna/Runtime/Path.hpp>
#include <Luna/Runtime/Result.hpp>

namespace Luna
{
    namespace Test
    {
        //! @addtogroup Test
        //! @{

        //! RAII temporary directory created under @ref Luna::get_temp_dir and deleted on destruction.
        class LUNA_TEST_API ScopedTempDir
        {
            TestString m_path;
            ResultCode m_error = ResultCode(0);
            bool m_created = false;
            bool m_keep = false;

        public:
            //! Creates a unique temporary directory prefixed with `prefix`.
            explicit ScopedTempDir(const c8* prefix = "LunaTest");
            ScopedTempDir(const ScopedTempDir&) = delete;
            ScopedTempDir(ScopedTempDir&& rhs) noexcept;
            ScopedTempDir& operator=(const ScopedTempDir&) = delete;
            ScopedTempDir& operator=(ScopedTempDir&& rhs) noexcept;
            ~ScopedTempDir();

            //! Returns `true` if the temporary directory was created successfully.
            bool valid() const { return m_created; }

            //! Returns the result code from directory creation (`ok` on success).
            ResultCode errcode() const { return m_error; }

            //! Returns the absolute UTF-8 path string of the directory.
            const c8* c_str() const { return m_path.c_str(); }

            //! Returns the directory path as a @ref Luna::Path.
            Path path() const;

            //! Returns a joined UTF-8 path for a relative child inside the temporary directory.
            TestString child_path(const c8* relative_path) const;

            //! Controls whether the directory is preserved on destruction.
            void keep(bool keep_dir = true) { m_keep = keep_dir; }
        };

        //! @}
    }
}
