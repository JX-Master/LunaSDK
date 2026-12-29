/*!
* This file is a portion of LunaSDK.
* For conditions of distribution and use, see the disclaimer
* and license in LICENSE.txt
*
* @file Main.cpp
* @author JXMaster
* @date 2026/12/21
*/
#include <Luna/Runtime/Runtime.hpp>
#include <Luna/Runtime/StdIO.hpp>
#include <Luna/Runtime/String.hpp>
#include <Luna/Runtime/Vector.hpp>
#include <Luna/TLS/TLS.hpp>
#include <Luna/TLS/IO.hpp>
#include <Luna/Test/Test.hpp>
#include <mbedtls/net_sockets.h>
#include "../../Shared/TLSFixtures.hpp"
#include <cstdio>
#include <cstdlib>

using namespace Luna;
using namespace Luna::TLS;
using namespace Fixtures;

static bool g_tls_interop_mode = false;
#define check(expr) do { if(g_tls_interop_mode) { if(!(expr)) { fprintf(stderr, "TLSTest failed at line %d: %s\n", __LINE__, #expr); exit(1); } } else { luexpect_true(expr); } } while(0)

static void test_resources()
{
    auto ca = must(new_certificate(bytes(ROOT_CA)));
    auto der = ca->get_der();
    check(!der.empty() && ca->get_der(1).empty());
    auto copy = must(new_certificate(der));
    check(copy->get_der().size() == der.size());
    check(!memcmp(copy->get_der().data(), der.data(), der.size()));
    Vector<u8> extra(der.begin(), der.end());
    extra.push_back(0);
    check(new_certificate({extra.data(), extra.size()}).errcode() == E_BAD_DATA);

    String chain(SERVER_CERT);
    chain.append(ROOT_CA);
    auto identity = must(new_certificate(bytes(chain.c_str())));
    check(identity->get_num_certificates() == 2);
    check(identity->get_der(1).size() == der.size());
    chain.append("-----BEGIN CERTIFICATE-----\ninvalid!\n");
    check(failed(new_certificate(bytes(chain.c_str()))));
    chain.append("-----END CERTIFICATE-----\n");
    check(failed(new_certificate(bytes(chain.c_str()))));
    check(failed(new_certificate({})));
    check(failed(new_certificate(bytes(CLIENT_KEY))));
    check(failed(new_certificate_revocation_list(bytes(ROOT_CA))));
    check(new_private_key(bytes(CLIENT_KEY)).errcode() == E_BAD_PASSWORD);
    check(new_private_key(bytes(CLIENT_KEY), bytes("incorrect")).errcode() == E_BAD_PASSWORD);
    check(failed(new_private_key(bytes(CLIENT_CERT))));

    auto key = must(new_private_key(bytes(CLIENT_KEY), bytes(PASSWORD)));
    // PEM comments starting with '0' (0x30) share the DER SEQUENCE tag byte.
    String commented_cert("01 - Root CA\n");
    commented_cert.append(ROOT_CA);
    auto ca_from_commented = must(new_certificate(bytes(commented_cert.c_str())));
    check(ca_from_commented->get_der().size() == der.size());
    check(!memcmp(ca_from_commented->get_der().data(), der.data(), der.size()));
    String commented_key("01 - Client Key\n");
    commented_key.append(CLIENT_KEY);
    check(new_private_key(bytes(commented_key.c_str()), bytes(PASSWORD)).valid());
    String commented_crl("01 - Client CRL\n");
    commented_crl.append(CLIENT_CRL);
    check(new_certificate_revocation_list(bytes(commented_crl.c_str())).valid());
    ContextDesc desc;
    check(new_context(desc).errcode() == E_BAD_ARGUMENTS);
    desc.trust.trusted_ca = ca.get();
    desc.identity.certificate = identity.get();
    check(new_context(desc).errcode() == E_BAD_ARGUMENTS);
    desc.identity.private_key = key.get();
    check(new_context(desc).errcode() == E_KEY_MISMATCH);
    desc = {};
    desc.role = Role::server;
    check(new_context(desc).errcode() == E_BAD_ARGUMENTS);
    auto crl = must(new_certificate_revocation_list(bytes(CLIENT_CRL)));
    auto device = must(new_certificate(bytes(CLIENT_CERT)));
    desc.identity = {device.get(), key.get()};
    desc.trust.crl = crl.get();
    check(new_context(desc).errcode() == E_BAD_ARGUMENTS);
    desc = {};
    desc.trust.trusted_ca = ca.get();
    desc.require_client_certificate = true;
    check(new_context(desc).errcode() == E_BAD_ARGUMENTS);
    desc.require_client_certificate = false;
    desc.min_version = TLS::Version::tls_1_3;
    desc.max_version = TLS::Version::tls_1_2;
    check(new_context(desc).errcode() == E_BAD_ARGUMENTS);
    desc = {};
    desc.trust.trusted_ca = ca.get();
    const c8* protocols[] = {""};
    desc.alpn_protocols = {protocols, 1};
    check(new_context(desc).errcode() == E_BAD_ARGUMENTS);
}

