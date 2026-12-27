/*!
* This file is a portion of LunaSDK.
* For conditions of distribution and use, see the disclaimer
* and license in LICENSE.txt
*
* @file TLS.hpp
* @author JXMaster
* @date 2026/12/21
*/
#pragma once
#include "Certificate.hpp"
#include "CertificateRevocationList.hpp"
#include "PrivateKey.hpp"
#include <Luna/Runtime/Module.hpp>
#include "TLS.generated.hpp"

namespace Luna::TLS
{
    //! @addtogroup TLS
    //! @{

    //! TLS error category.
    inline constexpr errcat_t ERROR_CATEGORY = make_error_category(ErrorDomain::LUNA_SDK, LunaErrorCategory::TLS);
    //! The local private key does not match the leaf certificate.
    inline constexpr ResultCode E_KEY_MISMATCH = make_error_code(ErrorDomain::LUNA_SDK, LunaErrorCategory::TLS, -1);
    //! The private key requires a password or could not be decrypted with the supplied password.
    inline constexpr ResultCode E_BAD_PASSWORD = make_error_code(ErrorDomain::LUNA_SDK, LunaErrorCategory::TLS, -2);
    //! Authentication of a required peer certificate failed.
    inline constexpr ResultCode E_CERTIFICATE_VERIFY_FAILED = make_error_code(ErrorDomain::LUNA_SDK, LunaErrorCategory::TLS, -3);
    //! TLS negotiation or record processing failed.
    inline constexpr ResultCode E_PROTOCOL_ERROR = make_error_code(ErrorDomain::LUNA_SDK, LunaErrorCategory::TLS, -4);
    //! The transport ended without an authenticated TLS close alert.
    inline constexpr ResultCode E_TRUNCATED = make_error_code(ErrorDomain::LUNA_SDK, LunaErrorCategory::TLS, -5);

    //! The local endpoint's handshake role.
    enum class Role : u8
    {
        //! Starts the handshake and verifies the server.
        client,
        //! Accepts the handshake and optionally requires a client certificate.
        server
    };

    //! Supported protocol versions.
    enum class Version : u8
    {
        //! No version has been negotiated yet.
        unknown,
        //! TLS 1.2.
        tls_1_2,
        //! TLS 1.3.
        tls_1_3
    };

    //! The local certificate chain and key. Supply both or neither.
    struct IdentityDesc
    {
        //! Leaf certificate followed by any necessary intermediates.
        ICertificate* certificate = nullptr;
        //! Key corresponding to the leaf certificate.
        IPrivateKey* private_key = nullptr;
    };

    //! Application-selected trust material for verifying the peer.
    struct TrustDesc
    {
        //! Explicit trust anchors. Required for clients and for servers requiring client authentication.
        ICertificate* trusted_ca = nullptr;
        //! Optional revocation lists. The application ensures freshness and coverage for all required issuers.
        ICertificateRevocationList* crl = nullptr;
    };

    //! Settings borrowed by @ref new_context for the duration of the call.
    struct ContextDesc
    {
        //! Endpoint role shared by the connections.
        Role role = Role::client;
        //! Required for servers. A client presents its configured identity when requested.
        IdentityDesc identity;
        //! Trust configuration for the peer.
        TrustDesc trust;
        //! Server-only option requiring successful certificate authentication of the client.
        bool require_client_certificate = false;
        //! Lowest enabled TLS version.
        Version min_version = Version::tls_1_2;
        //! Highest enabled TLS version.
        Version max_version = Version::tls_1_3;
        //! Optional ALPN identifiers in preference order, each a null-terminated string of 1 to 255 bytes.
        Span<const c8* const> alpn_protocols;
    };

    //! @interface IContext
    //! Immutable TLS configuration retaining its identity and trust resources.
    //! @remark Serialize use of shared credentials and contexts across threads.
    struct [[Luna::interface("{01A29771-3A03-70AE-84E8-0A3BB35F5757}")]] IContext : virtual Interface
    {
        //! Returns the role selected during construction.
        virtual Role get_role() = 0;
    };

