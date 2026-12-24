/*!
* This file is a portion of LunaSDK.
* For conditions of distribution and use, see the disclaimer
* and license in LICENSE.txt
*
* @file Formatter.hpp
* @author JXMaster
* @date 2026/12/24
*/
#pragma once
#include "TestConfig.hpp"
#include <Luna/Runtime/Guid.hpp>
#include <Luna/Runtime/Name.hpp>
#include <Luna/Runtime/Path.hpp>
#include <Luna/Runtime/Result.hpp>
#include <Luna/Runtime/TypeInfo.hpp>
#include <cinttypes>
#include <cstdarg>
#include <cstdio>
#include <cstring>

namespace Luna
{
    namespace Test
    {
        //! @addtogroup Test
        //! @{

        //! Appends formatted text using `printf` syntax to a @ref TestString.
        LUNA_TEST_API void append_formatted(TestString& out, const c8* fmt, ...);

        //! Appends a quoted string literal with control characters, backslashes, and quotes escaped.
        LUNA_TEST_API void append_escaped_string(TestString& out, const c8* str, usize len);

        //! Formats a @ref ResultCode into a human-readable description.
        //! @details Safe to call before @ref Luna::init and after @ref Luna::close.
        LUNA_TEST_API void format_result_code(ResultCode code, TestString& out);

        //! Formats a summary of the difference between two byte buffers, including sizes and first differing offset.
        LUNA_TEST_API TestString format_bytes_diff(
            const void* actual,
            usize actual_size,
            const void* expected,
            usize expected_size);

        //! Extensible formatter used by assertion macros to print expected and actual values.
        template <typename _Ty, typename _Enable = void>
        struct ValueFormatter
        {
            static void format(const _Ty& value, TestString& out)
            {
                (void)value;
                append_formatted(out, "<unprintable (%zu bytes)>", sizeof(_Ty));
            }
        };

        template <typename _Ty>
        struct ValueFormatter<_Ty, enable_if_t<is_enum_v<_Ty>>>
        {
            static void format(const _Ty& value, TestString& out)
            {
                using underlying_t = underlying_type_t<_Ty>;
                ValueFormatter<underlying_t>::format(static_cast<underlying_t>(value), out);
            }
        };

        template <>
        struct ValueFormatter<bool>
        {
            static void format(bool value, TestString& out)
            {
                out.append(value ? "true" : "false");
            }
        };

        template <>
        struct ValueFormatter<c8>
        {
            static void format(c8 value, TestString& out)
            {
                if(value >= 32 && value < 127)
                {
                    append_formatted(out, "'%c' (0x%02X)", value, (unsigned)(u8)value);
                }
                else
                {
                    append_formatted(out, "'\\x%02X'", (unsigned)(u8)value);
                }
            }
        };

        template <typename _Ty>
        struct ValueFormatter<_Ty, enable_if_t<
            is_integral_v<_Ty> && is_signed_v<_Ty> &&
            !is_same_v<remove_cv_t<_Ty>, bool> &&
            !is_same_v<remove_cv_t<_Ty>, c8>>>
        {
            static void format(const _Ty& value, TestString& out)
            {
                append_formatted(out, "%" PRId64, static_cast<long long>(value));
            }
        };

        template <typename _Ty>
        struct ValueFormatter<_Ty, enable_if_t<
            is_integral_v<_Ty> && is_unsigned_v<_Ty> &&
            !is_same_v<remove_cv_t<_Ty>, bool> &&
            !is_same_v<remove_cv_t<_Ty>, c8>>>
        {
            static void format(const _Ty& value, TestString& out)
            {
                append_formatted(out, "%" PRIu64, static_cast<unsigned long long>(value));
            }
        };

        template <>
        struct ValueFormatter<f32>
        {
            static void format(f32 value, TestString& out)
            {
                append_formatted(out, "%.9g", (double)value);
            }
        };

        template <>
        struct ValueFormatter<f64>
        {
            static void format(f64 value, TestString& out)
            {
                append_formatted(out, "%.17g", value);
            }
        };

        template <>
        struct ValueFormatter<decltype(nullptr)>
        {
            static void format(decltype(nullptr), TestString& out)
            {
                out.append("nullptr");
            }
        };

        template <>
        struct ValueFormatter<const c8*>
        {
            static void format(const c8* value, TestString& out)
            {
                if(!value)
                {
                    out.append("nullptr");
                    return;
                }
                append_escaped_string(out, value, std::strlen(value));
            }
        };

        template <>
        struct ValueFormatter<c8*>
        {
            static void format(c8* value, TestString& out)
            {
                ValueFormatter<const c8*>::format(value, out);
            }
        };

        template <usize _N>
        struct ValueFormatter<c8[_N]>
        {
            static void format(const c8 (&value)[_N], TestString& out)
            {
                usize len = 0;
                while(len < _N && value[len] != '\0') ++len;
                append_escaped_string(out, value, len);
            }
        };

        template <typename _Ty>
        struct ValueFormatter<_Ty*, enable_if_t<
            !is_same_v<remove_cv_t<_Ty>, c8>>>
        {
            static void format(_Ty* const& value, TestString& out)
            {
                if(!value)
                {
                    out.append("nullptr");
                    return;
                }
                append_formatted(out, "0x%016" PRIXPTR, reinterpret_cast<uintptr_t>(value));
            }
        };

        template <typename _Alloc>
        struct ValueFormatter<BasicString<c8, _Alloc>>
        {
            static void format(const BasicString<c8, _Alloc>& value, TestString& out)
            {
                append_escaped_string(out, value.data(), value.size());
            }
        };

        template <>
        struct ValueFormatter<Name>
        {
            static void format(const Name& value, TestString& out)
            {
                const c8* str = value.c_str();
                append_escaped_string(out, str ? str : "", str ? std::strlen(str) : 0);
            }
        };

        template <>
        struct ValueFormatter<Path>
        {
            static void format(const Path& value, TestString& out)
            {
                String encoded = value.encode();
                append_escaped_string(out, encoded.data(), encoded.size());
            }
        };

        template <>
        struct ValueFormatter<Guid>
        {
            static void format(const Guid& value, TestString& out)
            {
                c8 buf[GUID_STRING_LENGTH + 1] = {};
                (void)encode_guid(value, buf, GUID_STRING_LENGTH);
                out.push_back('{');
                out.append(buf, GUID_STRING_LENGTH);
                out.push_back('}');
            }
        };

        template <>
        struct ValueFormatter<ResultCode>
        {
            static void format(const ResultCode& value, TestString& out)
            {
                format_result_code(value, out);
            }
        };

        template <>
        struct ValueFormatter<RV>
        {
            static void format(const RV& value, TestString& out)
            {
                format_result_code(value.errcode(), out);
            }
        };

        template <typename _Ty>
        struct ValueFormatter<R<_Ty>>
        {
            static void format(const R<_Ty>& value, TestString& out)
            {
                if(value.valid())
                {
                    out.append("ok(");
                    ValueFormatter<remove_cv_t<remove_reference_t<_Ty>>>::format(value.get(), out);
                    out.push_back(')');
                }
                else
                {
                    format_result_code(value.errcode(), out);
                }
            }
        };

        //! Formats a value into a newly allocated @ref TestString using @ref ValueFormatter.
        template <typename _Ty>
        inline TestString format_value(const _Ty& value)
        {
            TestString out;
            ValueFormatter<remove_cv_t<remove_reference_t<_Ty>>>::format(value, out);
            return out;
        }

        //! @}
    }
}