// Each direction can fragment traffic, block, or end without a TLS close alert.
struct Pipe
{
    Vector<u8> data;
    usize offset = 0;
    bool blocked = false;
    bool eof = false;
};

struct Endpoint
{
    Pipe* input;
    Pipe* output;

    static int send(void* arg, const unsigned char* buffer, size_t size)
    {
        auto& pipe = *static_cast<Endpoint*>(arg)->output;
        if(pipe.blocked) return MBEDTLS_ERR_SSL_WANT_WRITE;
        usize chunk = size < 47 ? size : 47;
        pipe.data.insert(pipe.data.end(), buffer, buffer + chunk);
        return (int)chunk;
    }

    static int receive(void* arg, unsigned char* buffer, size_t size)
    {
        auto& pipe = *static_cast<Endpoint*>(arg)->input;
        usize available = pipe.data.size() - pipe.offset;
        if(!available) return pipe.eof ? 0 : MBEDTLS_ERR_SSL_WANT_READ;
        usize chunk = size < available ? size : available;
        if(chunk > 31) chunk = 31;
        memcpy(buffer, pipe.data.data() + pipe.offset, chunk);
        pipe.offset += chunk;
        return (int)chunk;
    }

    IOCallbacks io() { return {this, send, receive}; }
};

struct Session
{
    Pipe outgoing, incoming;
    Endpoint client_io{&incoming, &outgoing};
    Endpoint server_io{&outgoing, &incoming};
    Ref<IConnection> client, server;

    Session(IContext* c, IContext* s, const c8* host = "service.test")
    {
        client = must(new_connection(c, {host}, client_io.io()));
        server = must(new_connection(s, {}, server_io.io()));
    }

    ResultCode negotiate()
    {
        for(usize i = 0; i < 128; ++i)
        {
            for(auto connection : {client.get(), server.get()})
            {
                if(connection->get_status() == ConnectionState::connected) continue;
                RV result = connection->handshake();
                if(result.errcode() == E_NOT_READY) check(connection->get_wait_for() != WaitFor::none);
                else if(failed(result))
                {
                    check(connection->get_status() == ConnectionState::error);
                    check(connection->get_error() == result.errcode());
                    return result.errcode();
                }
            }
            if(client->get_status() == ConnectionState::connected && server->get_status() == ConnectionState::connected)
                return ResultCode(0);
        }
        check(false);
        return E_TIMEOUT;
    }
};

