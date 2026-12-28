/*!
* This file is a portion of LunaSDK.
* For conditions of distribution and use, see the disclaimer
* and license in LICENSE.txt
*
* @file Connection.cpp
* @author JXMaster
* @date 2026/12/21
*/
#include <Luna/Runtime/PlatformDefines.hpp>
#define LUNA_TLS_API LUNA_EXPORT
#include "TLSImpl.hpp"
#include <mbedtls/net_sockets.h>

namespace Luna::TLS
{
    // Keep URI names, wildcard patterns, port numbers and malformed IP literals out of SNI.
    static bool valid_dns_name(const c8* name)
    {
        usize length = strlen(name);
        if(!length || length > 253) return false;
        usize label = 0;
        bool numeric = true;
        for(usize i = 0; i < length; ++i)
        {
            c8 ch = name[i];
            if(ch == '.')
            {
                if(!label || name[i - 1] == '-') return false;
                label = 0;
                continue;
            }
            if(ch < '0' || ch > '9')
            {
                numeric = false;
                if(ch == '-' && !label) return false;
                if(ch != '-' && !(ch >= 'a' && ch <= 'z') && !(ch >= 'A' && ch <= 'Z')) return false;
            }
            if(++label > 63) return false;
        }
        return !numeric && label && name[length - 1] != '-';
    }

    static int verify_server_name(void* userdata, mbedtls_x509_crt* certificate, int depth, uint32_t* flags)
    {
        if(depth != 0) return 0;
        auto connection = static_cast<Connection*>(userdata);
        // Mbed TLS checks DNS names, including wildcard matching. Insist on a DNS SAN
        // to exclude the legacy Common Name fallback. IP literals never enter SNI.
        for(auto entry = &certificate->subject_alt_names; entry; entry = entry->next)
        {
            const auto& value = entry->buf;
            if(!connection->m_ip_size)
            {
                if(value.tag == (MBEDTLS_ASN1_CONTEXT_SPECIFIC | MBEDTLS_X509_SAN_DNS_NAME)) return 0;
            }
            else if(value.tag == (MBEDTLS_ASN1_CONTEXT_SPECIFIC | MBEDTLS_X509_SAN_IP_ADDRESS) &&
                value.len == connection->m_ip_size && !memcmp(value.p, connection->m_ip, value.len)) return 0;
        }
        *flags |= MBEDTLS_X509_BADCERT_CN_MISMATCH;
        return 0;
    }

    RV Connection::init(Context* context, const ConnectionDesc& desc, const IOCallbacks& io)
    {
        if(!io.send || (!io.receive && !io.receive_timeout)) return E_BAD_ARGUMENTS;
        bool client = context->m_role == Role::client;
        if(client)
        {
            if(!desc.hostname || !*desc.hostname) return E_BAD_ARGUMENTS;
            m_ip_size = mbedtls_x509_crt_parse_cn_inet_pton(desc.hostname, m_ip);
            if(!m_ip_size && !valid_dns_name(desc.hostname)) return E_BAD_ARGUMENTS;
        }
        else if(desc.hostname) return E_BAD_ARGUMENTS;

        m_context = context;
        m_owner = io.owner;
        int ret = mbedtls_ssl_setup(&m_ssl, &context->m_config);
        if(ret) return handle_failure(ret);
        if(client)
        {
            mbedtls_ssl_set_verify(&m_ssl, verify_server_name, this);
            ret = mbedtls_ssl_set_hostname(&m_ssl, m_ip_size ? nullptr : desc.hostname);
            if(ret) return handle_failure(ret);
        }
        mbedtls_ssl_set_bio(&m_ssl, io.userdata, io.send, io.receive, io.receive_timeout);
        return ok;
    }

    RV Connection::handle_failure(int result)
    {
        if(result == MBEDTLS_ERR_SSL_WANT_READ || result == MBEDTLS_ERR_SSL_WANT_WRITE)
        {
            m_wait = result == MBEDTLS_ERR_SSL_WANT_READ ? WaitFor::read : WaitFor::write;
            return E_NOT_READY;
        }
        m_wait = WaitFor::none;
        m_state = ConnectionState::error;
        switch(result)
        {
        case MBEDTLS_ERR_SSL_ALLOC_FAILED: m_error = E_OUT_OF_MEMORY; break;
        case MBEDTLS_ERR_SSL_TIMEOUT: m_error = E_TIMEOUT; break;
        case MBEDTLS_ERR_SSL_CONN_EOF: m_error = E_TRUNCATED; break;
        case MBEDTLS_ERR_NET_RECV_FAILED:
        case MBEDTLS_ERR_NET_SEND_FAILED:
        case MBEDTLS_ERR_NET_CONN_RESET: m_error = E_IO_ERROR; break;
        case MBEDTLS_ERR_X509_CERT_VERIFY_FAILED:
        case MBEDTLS_ERR_SSL_BAD_CERTIFICATE:
        case MBEDTLS_ERR_SSL_NO_CLIENT_CERTIFICATE: m_error = E_CERTIFICATE_VERIFY_FAILED; break;
        default: m_error = E_PROTOCOL_ERROR; break;
        }
        return m_error;
    }

