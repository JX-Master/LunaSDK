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
#include <mbedtls/asn1write.h>
#include <mbedtls/oid.h>
#include <mbedtls/pem.h>
#include <mbedtls/platform_util.h>
#include <mbedtls/x509_csr.h>
#include <psa/crypto.h>

#if defined(LUNA_PLATFORM_WINDOWS)
#include <Luna/Runtime/Platform/Windows/MiniWin.hpp>
#include <wincrypt.h>
#ifdef _MSC_VER
#pragma comment(lib, "crypt32.lib")
#endif
#elif defined(LUNA_PLATFORM_MACOS)
#include <CoreFoundation/CoreFoundation.h>
#include <Security/Security.h>
#elif defined(LUNA_PLATFORM_LINUX)
#include <cstdio>
#endif

namespace Luna::TLS
{
    static constexpr u32 PBKDF2_ITERATIONS = 100000;
    static constexpr usize PBKDF2_SALT_SIZE = 16;
    static constexpr usize AES_256_KEY_SIZE = 32;
    static constexpr usize AES_CBC_IV_SIZE = 16;

    static constexpr c8 OID_ID_EC_PUBLIC_KEY[] = "\x2A\x86\x48\xCE\x3D\x02\x01";
    static constexpr c8 OID_SECP256R1[] = "\x2A\x86\x48\xCE\x3D\x03\x01\x07";
    static constexpr c8 OID_PBES2[] = "\x2A\x86\x48\x86\xF7\x0D\x01\x05\x0D";
    static constexpr c8 OID_PBKDF2[] = "\x2A\x86\x48\x86\xF7\x0D\x01\x05\x0C";
    static constexpr c8 OID_HMAC_WITH_SHA256[] = "\x2A\x86\x48\x86\xF7\x0D\x02\x09";
    static constexpr c8 OID_AES256_CBC[] = "\x60\x86\x48\x01\x65\x03\x04\x01\x2A";
    static constexpr c8 OID_COMMON_NAME[] = "\x55\x04\x03";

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

    static RV sha256_digest(Span<const u8> input, Array<u8, 32>& out_digest)
    {
        size_t hash_len = 0;
        psa_status_t st = psa_hash_compute(PSA_ALG_SHA_256, input.data(), input.size(),
            out_digest.data(), out_digest.size(), &hash_len);
        if(st != PSA_SUCCESS || hash_len != out_digest.size()) return E_BAD_PLATFORM_CALL;
        return ok;
    }

    static RV compute_public_key_sha256(const mbedtls_pk_context& pk, Array<u8, 32>& out_digest)
    {
        u8 spki_buf[512];
        int spki_len = mbedtls_pk_write_pubkey_der(&pk, spki_buf, sizeof(spki_buf));
        if(spki_len < 0)
        {
            return spki_len == PSA_ERROR_BUFFER_TOO_SMALL ? E_OUT_OF_MEMORY : E_BAD_DATA;
        }
        const u8* start = spki_buf + sizeof(spki_buf) - spki_len;
        return sha256_digest({start, (usize)spki_len}, out_digest);
    }

    static i64 x509_time_to_unix_seconds(const mbedtls_x509_time& t)
    {
        i64 y = t.year;
        u32 m = (u32)t.mon;
        u32 d = (u32)t.day;
        y -= m <= 2 ? 1 : 0;
        const i64 era = (y >= 0 ? y : y - 399) / 400;
        const u32 yoe = (u32)(y - era * 400);
        const u32 doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
        const u32 doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
        const i64 days = era * 146097 + (i64)doe - 719468;
        return days * 86400LL + (i64)t.hour * 3600LL + (i64)t.min * 60LL + (i64)t.sec;
    }