static void test_session(TLS::Version version, bool mutual)
{
    auto c = make_context(Role::client, mutual, version);
    auto s = make_context(Role::server, mutual, version);
    Session pair(c.get(), s.get());
    check(pair.client->get_context() == c.get());
    check(pair.client->get_status() == ConnectionState::handshaking);
    check(pair.client->get_version() == TLS::Version::unknown);
    pair.outgoing.blocked = true;
    check(pair.client->handshake().errcode() == E_NOT_READY);
    check(pair.client->get_wait_for() == WaitFor::write);
    pair.outgoing.blocked = false;
    check(succeeded(pair.negotiate()));
    check(pair.client->get_version() == version && pair.server->get_version() == version);
    check(!strcmp(pair.client->get_alpn_protocol(), "test/1"));
    check(pair.client->get_wait_for() == WaitFor::none);
    auto peer = must(pair.client->get_peer_certificate());
    if(mutual) check(pair.server->get_peer_certificate().valid());
    else check(pair.server->get_peer_certificate().errcode() == E_NOT_FOUND);

    c.reset();
    s.reset();
    u8 buffer[128] = {};
    usize count = 0;
    check(pair.server->receive(buffer, 1, &count).errcode() == E_NOT_READY);
    check(pair.server->get_wait_for() == WaitFor::read);
    constexpr c8 message[] = "an application message";
    pair.outgoing.blocked = true;
    check(pair.client->send(message, sizeof(message), &count).errcode() == E_NOT_READY && !count);
    check(pair.client->get_wait_for() == WaitFor::write);
    check(pair.client->send(message, 1, &count).errcode() == E_BAD_ARGUMENTS);
    check(pair.client->shutdown().errcode() == E_BAD_CALLING_TIME);
    pair.outgoing.blocked = false;
    check(pair.client->send(message, sizeof(message), &count).valid() && count == sizeof(message));
    check(pair.server->receive(buffer, 1, &count).valid() && count == 1);
    check(pair.server->get_available_bytes() == sizeof(message) - 1);
    check(pair.server->receive(buffer + 1, sizeof(buffer) - 1, &count).valid());
    check(count == sizeof(message) - 1 && !memcmp(buffer, message, sizeof(message)));

    // A single plaintext request can span several records. Advance only by the accepted prefix.
    Vector<u8> payload(20000);
    for(usize i = 0; i < payload.size(); ++i) payload[i] = (u8)i;
    usize offset = 0;
    while(offset < payload.size())
    {
        check(pair.server->send(payload.data() + offset, payload.size() - offset, &count).valid());
        check(count && count < payload.size());
        offset += count;
    }
    offset = 0;
    while(offset < payload.size())
    {
        check(pair.client->receive(buffer, sizeof(buffer), &count).valid());
        check(count && offset + count <= payload.size());
        check(!memcmp(buffer, payload.data() + offset, count));
        offset += count;
    }

    pair.incoming.blocked = true;
    check(pair.server->shutdown().errcode() == E_NOT_READY);
    check(pair.server->get_status() == ConnectionState::closing);
    pair.incoming.blocked = false;
    check(pair.server->shutdown().valid());
    check(pair.server->get_status() == ConnectionState::closed);
    check(pair.client->receive(buffer, sizeof(buffer), &count).valid() && !count);
    check(pair.client->get_status() == ConnectionState::closing);
    check(pair.client->shutdown().valid());
    pair.client.reset();
    auto leaf = must(new_certificate(bytes(SERVER_CERT)));
    check(peer->get_der().size() == leaf->get_der().size());
    check(!memcmp(peer->get_der().data(), leaf->get_der().data(), leaf->get_der().size()));
}

static void test_authentication(TLS::Version version)
{
    auto c = make_context(Role::client, false, version);
    auto s = make_context(Role::server, false, version);
    Session pair(c.get(), s.get());
    check(failed(new_connection(c.get(), {}, pair.client_io.io())));
    check(failed(new_connection(c.get(), {"https://service.test"}, pair.client_io.io())));
    check(failed(new_connection(c.get(), {"service.test"}, {})));
    check(failed(new_connection(s.get(), {"service.test"}, pair.server_io.io())));
    auto unrelated = must(new_certificate(bytes(CLIENT_CERT)));
    ContextDesc desc;
    desc.trust.trusted_ca = unrelated.get();
    auto untrusted = must(new_context(desc));
    Session wrong_ca(untrusted.get(), s.get());
    check(wrong_ca.negotiate() == E_CERTIFICATE_VERIFY_FAILED);
    for(auto name : {"127.0.0.1", "::1"})
    {
        Session ip(c.get(), s.get(), name);
        check(succeeded(ip.negotiate()));
    }
    for(auto name : {"wrong.test", "127.0.0.2", "::2"})
    {
        Session mismatch(c.get(), s.get(), name);
        check(mismatch.negotiate() == E_CERTIFICATE_VERIFY_FAILED);
    }
    for(auto cert : {CN_ONLY, EXPIRED})
    {
        auto invalid = make_context(Role::server, false, version, cert);
        Session bad(c.get(), invalid.get());
        check(bad.negotiate() == E_CERTIFICATE_VERIFY_FAILED);
    }
    auto required = make_context(Role::server, true, version);
    Session missing(c.get(), required.get());
    check(failed(missing.negotiate()));
    auto device = make_context(Role::client, true, version);
    auto updated = make_context(Role::server, true, version, SERVER_CERT, true);
    Session revoked(device.get(), updated.get());
    check(revoked.negotiate() == E_CERTIFICATE_VERIFY_FAILED);
    Session existing(device.get(), required.get());
    check(succeeded(existing.negotiate()));
    existing.outgoing.eof = true;
    u8 byte;
    usize count;
    check(existing.server->receive(&byte, 1, &count).errcode() == E_TRUNCATED);
    check(existing.server->get_status() == ConnectionState::error);
}

