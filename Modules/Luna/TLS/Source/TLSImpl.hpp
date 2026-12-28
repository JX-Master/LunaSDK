/*!
* This file is a portion of LunaSDK.
* For conditions of distribution and use, see the disclaimer
* and license in LICENSE.txt
*
* @file TLSImpl.hpp
* @author JXMaster
* @date 2026/12/21
*/
#pragma once
#include "../TLS.hpp"
#include "../IO.hpp"
#include <Luna/Runtime/String.hpp>
#include <Luna/Runtime/Vector.hpp>
#include "TLSImpl.generated.hpp"

namespace Luna::TLS
{
    struct [[Luna::struct("{01A29771-3A03-7887-8996-6B6B8DAAFE44}")]] Certificate : ICertificate
    {
        luiimpl();
        mbedtls_x509_crt m_chain;
        Certificate() { mbedtls_x509_crt_init(&m_chain); }
        ~Certificate() { mbedtls_x509_crt_free(&m_chain); }
        usize get_num_certificates() override;
        Span<const u8> get_der(usize index) override;
    };

    struct [[Luna::struct("{01A29771-3A03-781E-9C10-5158053C9DBB}")]] PrivateKey : IPrivateKey
    {
        luiimpl();
        mbedtls_pk_context m_key;
        PrivateKey() { mbedtls_pk_init(&m_key); }
        ~PrivateKey() { mbedtls_pk_free(&m_key); }
    };

    struct [[Luna::struct("{01A29771-3A04-79BC-949A-B1A2E8BCEDB2}")]] CertificateRevocationList : ICertificateRevocationList
    {
        luiimpl();
        mbedtls_x509_crl m_crl;
        CertificateRevocationList() { mbedtls_x509_crl_init(&m_crl); }
        ~CertificateRevocationList() { mbedtls_x509_crl_free(&m_crl); }
    };

    struct [[Luna::struct("{01A29771-3A04-7B1F-8283-AC7892C75076}")]] Context : IContext
    {
        luiimpl();
        Role m_role = Role::client;
        Ref<Certificate> m_identity;
        Ref<PrivateKey> m_key;
        Ref<Certificate> m_trust;
        Ref<CertificateRevocationList> m_crl;
        Vector<String> m_protocols;
        Vector<const c8*> m_alpn;
        mbedtls_ssl_config m_config;

        Context() { mbedtls_ssl_config_init(&m_config); }
        ~Context() { mbedtls_ssl_config_free(&m_config); }
        RV init(const ContextDesc& desc);
        Role get_role() override { return m_role; }
    };

    struct [[Luna::struct("{01A29771-3A04-7527-9E72-A03B31144DC0}")]] Connection : IConnection
    {
        luiimpl();
        Ref<Context> m_context;
        ObjRef m_owner;
        mbedtls_ssl_context m_ssl;
        ConnectionState m_state = ConnectionState::handshaking;
        WaitFor m_wait = WaitFor::none;
        ResultCode m_error;
        Version m_version = Version::unknown;
        u32 m_ip[4] = {};
        usize m_ip_size = 0;
        const void* m_pending_data = nullptr;
        usize m_pending_size = 0;
        bool m_peer_closed = false;
        bool m_local_closing = false;

        Connection() { mbedtls_ssl_init(&m_ssl); }
        ~Connection() { mbedtls_ssl_free(&m_ssl); }
        RV init(Context* context, const ConnectionDesc& desc, const IOCallbacks& io);
        RV handle_failure(int result);
        IContext* get_context() override { return m_context.get(); }
        ConnectionState get_status() override { return m_state; }
        ResultCode get_error() override { return m_error; }
        WaitFor get_wait_for() override { return m_wait; }
        Version get_version() override { return m_version; }
        const c8* get_alpn_protocol() override;
        R<Ref<ICertificate>> get_peer_certificate() override;
        RV handshake() override;
        RV send(const void* buffer, usize size, usize* out_sent_bytes) override;
        RV receive(void* buffer, usize size, usize* out_received_bytes) override;
        usize get_available_bytes() override { return mbedtls_ssl_get_bytes_avail(&m_ssl); }
        RV shutdown() override;
    };
}