    RV Connection::handshake()
    {
        if(m_state != ConnectionState::handshaking) return E_BAD_CALLING_TIME;
        int ret = mbedtls_ssl_handshake(&m_ssl);
        if(ret) return handle_failure(ret);
        m_version = mbedtls_ssl_get_version_number(&m_ssl) == MBEDTLS_SSL_VERSION_TLS1_3 ?
            Version::tls_1_3 : Version::tls_1_2;
        m_state = ConnectionState::connected;
        m_wait = WaitFor::none;
        return ok;
    }

    const c8* Connection::get_alpn_protocol()
    {
        if(m_version == Version::unknown) return nullptr;
        return mbedtls_ssl_get_alpn_protocol(&m_ssl);
    }

    R<Ref<ICertificate>> Connection::get_peer_certificate()
    {
        if(m_version == Version::unknown || m_state == ConnectionState::error) return E_BAD_CALLING_TIME;
        auto peer = mbedtls_ssl_get_peer_cert(&m_ssl);
        if(!peer) return E_NOT_FOUND;
        auto copy = new_object<Certificate>();
        for(; peer; peer = peer->next)
        {
            int ret = mbedtls_x509_crt_parse_der(&copy->m_chain, peer->raw.p, peer->raw.len);
            if(ret) return ret == PSA_ERROR_INSUFFICIENT_MEMORY ? E_OUT_OF_MEMORY : E_BAD_DATA;
        }
        return Ref<ICertificate>(copy);
    }

    RV Connection::send(const void* buffer, usize size, usize* out_sent_bytes)
    {
        if(!out_sent_bytes) return E_BAD_ARGUMENTS;
        *out_sent_bytes = 0;
        if(m_local_closing || (m_state != ConnectionState::connected && m_state != ConnectionState::closing))
            return E_BAD_CALLING_TIME;
        if(m_pending_data && (m_pending_data != buffer || m_pending_size != size)) return E_BAD_ARGUMENTS;
        if(!size) return ok;
        if(!buffer) return E_BAD_ARGUMENTS;
        int ret = mbedtls_ssl_write(&m_ssl, static_cast<const u8*>(buffer), size);
        if(ret == MBEDTLS_ERR_SSL_WANT_READ || ret == MBEDTLS_ERR_SSL_WANT_WRITE)
        {
            m_pending_data = buffer;
            m_pending_size = size;
        }
        else
        {
            m_pending_data = nullptr;
            m_pending_size = 0;
        }
        if(ret <= 0) return handle_failure(ret);
        *out_sent_bytes = (usize)ret;
        m_wait = WaitFor::none;
        return ok;
    }

    RV Connection::receive(void* buffer, usize size, usize* out_received_bytes)
    {
        if(!out_received_bytes) return E_BAD_ARGUMENTS;
        *out_received_bytes = 0;
        if(m_pending_data || m_peer_closed ||
            (m_state != ConnectionState::connected && m_state != ConnectionState::closed))
            return E_BAD_CALLING_TIME;
        if(!size) return ok;
        if(!buffer) return E_BAD_ARGUMENTS;
        int ret = mbedtls_ssl_read(&m_ssl, static_cast<u8*>(buffer), size);
        if(ret == MBEDTLS_ERR_SSL_PEER_CLOSE_NOTIFY)
        {
            m_peer_closed = true;
            if(m_state == ConnectionState::connected) m_state = ConnectionState::closing;
        }
        else if(ret <= 0) return handle_failure(ret == 0 ? MBEDTLS_ERR_SSL_CONN_EOF : ret);
        else *out_received_bytes = (usize)ret;
        m_wait = WaitFor::none;
        return ok;
    }

    RV Connection::shutdown()
    {
        if(m_state == ConnectionState::closed) return ok;
        if(m_pending_data || (m_state != ConnectionState::connected && m_state != ConnectionState::closing))
            return E_BAD_CALLING_TIME;
        m_local_closing = true;
        m_state = ConnectionState::closing;
        int ret = mbedtls_ssl_close_notify(&m_ssl);
        if(ret) return handle_failure(ret);
        m_state = ConnectionState::closed;
        m_wait = WaitFor::none;
        return ok;
    }

    LUNA_TLS_API R<Ref<IConnection>> new_connection(IContext* context, const ConnectionDesc& desc, const IOCallbacks& io)
    {
        if(!is_module_initialized(module_tls())) return E_BAD_CALLING_TIME;
        if(!context) return E_BAD_ARGUMENTS;
        auto impl = cast_object<Context>(context->get_object());
        if(!impl) return E_BAD_ARGUMENTS;
        auto connection = new_object<Connection>();
        RV result = connection->init(impl, desc, io);
        if(failed(result)) return result.errcode();
        return Ref<IConnection>(connection);
    }
}