static void test_callbacks()
{
    auto context = make_context(Role::client, false, TLS::Version::unknown);
    auto owner = must(new_certificate(bytes(ROOT_CA)));
    IOCallbacks callbacks;
    callbacks.owner = ObjRef(owner.object());
    callbacks.send = [](void*, const u8*, size_t size) { return (int)size; };
    callbacks.receive_timeout = [](void*, u8*, size_t, uint32_t) { return MBEDTLS_ERR_SSL_TIMEOUT; };
    auto connection = must(new_connection(context.get(), {"service.test"}, callbacks));
    callbacks = {};
    check(object_ref_count(owner.object()) == 2);
    check(connection->handshake().errcode() == E_TIMEOUT);
    check(connection->get_error() == E_TIMEOUT);
    check(connection->get_wait_for() == WaitFor::none);
    connection.reset();
    check(object_ref_count(owner.object()) == 1);
}

static void test_half_close(TLS::Version version)
{
    auto c = make_context(Role::client, false, version);
    auto s = make_context(Role::server, false, version);
    Session pair(c.get(), s.get());
    check(succeeded(pair.negotiate()));
    check(pair.client->shutdown().valid());
    check(pair.client->get_status() == ConnectionState::closed);

    u8 buffer[32] = {};
    usize count = 0;
    check(pair.server->receive(buffer, sizeof(buffer), &count).valid() && !count);
    check(pair.server->get_status() == ConnectionState::closing);

    constexpr c8 reply[] = "reply";
    check(pair.server->send(reply, sizeof(reply) - 1, &count).valid() && count == sizeof(reply) - 1);
    check(pair.server->shutdown().valid());
    check(pair.server->get_status() == ConnectionState::closed);

    check(pair.client->receive(buffer, sizeof(buffer), &count).valid() && count == sizeof(reply) - 1);
    check(!memcmp(buffer, reply, sizeof(reply) - 1));
    check(pair.client->get_status() == ConnectionState::closed);
    check(pair.client->receive(buffer, sizeof(buffer), &count).valid() && !count);
    check(pair.client->get_status() == ConnectionState::closed);
    check(pair.client->receive(buffer, sizeof(buffer), &count).errcode() == E_BAD_CALLING_TIME);
}

static void test_key_generation_and_inspection()
{
    check(generate_ec_p256_key_pair({}).errcode() == E_BAD_ARGUMENTS);
    constexpr c8 gen_pass[] = "StrongTestPassphrase!2026";
    auto gen = must(generate_ec_p256_key_pair(bytes(gen_pass)));
    check(gen.private_key.valid());
    check(!gen.encrypted_pkcs8_pem.empty());
    String pem_str((const c8*)gen.encrypted_pkcs8_pem.data(), gen.encrypted_pkcs8_pem.size());
    check(strstr(pem_str.c_str(), "-----BEGIN ENCRYPTED PRIVATE KEY-----") == pem_str.c_str());
    check(strstr(pem_str.c_str(), "-----END ENCRYPTED PRIVATE KEY-----") != nullptr);
    bool any_nonzero = false;
    for(u8 b : gen.public_key_sha256) any_nonzero = any_nonzero || b != 0;
    check(any_nonzero);

    Span<const u8> pem_span(gen.encrypted_pkcs8_pem.data(), gen.encrypted_pkcs8_pem.size());
    check(new_private_key(pem_span).errcode() == E_BAD_PASSWORD);
    check(new_private_key(pem_span, bytes("wrong-passphrase")).errcode() == E_BAD_PASSWORD);
    auto reimported = must(new_private_key(pem_span, bytes(gen_pass)));
    check(reimported.valid());

    CsrDesc csr_desc;
    check(create_certificate_signing_request(gen.private_key.get(), csr_desc).errcode() == E_BAD_ARGUMENTS);
    csr_desc.common_name = "bad\nname";
    check(create_certificate_signing_request(gen.private_key.get(), csr_desc).errcode() == E_BAD_ARGUMENTS);
    csr_desc.common_name = "RetroVibe POS 12345";
    auto csr = must(create_certificate_signing_request(gen.private_key.get(), csr_desc));
    check(strstr(csr.c_str(), "-----BEGIN CERTIFICATE REQUEST-----") == csr.c_str());
    check(strstr(csr.c_str(), "-----END CERTIFICATE REQUEST-----") != nullptr);

    auto ca = must(new_certificate(bytes(ROOT_CA)));
    auto ca_info = must(get_certificate_info(ca.get()));
    check(ca_info.is_ca);
    check(ca_info.valid_until > ca_info.valid_from);
    check(!ca_info.serial.empty());
    check(!ca_info.subject_common_name.empty());
    check(get_certificate_info(ca.get(), 1).errcode() == E_NOT_FOUND);

    auto client_cert = must(new_certificate(bytes(CLIENT_CERT)));
    auto server_cert = must(new_certificate(bytes(SERVER_CERT)));
    auto client_key = must(new_private_key(bytes(CLIENT_KEY), bytes(PASSWORD)));
    auto client_info = must(get_certificate_info(client_cert.get()));
    check(!client_info.is_ca);
    check(client_info.valid_until > client_info.valid_from);
    check(must(verify_key_pair(client_cert.get(), client_key.get())) == true);
    check(must(verify_key_pair(server_cert.get(), client_key.get())) == false);
    check(must(verify_key_pair(client_cert.get(), gen.private_key.get())) == false);

    auto roots = new_system_root_certificates();
    check(roots.valid() && roots.get()->get_num_certificates() > 0);
}