    static String extract_common_name(const mbedtls_x509_name* name)
    {
        for(const mbedtls_x509_name* cur = name; cur != nullptr; cur = cur->next)
        {
            if(cur->oid.len == sizeof(OID_COMMON_NAME) - 1 &&
                memcmp(cur->oid.p, OID_COMMON_NAME, sizeof(OID_COMMON_NAME) - 1) == 0)
            {
                if(cur->val.p && cur->val.len > 0)
                {
                    return String((const c8*)cur->val.p, cur->val.len);
                }
                return {};
            }
        }
        return {};
    }

    static bool is_valid_cn(const String& cn)
    {
        if(cn.empty()) return false;
        for(usize i = 0; i < cn.size(); ++i)
        {
            u8 ch = (u8)cn[i];
            if(ch < 0x20 || ch == 0x7F) return false;
        }
        return true;
    }

    static String escape_dn_value(const String& value)
    {
        String out;
        out.reserve(value.size() + 8);
        for(usize i = 0; i < value.size(); ++i)
        {
            c8 ch = value[i];
            if(ch == ',' || ch == '+' || ch == '"' || ch == '\\' || ch == '<' || ch == '>' || ch == ';')
            {
                out.push_back('\\');
            }
            else if(i == 0 && (ch == ' ' || ch == '#'))
            {
                out.push_back('\\');
            }
            else if(i + 1 == value.size() && ch == ' ')
            {
                out.push_back('\\');
            }
            out.push_back(ch);
        }
        return out;
    }

    static int write_ec_p256_pkcs8_der(const mbedtls_pk_context& pk, u8* buf, usize buf_size)
    {
        u8 sec1_buf[512];
        int sec1_len = mbedtls_pk_write_key_der(&pk, sec1_buf, sizeof(sec1_buf));
        if(sec1_len < 0)
        {
            mbedtls_platform_zeroize(sec1_buf, sizeof(sec1_buf));
            return sec1_len;
        }
        const u8* sec1_start = sec1_buf + sizeof(sec1_buf) - sec1_len;

        u8* p = buf + buf_size;
        usize len = 0;
        int ret = 0;
        MBEDTLS_ASN1_CHK_ADD(len, mbedtls_asn1_write_octet_string(&p, buf, sec1_start, (usize)sec1_len));
        mbedtls_platform_zeroize(sec1_buf, sizeof(sec1_buf));

        usize alg_len = 0;
        MBEDTLS_ASN1_CHK_ADD(alg_len, mbedtls_asn1_write_oid(&p, buf, OID_SECP256R1, sizeof(OID_SECP256R1) - 1));
        MBEDTLS_ASN1_CHK_ADD(alg_len, mbedtls_asn1_write_oid(&p, buf, OID_ID_EC_PUBLIC_KEY, sizeof(OID_ID_EC_PUBLIC_KEY) - 1));
        MBEDTLS_ASN1_CHK_ADD(alg_len, mbedtls_asn1_write_len(&p, buf, alg_len));
        MBEDTLS_ASN1_CHK_ADD(alg_len, mbedtls_asn1_write_tag(&p, buf, MBEDTLS_ASN1_CONSTRUCTED | MBEDTLS_ASN1_SEQUENCE));
        len += alg_len;

        MBEDTLS_ASN1_CHK_ADD(len, mbedtls_asn1_write_int(&p, buf, 0));
        MBEDTLS_ASN1_CHK_ADD(len, mbedtls_asn1_write_len(&p, buf, len));
        MBEDTLS_ASN1_CHK_ADD(len, mbedtls_asn1_write_tag(&p, buf, MBEDTLS_ASN1_CONSTRUCTED | MBEDTLS_ASN1_SEQUENCE));
        return (int)len;
    }

