/*!
* This file is a portion of LunaSDK.
* For conditions of distribution and use, see the disclaimer
* and license in LICENSE.txt
*
* @file Credentials.cpp
* @author JXMaster
* @date 2026/12/21
*/
#include <Luna/Runtime/PlatformDefines.hpp>
#define LUNA_TLS_API LUNA_EXPORT
#include "TLSImpl.hpp"
#include <mbedtls/platform_util.h>

namespace Luna::TLS
{
    static bool is_exact_der_sequence(Span<const u8> data)
    {
        if(data.size() < 2 || data[0] != (MBEDTLS_ASN1_CONSTRUCTED | MBEDTLS_ASN1_SEQUENCE)) return false;
        u8 first = data[1];
        if(first < 0x80) return data.size() == 2 + (usize)first;
        if(first == 0x80) return false;
        usize len_bytes = first & 0x7F;
        if(len_bytes > sizeof(usize) || data.size() < 2 + len_bytes || data[2] == 0) return false;
        usize content_len = 0;
        for(usize i = 0; i < len_bytes; ++i)
        {
            if(content_len > (USIZE_MAX >> 8)) return false;
            content_len = (content_len << 8) | data[2 + i];
        }
        return content_len == data.size() - (2 + len_bytes);
    }

    static bool is_pem(Span<const u8> data)
    {
        if(data.empty() || is_exact_der_sequence(data)) return false;
        usize size = data.size() - (data.back() == 0 ? 1 : 0);
        if(!size || size == USIZE_MAX || memchr(data.data(), 0, size)) return false;
        constexpr c8 marker[] = "-----BEGIN ";
        constexpr usize marker_size = sizeof(marker) - 1;
        if(size < marker_size) return false;
        const u8* begin = data.data();
        for(usize i = 0; i <= size - marker_size; ++i)
        {
            if(!memcmp(begin + i, marker, marker_size)) return true;
        }
        return false;
    }

    // PEM parsers expect a terminator in the supplied length. DER is a binary
    // SEQUENCE and must keep its exact length, even when its last byte is zero.
    template <typename Parse>
    static RV import_resource(Span<const u8> data, Parse parse)
    {
        if(data.empty() || !data.data()) return E_BAD_ARGUMENTS;
        int result;
        bool pem = is_pem(data);
        if(!pem)
        {
            result = parse(data.data(), data.size(), false);
        }
        else
        {
            usize size = data.size() - (data.back() == 0 ? 1 : 0);
            Vector<u8> pem_buf;
            pem_buf.resize(size + 1);
            memcpy(pem_buf.data(), data.data(), size);
            pem_buf[size] = 0;
            result = parse(pem_buf.data(), pem_buf.size(), true);
            mbedtls_platform_zeroize(pem_buf.data(), pem_buf.size());
        }
        // A positive certificate parse result counts failed blocks.
        if(result == 0) return ok;
        if(result == PSA_ERROR_INSUFFICIENT_MEMORY) return E_OUT_OF_MEMORY;
        if(result == MBEDTLS_ERR_PK_PASSWORD_REQUIRED || result == MBEDTLS_ERR_PK_PASSWORD_MISMATCH)
            return E_BAD_PASSWORD;
        return E_BAD_DATA;
    }

    usize Certificate::get_num_certificates()
    {
        usize count = 0;
        for(auto crt = &m_chain; crt; crt = crt->next) ++count;
        return count;
    }

    Span<const u8> Certificate::get_der(usize index)
    {
        auto crt = &m_chain;
        for(usize i = 0; i < index && crt; ++i) crt = crt->next;
        if(!crt) return {};
        return {crt->raw.p, crt->raw.len};
    }

    LUNA_TLS_API R<Ref<ICertificate>> new_certificate(Span<const u8> data)
    {
        if(!is_module_initialized(module_tls())) return E_BAD_CALLING_TIME;
        auto certificate = new_object<Certificate>();
        RV result = import_resource(data, [&](const u8* bytes, usize size, bool pem)
        {
            auto& chain = certificate->m_chain;
            if(!pem)
            {
                int ret = mbedtls_x509_crt_parse_der(&chain, bytes, size);
                if(ret) return ret;
                return chain.raw.len == size ? 0 : MBEDTLS_ERR_X509_INVALID_FORMAT;
            }
            int ret = mbedtls_x509_crt_parse(&chain, bytes, size);
            if(ret) return ret;
            // The bundle parser can silently skip an unfinished last block.
            // Match each PEM header to a parsed certificate, allowing CA bundle comments.
            auto crt = &chain;
            const c8* cursor = (const c8*)bytes;
            while((cursor = strstr(cursor, "-----BEGIN ")) != nullptr)
            {
                if(!crt) return MBEDTLS_ERR_X509_INVALID_FORMAT;
                crt = crt->next;
                ++cursor;
            }
            return crt ? MBEDTLS_ERR_X509_INVALID_FORMAT : 0;
        });
        if(failed(result)) return result.errcode();
        return Ref<ICertificate>(certificate);
    }

    LUNA_TLS_API R<Ref<IPrivateKey>> new_private_key(Span<const u8> data, Span<const u8> password)
    {
        if(!is_module_initialized(module_tls())) return E_BAD_CALLING_TIME;
        if(password.size() && !password.data()) return E_BAD_ARGUMENTS;
        auto key = new_object<PrivateKey>();
        RV result = import_resource(data, [&](const u8* bytes, usize size, bool)
        {
            return mbedtls_pk_parse_key(&key->m_key, bytes, size,
                password.empty() ? nullptr : password.data(), password.size());
        });
        if(failed(result)) return result.errcode();
        return Ref<IPrivateKey>(key);
    }

    LUNA_TLS_API R<Ref<ICertificateRevocationList>> new_certificate_revocation_list(Span<const u8> data)
    {
        if(!is_module_initialized(module_tls())) return E_BAD_CALLING_TIME;
        auto list = new_object<CertificateRevocationList>();
        RV result = import_resource(data, [&](const u8* bytes, usize size, bool pem)
        {
            return !pem ? mbedtls_x509_crl_parse_der(&list->m_crl, bytes, size) :
                mbedtls_x509_crl_parse(&list->m_crl, bytes, size);
        });
        if(failed(result)) return result.errcode();
        return Ref<ICertificateRevocationList>(list);
    }
}
