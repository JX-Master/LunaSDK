/*!
* This file is a portion of LunaSDK.
* For conditions of distribution and use, see the disclaimer
* and license in LICENSE.txt
*
* @file Context.cpp
* @author JXMaster
* @date 2026/12/21
*/
#include <Luna/Runtime/PlatformDefines.hpp>
#define LUNA_TLS_API LUNA_EXPORT
#include "TLSImpl.hpp"

namespace Luna::TLS
{
    // Certificate-authenticated ephemeral key exchange with AEAD record protection.
    static constexpr int CIPHERSUITES[] = {
        MBEDTLS_TLS1_3_AES_128_GCM_SHA256,
        MBEDTLS_TLS1_3_AES_256_GCM_SHA384,
        MBEDTLS_TLS1_3_CHACHA20_POLY1305_SHA256,
        MBEDTLS_TLS_ECDHE_ECDSA_WITH_AES_128_GCM_SHA256,
        MBEDTLS_TLS_ECDHE_RSA_WITH_AES_128_GCM_SHA256,
        MBEDTLS_TLS_ECDHE_ECDSA_WITH_AES_256_GCM_SHA384,
        MBEDTLS_TLS_ECDHE_RSA_WITH_AES_256_GCM_SHA384,
        MBEDTLS_TLS_ECDHE_ECDSA_WITH_CHACHA20_POLY1305_SHA256,
        MBEDTLS_TLS_ECDHE_RSA_WITH_CHACHA20_POLY1305_SHA256,
        0
    };

    static mbedtls_ssl_protocol_version native_version(Version version)
    {
        return version == Version::tls_1_3 ? MBEDTLS_SSL_VERSION_TLS1_3 : MBEDTLS_SSL_VERSION_TLS1_2;
    }

    RV Context::init(const ContextDesc& desc)
    {
        if(desc.role != Role::client && desc.role != Role::server) return E_BAD_ARGUMENTS;
        if(desc.min_version < Version::tls_1_2 || desc.max_version > Version::tls_1_3 ||
            desc.min_version > desc.max_version) return E_BAD_ARGUMENTS;
        m_role = desc.role;
        bool client = m_role == Role::client;
        bool verify = client || desc.require_client_certificate;
        if(client && desc.require_client_certificate) return E_BAD_ARGUMENTS;
        if(!client && !desc.identity.certificate) return E_BAD_ARGUMENTS;
        if((desc.identity.certificate == nullptr) != (desc.identity.private_key == nullptr)) return E_BAD_ARGUMENTS;
        if((verify || desc.trust.crl) && !desc.trust.trusted_ca) return E_BAD_ARGUMENTS;
        if(!desc.alpn_protocols.empty() && !desc.alpn_protocols.data()) return E_BAD_ARGUMENTS;

        int ret = mbedtls_ssl_config_defaults(&m_config, client ? MBEDTLS_SSL_IS_CLIENT : MBEDTLS_SSL_IS_SERVER,
            MBEDTLS_SSL_TRANSPORT_STREAM, MBEDTLS_SSL_PRESET_DEFAULT);
        if(ret) return ret == PSA_ERROR_INSUFFICIENT_MEMORY ? E_OUT_OF_MEMORY : E_PROTOCOL_ERROR;
        mbedtls_ssl_conf_min_tls_version(&m_config, native_version(desc.min_version));
        mbedtls_ssl_conf_max_tls_version(&m_config, native_version(desc.max_version));
        mbedtls_ssl_conf_ciphersuites(&m_config, CIPHERSUITES);
        mbedtls_ssl_conf_tls13_key_exchange_modes(&m_config, MBEDTLS_SSL_TLS1_3_KEY_EXCHANGE_MODE_EPHEMERAL);
        mbedtls_ssl_conf_authmode(&m_config, verify ? MBEDTLS_SSL_VERIFY_REQUIRED : MBEDTLS_SSL_VERIFY_NONE);

        if(desc.identity.certificate)
        {
            m_identity = cast_object<Certificate>(desc.identity.certificate->get_object());
            m_key = cast_object<PrivateKey>(desc.identity.private_key->get_object());
            if(!m_identity || !m_key) return E_BAD_ARGUMENTS;
            if(mbedtls_pk_check_pair(&m_identity->m_chain.pk, &m_key->m_key)) return E_KEY_MISMATCH;
            if(mbedtls_ssl_conf_own_cert(&m_config, &m_identity->m_chain, &m_key->m_key)) return E_OUT_OF_MEMORY;
        }
        if(desc.trust.trusted_ca)
        {
            m_trust = cast_object<Certificate>(desc.trust.trusted_ca->get_object());
            if(!m_trust) return E_BAD_ARGUMENTS;
            if(desc.trust.crl)
            {
                m_crl = cast_object<CertificateRevocationList>(desc.trust.crl->get_object());
                if(!m_crl) return E_BAD_ARGUMENTS;
            }
            mbedtls_ssl_conf_ca_chain(&m_config, &m_trust->m_chain, m_crl ? &m_crl->m_crl : nullptr);
        }
        if(!desc.alpn_protocols.empty())
        {
            usize total = 0;
            for(auto name : desc.alpn_protocols)
            {
                if(!name) return E_BAD_ARGUMENTS;
                usize length = strlen(name);
                if(!length || length > MBEDTLS_SSL_MAX_ALPN_NAME_LEN) return E_BAD_ARGUMENTS;
                total += length + 1;
                if(total > MBEDTLS_SSL_MAX_ALPN_LIST_LEN - 2) return E_BAD_ARGUMENTS;
                m_protocols.emplace_back(name);
            }
            // The backend borrows both the pointer array and its null-terminated strings.
            for(auto& protocol : m_protocols) m_alpn.push_back(protocol.c_str());
            m_alpn.push_back(nullptr);
            if(mbedtls_ssl_conf_alpn_protocols(&m_config, m_alpn.data())) return E_BAD_ARGUMENTS;
        }
        return ok;
    }

    LUNA_TLS_API R<Ref<IContext>> new_context(const ContextDesc& desc)
    {
        if(!is_module_initialized(module_tls())) return E_BAD_CALLING_TIME;
        auto context = new_object<Context>();
        RV result = context->init(desc);
        if(failed(result)) return result.errcode();
        return Ref<IContext>(context);
    }
}
