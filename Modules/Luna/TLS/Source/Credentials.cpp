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
    static bool is_der(const u8* data)
    {
        return data[0] == (MBEDTLS_ASN1_CONSTRUCTED | MBEDTLS_ASN1_SEQUENCE);
    }

    // PEM parsers expect a terminator in the supplied length. DER is a binary
    // SEQUENCE and must keep its exact length, even when its last byte is zero.
    template <typename Parse>
    static RV import_resource(Span<const u8> data, Parse parse)
    {
        if(data.empty() || !data.data()) return E_BAD_ARGUMENTS;
        int result;
        if(is_der(data.data()))
        {
            result = parse(data.data(), data.size());
        }
        else
        {
            usize size = data.size() - (data.back() == 0 ? 1 : 0);
            if(!size || size == USIZE_MAX || memchr(data.data(), 0, size)) return E_BAD_DATA;
            Vector<u8> pem;
            pem.resize(size + 1);
            memcpy(pem.data(), data.data(), size);
            pem[size] = 0;
            result = parse(pem.data(), pem.size());
            mbedtls_platform_zeroize(pem.data(), pem.size());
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
        RV result = import_resource(data, [&](const u8* bytes, usize size)
        {
            auto& chain = certificate->m_chain;
            if(is_der(bytes))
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
        RV result = import_resource(data, [&](const u8* bytes, usize size)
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
        RV result = import_resource(data, [&](const u8* bytes, usize size)
        {
            return is_der(bytes) ? mbedtls_x509_crl_parse_der(&list->m_crl, bytes, size) :
                mbedtls_x509_crl_parse(&list->m_crl, bytes, size);
        });
        if(failed(result)) return result.errcode();
        return Ref<ICertificateRevocationList>(list);
    }
}