static void dump_generated_for_interop(const c8* pass)
{
    auto gen = must(generate_ec_p256_key_pair(bytes(pass)));
    CsrDesc csr_desc;
    csr_desc.common_name = "RetroVibe POS 42";
    auto csr = must(create_certificate_signing_request(gen.private_key.get(), csr_desc));
    String hex;
    static constexpr c8 digits[] = "0123456789abcdef";
    for(u8 b : gen.public_key_sha256)
    {
        hex.push_back(digits[b >> 4]);
        hex.push_back(digits[b & 0x0F]);
    }
    String out;
    out.append("PUBKEY_SHA256=");
    out.append(hex);
    out.append("\n");
    out.append((const c8*)gen.encrypted_pkcs8_pem.data(), gen.encrypted_pkcs8_pem.size());
    out.append(csr);
    usize written = 0;
    lupanic_if_failed(write_standard_output(out.data(), out.size(), &written));
}

static void run_tests()
{
    test_resources();
    test_key_generation_and_inspection();
    test_callbacks();
    for(auto version : {TLS::Version::tls_1_2, TLS::Version::tls_1_3})
    {
        test_session(version, false);
        test_session(version, true);
        test_half_close(version);
        test_authentication(version);
    }
}

// Interop.py supplies an independent peer over binary pipes. Keep stdout exclusively for TLS.
static void interop_peer(Role role, const c8* hostname)
{
    IOCallbacks io;
    io.send = [](void*, const u8* data, size_t size)
    {
        usize sent;
        return failed(write_standard_output(data, size, &sent)) ? MBEDTLS_ERR_NET_SEND_FAILED : (int)sent;
    };
    io.receive = [](void*, u8* data, size_t size)
    {
        usize received;
        return failed(read_standard_input(data, size, &received)) ? MBEDTLS_ERR_NET_RECV_FAILED : (int)received;
    };
    auto context = make_context(role, true, TLS::Version::unknown);
    auto connection = must(new_connection(context.get(), {hostname}, io));
    check(connection->handshake().valid());
    auto peer = must(connection->get_peer_certificate());
    auto expected = must(new_certificate(bytes(role == Role::client ? SERVER_CERT : CLIENT_CERT)));
    check(peer->get_der().size() == expected->get_der().size());
    check(!memcmp(peer->get_der().data(), expected->get_der().data(), peer->get_der().size()));
    auto protocol = connection->get_alpn_protocol();
    check(protocol && !strcmp(protocol, "test/1"));
    usize count;
    check(connection->send("ping", 4, &count).valid() && count == 4);
    c8 response[4];
    check(connection->receive(response, 4, &count).valid() && count == 4 && !memcmp(response, "pong", 4));
    check(connection->shutdown().valid());
}

namespace
{
    Module* const g_tls_modules[] = { module_tls() };

    Test::RunConfig make_tls_run_config()
    {
        Test::RunConfig config;
        config.suite_name = "TLSTest";
        config.modules = { g_tls_modules, sizeof(g_tls_modules) / sizeof(g_tls_modules[0]) };
        return config;
    }
}

LUNA_TEST(TLS, Suite)
{
    run_tests();
}

int main(int argc, const char** argv)
{
    if(argc == 3 && !strcmp(argv[1], "--dump-generated"))
    {
        g_tls_interop_mode = true;
        lupanic_if_failed(Luna::init());
        lupanic_if_failed(add_modules({module_tls()}));
        lupanic_if_failed(init_modules());
        dump_generated_for_interop(argv[2]);
        Luna::close();
        return 0;
    }
    bool client = argc == 3 && !strcmp(argv[1], "--interop-client");
    bool server = argc == 2 && !strcmp(argv[1], "--interop-server");
    if(client || server)
    {
        g_tls_interop_mode = true;
        lupanic_if_failed(Luna::init());
        lupanic_if_failed(add_modules({module_tls()}));
        lupanic_if_failed(init_modules());
        interop_peer(client ? Role::client : Role::server, client ? argv[2] : nullptr);
        Luna::close();
        return 0;
    }
    return Test::run_tests(argc, argv, make_tls_run_config());
}