    static int write_encrypted_pkcs8_der(
        const u8* salt, usize salt_len, u32 iterations, usize key_len,
        const u8* iv, usize iv_len,
        const u8* ciphertext, usize ciphertext_len,
        u8* buf, usize buf_size)
    {
        u8* p = buf + buf_size;
        usize len = 0;
        int ret = 0;

        // encryptedData OCTET STRING
        MBEDTLS_ASN1_CHK_ADD(len, mbedtls_asn1_write_octet_string(&p, buf, ciphertext, ciphertext_len));

        // encryptionAlgorithm AlgorithmIdentifier (PBES2)
        usize pbes2_len = 0;

        // encryptionScheme SEQUENCE { oid aes256-CBC, iv OCTET STRING }
        usize enc_len = 0;
        MBEDTLS_ASN1_CHK_ADD(enc_len, mbedtls_asn1_write_octet_string(&p, buf, iv, iv_len));
        MBEDTLS_ASN1_CHK_ADD(enc_len, mbedtls_asn1_write_oid(&p, buf, OID_AES256_CBC, sizeof(OID_AES256_CBC) - 1));
        MBEDTLS_ASN1_CHK_ADD(enc_len, mbedtls_asn1_write_len(&p, buf, enc_len));
        MBEDTLS_ASN1_CHK_ADD(enc_len, mbedtls_asn1_write_tag(&p, buf, MBEDTLS_ASN1_CONSTRUCTED | MBEDTLS_ASN1_SEQUENCE));
        pbes2_len += enc_len;

        // keyDerivationFunc SEQUENCE { oid PBKDF2, parameters PBKDF2-params }
        usize kdf_params_len = 0;
        // prf AlgorithmIdentifier (hmacWithSHA256, NULL)
        MBEDTLS_ASN1_CHK_ADD(kdf_params_len, mbedtls_asn1_write_algorithm_identifier(
            &p, buf, OID_HMAC_WITH_SHA256, sizeof(OID_HMAC_WITH_SHA256) - 1, 0));
        MBEDTLS_ASN1_CHK_ADD(kdf_params_len, mbedtls_asn1_write_int(&p, buf, (int)key_len));
        MBEDTLS_ASN1_CHK_ADD(kdf_params_len, mbedtls_asn1_write_int(&p, buf, (int)iterations));
        MBEDTLS_ASN1_CHK_ADD(kdf_params_len, mbedtls_asn1_write_octet_string(&p, buf, salt, salt_len));
        MBEDTLS_ASN1_CHK_ADD(kdf_params_len, mbedtls_asn1_write_len(&p, buf, kdf_params_len));
        MBEDTLS_ASN1_CHK_ADD(kdf_params_len, mbedtls_asn1_write_tag(&p, buf, MBEDTLS_ASN1_CONSTRUCTED | MBEDTLS_ASN1_SEQUENCE));

        usize kdf_len = kdf_params_len;
        MBEDTLS_ASN1_CHK_ADD(kdf_len, mbedtls_asn1_write_oid(&p, buf, OID_PBKDF2, sizeof(OID_PBKDF2) - 1));
        MBEDTLS_ASN1_CHK_ADD(kdf_len, mbedtls_asn1_write_len(&p, buf, kdf_len));
        MBEDTLS_ASN1_CHK_ADD(kdf_len, mbedtls_asn1_write_tag(&p, buf, MBEDTLS_ASN1_CONSTRUCTED | MBEDTLS_ASN1_SEQUENCE));
        pbes2_len += kdf_len;

        // PBES2-params SEQUENCE
        MBEDTLS_ASN1_CHK_ADD(pbes2_len, mbedtls_asn1_write_len(&p, buf, pbes2_len));
        MBEDTLS_ASN1_CHK_ADD(pbes2_len, mbedtls_asn1_write_tag(&p, buf, MBEDTLS_ASN1_CONSTRUCTED | MBEDTLS_ASN1_SEQUENCE));

        // AlgorithmIdentifier SEQUENCE { oid PBES2, PBES2-params }
        MBEDTLS_ASN1_CHK_ADD(pbes2_len, mbedtls_asn1_write_oid(&p, buf, OID_PBES2, sizeof(OID_PBES2) - 1));
        MBEDTLS_ASN1_CHK_ADD(pbes2_len, mbedtls_asn1_write_len(&p, buf, pbes2_len));
        MBEDTLS_ASN1_CHK_ADD(pbes2_len, mbedtls_asn1_write_tag(&p, buf, MBEDTLS_ASN1_CONSTRUCTED | MBEDTLS_ASN1_SEQUENCE));
        len += pbes2_len;

        // EncryptedPrivateKeyInfo SEQUENCE
        MBEDTLS_ASN1_CHK_ADD(len, mbedtls_asn1_write_len(&p, buf, len));
        MBEDTLS_ASN1_CHK_ADD(len, mbedtls_asn1_write_tag(&p, buf, MBEDTLS_ASN1_CONSTRUCTED | MBEDTLS_ASN1_SEQUENCE));
        return (int)len;
    }