    //! Validates and retains the selected credentials and copies protocol settings.
    //! @param[in] desc Shared settings for future connections.
    //! @return Returns a reusable context, or an error if the configuration is incomplete or invalid.
    LUNA_TLS_API R<Ref<IContext>> new_context(const ContextDesc& desc);

    //! Per-connection settings borrowed during construction.
    struct ConnectionDesc
    {
        //! Required on clients. Supply an ASCII DNS name or an unbracketed IP literal without a port.
        //! Only DNS names are sent as SNI. Leave null on servers.
        const c8* hostname = nullptr;
    };

    //! Lifetime state of one TLS session.
    enum class ConnectionState : u8
    {
        //! Negotiation has yet to complete.
        handshaking,
        //! Application data can be exchanged.
        connected,
        //! The peer sent a close alert or local shutdown needs to be resumed.
        closing,
        //! The local close alert has been sent.
        closed,
        //! A fatal error prevents further I/O.
        error
    };

    //! Transport condition needed to retry the last incomplete operation.
    enum class WaitFor : u8
    {
        //! No outstanding wait.
        none,
        //! Wait for input.
        read,
        //! Wait for output capacity.
        write
    };

    //! @interface IConnection
    //! A single TLS session. Serialize all operations on the connection.
    //! @details When an operation returns E_NOT_READY, consult get_wait_for() and resume the
    //! same operation on readiness. Either direction can be required by any operation.
    struct [[Luna::interface("{01A29771-3A03-7D9C-AC46-EEEB1A89E74F}")]] IConnection : virtual Interface
    {
        //! Returns the borrowed parent context.
        virtual IContext* get_context() = 0;
        //! Returns the current session state.
        virtual ConnectionState get_status() = 0;
        //! Returns the cached fatal error or a zero code.
        virtual ResultCode get_error() = 0;
        //! Returns the last retry condition without performing I/O.
        virtual WaitFor get_wait_for() = 0;
        //! Returns the negotiated version, or Version::unknown before successful negotiation.
        virtual Version get_version() = 0;
        //! Returns the negotiated ALPN identifier borrowed from this connection, or null if absent.
        virtual const c8* get_alpn_protocol() = 0;
        //! Returns an independent certificate snapshot after negotiation, or E_NOT_FOUND if absent.
        virtual R<Ref<ICertificate>> get_peer_certificate() = 0;
        //! Performs handshake work until success, failure or a transport wait.
        virtual RV handshake() = 0;
        //! Sends a plaintext prefix. On E_NOT_READY preserve the buffer, contents and size for retry.
        //! @param[in] buffer Plaintext to send.
        //! @param[in] size Requested byte count.
        //! @param[out] out_sent_bytes Accepted byte count. A successful write can be short.
        virtual RV send(const void* buffer, usize size, usize* out_sent_bytes) = 0;
        //! Receives plaintext. Transport EOF before a close alert returns E_TRUNCATED.
        //! @param[out] buffer Destination for plaintext.
        //! @param[in] size Capacity in bytes.
        //! @param[out] out_received_bytes Bytes received. Zero on a successful nonempty read indicates a close alert.
        virtual RV receive(void* buffer, usize size, usize* out_received_bytes) = 0;
        //! Returns the amount of already decrypted application data without performing I/O.
        virtual usize get_available_bytes() = 0;
        //! Sends the local close alert. The caller owns the underlying transport and its closure.
        virtual RV shutdown() = 0;
    };

    struct IOCallbacks;

    //! Binds one TLS session to an application-owned transport without performing a handshake.
    //! @param[in] context Configuration retained by the new connection.
    //! @param[in] desc Per-connection settings.
    //! @param[in] io Callback descriptor from <Luna/TLS/IO.hpp>. The connection copies it and retains its owner.
    //! @return Returns a connection ready for handshake, or a configuration error.
    LUNA_TLS_API R<Ref<IConnection>> new_connection(IContext* context, const ConnectionDesc& desc, const IOCallbacks& io);

    //! Gets the TLS module for registration after Runtime initialization.
    LUNA_TLS_API Module* module_tls();

    //! @}
}