    static RV encrypt_pkcs8_pbes2_pem(const mbedtls_pk_context& pk, Span<const u8> password, Vector<u8>& out_pem)
    {
        u8 pkcs8_buf[768];
        u8 salt[PBKDF2_SALT_SIZE];
        u8 iv[AES_CBC_IV_SIZE];
        u8 derived_key[AES_256_KEY_SIZE];
        u8 cipher_buf[1024];
        u8 epki_der[1280];
        psa_key_id_t aes_key_id = PSA_KEY_ID_NULL;
        psa_key_derivation_operation_t kdf_op = PSA_KEY_DERIVATION_OPERATION_INIT;
        psa_cipher_operation_t cipher_op = PSA_CIPHER_OPERATION_INIT;

        auto cleanup = [&]()
        {
            psa_key_derivation_abort(&kdf_op);
            psa_cipher_abort(&cipher_op);
            if(aes_key_id != PSA_KEY_ID_NULL) psa_destroy_key(aes_key_id);
            mbedtls_platform_zeroize(pkcs8_buf, sizeof(pkcs8_buf));
            mbedtls_platform_zeroize(derived_key, sizeof(derived_key));
        };

        int pkcs8_len = write_ec_p256_pkcs8_der(pk, pkcs8_buf, sizeof(pkcs8_buf));
        if(pkcs8_len <= 0)
        {
            cleanup();
            return E_BAD_DATA;
        }
        const u8* pkcs8_start = pkcs8_buf + sizeof(pkcs8_buf) - pkcs8_len;

        if(psa_generate_random(salt, sizeof(salt)) != PSA_SUCCESS ||
            psa_generate_random(iv, sizeof(iv)) != PSA_SUCCESS)
        {
            cleanup();
            return E_BAD_PLATFORM_CALL;
        }

        psa_status_t st = psa_key_derivation_setup(&kdf_op, PSA_ALG_PBKDF2_HMAC(PSA_ALG_SHA_256));
        if(st == PSA_SUCCESS)
            st = psa_key_derivation_input_integer(&kdf_op, PSA_KEY_DERIVATION_INPUT_COST, PBKDF2_ITERATIONS);
        if(st == PSA_SUCCESS)
            st = psa_key_derivation_input_bytes(&kdf_op, PSA_KEY_DERIVATION_INPUT_SALT, salt, sizeof(salt));
        if(st == PSA_SUCCESS)
            st = psa_key_derivation_input_bytes(&kdf_op, PSA_KEY_DERIVATION_INPUT_PASSWORD, password.data(), password.size());
        if(st == PSA_SUCCESS)
            st = psa_key_derivation_output_bytes(&kdf_op, derived_key, sizeof(derived_key));
        psa_key_derivation_abort(&kdf_op);
        if(st != PSA_SUCCESS)
        {
            cleanup();
            return E_BAD_PLATFORM_CALL;
        }

        psa_key_attributes_t aes_attr = PSA_KEY_ATTRIBUTES_INIT;
        psa_set_key_type(&aes_attr, PSA_KEY_TYPE_AES);
        psa_set_key_bits(&aes_attr, 256);
        psa_set_key_usage_flags(&aes_attr, PSA_KEY_USAGE_ENCRYPT);
        psa_set_key_algorithm(&aes_attr, PSA_ALG_CBC_PKCS7);
        st = psa_import_key(&aes_attr, derived_key, sizeof(derived_key), &aes_key_id);
        psa_reset_key_attributes(&aes_attr);
        mbedtls_platform_zeroize(derived_key, sizeof(derived_key));
        if(st != PSA_SUCCESS)
        {
            cleanup();
            return E_BAD_PLATFORM_CALL;
        }

        size_t part_len = 0;
        size_t finish_len = 0;
        st = psa_cipher_encrypt_setup(&cipher_op, aes_key_id, PSA_ALG_CBC_PKCS7);
        if(st == PSA_SUCCESS)
            st = psa_cipher_set_iv(&cipher_op, iv, sizeof(iv));
        if(st == PSA_SUCCESS)
            st = psa_cipher_update(&cipher_op, pkcs8_start, (usize)pkcs8_len, cipher_buf, sizeof(cipher_buf), &part_len);
        if(st == PSA_SUCCESS)
            st = psa_cipher_finish(&cipher_op, cipher_buf + part_len, sizeof(cipher_buf) - part_len, &finish_len);
        psa_cipher_abort(&cipher_op);
        if(st != PSA_SUCCESS)
        {
            cleanup();
            return E_BAD_PLATFORM_CALL;
        }
        usize cipher_len = part_len + finish_len;

        int epki_len = write_encrypted_pkcs8_der(
            salt, sizeof(salt), PBKDF2_ITERATIONS, AES_256_KEY_SIZE,
            iv, sizeof(iv), cipher_buf, cipher_len,
            epki_der, sizeof(epki_der));
        if(epki_len <= 0)
        {
            cleanup();
            return E_BAD_DATA;
        }
        const u8* epki_start = epki_der + sizeof(epki_der) - epki_len;

        constexpr const c8* header = "-----BEGIN ENCRYPTED PRIVATE KEY-----\n";
        constexpr const c8* footer = "-----END ENCRYPTED PRIVATE KEY-----\n";
        size_t pem_size = 0;
        int pem_ret = mbedtls_pem_write_buffer(header, footer, epki_start, (usize)epki_len, nullptr, 0, &pem_size);
        if(pem_ret != PSA_ERROR_BUFFER_TOO_SMALL && pem_ret != 0)
        {
            cleanup();
            return E_BAD_DATA;
        }
        out_pem.resize(pem_size);
        pem_ret = mbedtls_pem_write_buffer(header, footer, epki_start, (usize)epki_len, out_pem.data(), out_pem.size(), &pem_size);
        if(pem_ret != 0)
        {
            out_pem.clear();
            cleanup();
            return E_BAD_DATA;
        }
        // Drop the trailing NUL byte so encrypted_pkcs8_pem contains exact PEM text bytes.
        if(!out_pem.empty() && out_pem.back() == 0) out_pem.pop_back();
        cleanup();
        return ok;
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

    LUNA_TLS_API R<Ref<ICertificate>> new_system_root_certificates()
    {
        if(!is_module_initialized(module_tls())) return E_BAD_CALLING_TIME;
        auto certificate = new_object<Certificate>();
        usize loaded = 0;

#if defined(LUNA_PLATFORM_WINDOWS)
        HCERTSTORE store = CertOpenSystemStoreW(NULL, L"ROOT");
        if(!store) return E_NOT_FOUND;
        PCCERT_CONTEXT ctx = nullptr;
        while((ctx = CertEnumCertificatesInStore(store, ctx)) != nullptr)
        {
            if(ctx->dwCertEncodingType == X509_ASN_ENCODING && ctx->pbCertEncoded && ctx->cbCertEncoded > 0)
            {
                if(mbedtls_x509_crt_parse_der(&certificate->m_chain, ctx->pbCertEncoded, ctx->cbCertEncoded) == 0)
                {
                    ++loaded;
                }
            }
        }
        CertCloseStore(store, 0);
#elif defined(LUNA_PLATFORM_MACOS)
        CFArrayRef anchors = nullptr;
        if(SecTrustCopyAnchorCertificates(&anchors) != errSecSuccess || !anchors) return E_NOT_FOUND;
        CFIndex count = CFArrayGetCount(anchors);
        for(CFIndex i = 0; i < count; ++i)
        {
            SecCertificateRef sec_cert = (SecCertificateRef)CFArrayGetValueAtIndex(anchors, i);
            if(!sec_cert) continue;
            CFDataRef der = SecCertificateCopyData(sec_cert);
            if(!der) continue;
            const u8* bytes = CFDataGetBytePtr(der);
            CFIndex len = CFDataGetLength(der);
            if(bytes && len > 0 && mbedtls_x509_crt_parse_der(&certificate->m_chain, bytes, (usize)len) == 0)
            {
                ++loaded;
            }
            CFRelease(der);
        }
        CFRelease(anchors);
#elif defined(LUNA_PLATFORM_LINUX)
        static constexpr const c8* bundle_paths[] = {
            "/etc/ssl/certs/ca-certificates.crt",
            "/etc/pki/tls/certs/ca-bundle.crt",
            "/etc/ssl/ca-bundle.pem",
            "/etc/ssl/cert.pem"
        };
        for(const c8* path : bundle_paths)
        {
            FILE* f = fopen(path, "rb");
            if(!f) continue;
            fseek(f, 0, SEEK_END);
            long fsize = ftell(f);
            fseek(f, 0, SEEK_SET);
            if(fsize > 0 && fsize <= 16 * 1024 * 1024)
            {
                Vector<u8> buf;
                buf.resize((usize)fsize + 1);
                usize read = fread(buf.data(), 1, (usize)fsize, f);
                buf[read] = 0;
                int ret = mbedtls_x509_crt_parse(&certificate->m_chain, buf.data(), read + 1);
                if(ret >= 0)
                {
                    for(auto crt = &certificate->m_chain; crt && crt->raw.p; crt = crt->next) ++loaded;
                }
            }
            fclose(f);
            if(loaded > 0) break;
        }
#else
        return E_NOT_SUPPORTED;
#endif
        if(loaded == 0) return E_NOT_FOUND;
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

    LUNA_TLS_API R<GeneratedKeyPair> generate_ec_p256_key_pair(Span<const u8> password)
    {
        if(!is_module_initialized(module_tls())) return E_BAD_CALLING_TIME;
        if(password.empty() || !password.data()) return E_BAD_ARGUMENTS;

        psa_key_attributes_t attr = PSA_KEY_ATTRIBUTES_INIT;
        psa_set_key_type(&attr, PSA_KEY_TYPE_ECC_KEY_PAIR(PSA_ECC_FAMILY_SECP_R1));
        psa_set_key_bits(&attr, 256);
        psa_set_key_usage_flags(&attr, PSA_KEY_USAGE_EXPORT | PSA_KEY_USAGE_SIGN_HASH | PSA_KEY_USAGE_SIGN_MESSAGE);
        psa_set_key_algorithm(&attr, PSA_ALG_ECDSA(PSA_ALG_SHA_256));

        psa_key_id_t key_id = PSA_KEY_ID_NULL;
        psa_status_t st = psa_generate_key(&attr, &key_id);
        psa_reset_key_attributes(&attr);
        if(st != PSA_SUCCESS) return E_BAD_PLATFORM_CALL;

        auto key_obj = new_object<PrivateKey>();
        int ret = mbedtls_pk_copy_from_psa(key_id, &key_obj->m_key);
        psa_destroy_key(key_id);
        if(ret != 0) return E_BAD_PLATFORM_CALL;

        GeneratedKeyPair result;
        result.private_key = Ref<IPrivateKey>(key_obj);
        RV rv = compute_public_key_sha256(key_obj->m_key, result.public_key_sha256);
        if(failed(rv)) return rv.errcode();
        rv = encrypt_pkcs8_pbes2_pem(key_obj->m_key, password, result.encrypted_pkcs8_pem);
        if(failed(rv)) return rv.errcode();
        return result;
    }

    LUNA_TLS_API R<String> create_certificate_signing_request(IPrivateKey* private_key, const CsrDesc& desc)
    {
        if(!is_module_initialized(module_tls())) return E_BAD_CALLING_TIME;
        if(!private_key || !is_valid_cn(desc.common_name)) return E_BAD_ARGUMENTS;
        auto key_obj = cast_object<PrivateKey>(private_key->get_object());
        if(!key_obj) return E_BAD_ARGUMENTS;

        String subject("CN=");
        subject.append(escape_dn_value(desc.common_name));

        mbedtls_x509write_csr req;
        mbedtls_x509write_csr_init(&req);
        mbedtls_x509write_csr_set_md_alg(&req, MBEDTLS_MD_SHA256);
        mbedtls_x509write_csr_set_key(&req, &key_obj->m_key);
        int ret = mbedtls_x509write_csr_set_subject_name(&req, subject.c_str());
        if(ret != 0)
        {
            mbedtls_x509write_csr_free(&req);
            return E_BAD_ARGUMENTS;
        }
        u8 pem_buf[4096];
        ret = mbedtls_x509write_csr_pem(&req, pem_buf, sizeof(pem_buf));
        mbedtls_x509write_csr_free(&req);
        if(ret != 0) return E_BAD_DATA;
        return String((const c8*)pem_buf);
    }

    LUNA_TLS_API R<CertificateInfo> get_certificate_info(ICertificate* certificate, usize index)
    {
        if(!is_module_initialized(module_tls())) return E_BAD_CALLING_TIME;
        if(!certificate) return E_BAD_ARGUMENTS;
        auto cert_obj = cast_object<Certificate>(certificate->get_object());
        if(!cert_obj) return E_BAD_ARGUMENTS;

        const mbedtls_x509_crt* crt = &cert_obj->m_chain;
        for(usize i = 0; i < index && crt; ++i) crt = crt->next;
        if(!crt) return E_NOT_FOUND;

        CertificateInfo info;
        info.valid_from = x509_time_to_unix_seconds(crt->valid_from);
        info.valid_until = x509_time_to_unix_seconds(crt->valid_to);
        if(crt->serial.p && crt->serial.len > 0)
        {
            usize offset = (crt->serial.len > 1 && crt->serial.p[0] == 0) ? 1 : 0;
            info.serial.assign(crt->serial.p + offset, crt->serial.p + crt->serial.len);
        }
        RV rv = sha256_digest({crt->raw.p, crt->raw.len}, info.sha256_fingerprint);
        if(failed(rv)) return rv.errcode();
        rv = compute_public_key_sha256(crt->pk, info.public_key_sha256);
        if(failed(rv)) return rv.errcode();
        info.subject_common_name = extract_common_name(&crt->subject);
        info.issuer_common_name = extract_common_name(&crt->issuer);
        info.is_ca = mbedtls_x509_crt_get_ca_istrue(crt) != 0;
        return info;
    }

    LUNA_TLS_API R<bool> verify_key_pair(ICertificate* certificate, IPrivateKey* private_key)
    {
        if(!is_module_initialized(module_tls())) return E_BAD_CALLING_TIME;
        if(!certificate || !private_key) return E_BAD_ARGUMENTS;
        auto cert_obj = cast_object<Certificate>(certificate->get_object());
        auto key_obj = cast_object<PrivateKey>(private_key->get_object());
        if(!cert_obj || !key_obj) return E_BAD_ARGUMENTS;
        return mbedtls_pk_check_pair(&cert_obj->m_chain.pk, &key_obj->m_key) == 0;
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
