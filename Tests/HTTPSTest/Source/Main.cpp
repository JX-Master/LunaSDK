/*!
* This file is a portion of LunaSDK.
* For conditions of distribution and use, see the disclaimer
* and license in LICENSE.txt
*
* @file Main.cpp
* @author JXMaster
* @date 2026/12/22
*/
#include <Luna/HTTPS/HTTPS.hpp>
#include <Luna/TLSNetwork/TLSNetwork.hpp>
#include "../../Shared/HTTPChecks.hpp"
#include "../../Shared/TLSFixtures.hpp"

using namespace HTTPChecks;
using TLS::Role;
using Fixtures::must;

static Ref<TLS::IContext> context(Role role, bool mutual, const c8* protocol = "http/1.1", bool revoke = false)
{
    return Fixtures::make_context(role, mutual, TLS::Version::unknown, Fixtures::SERVER_CERT, revoke, protocol);
}

static bool loopback_test(bool ipv6, bool mutual, const c8* host, const c8* protocol)
{
    auto server_context = context(Role::server, mutual, protocol);
    auto client_context = context(Role::client, mutual, protocol);
    Echo echo;
    Ref<TLS::ICertificate> snapshot;
    bool identity = true;
    auto handler = [&](const Request& request, const HTTPS::RequestContext& peer)
    {
        if(mutual)
        {
            if(!peer.peer_certificate) identity = false;
            if(echo.calls && echo.calls < 4 && snapshot.get() != peer.peer_certificate) identity = false;
            if(echo.calls == 4 && snapshot.get() == peer.peer_certificate) identity = false;
            if(!echo.calls) snapshot = peer.peer_certificate;
        }
        else if(peer.peer_certificate) identity = false;
        return echo(request);
    };
    auto address = loopback(ipv6);
    check(HTTPS::new_server(address, client_context.get(), handler).errcode() == E_BAD_ARGUMENTS);
    check(HTTPS::new_server(address, nullptr, handler).errcode() == E_BAD_ARGUMENTS);
    auto server = must(HTTPS::new_server(address, server_context.get(), handler));
    check(server->get_local_address(address).valid());
    ClientEndpoint endpoint{host, address};
    check(HTTPS::new_client(endpoint, server_context.get()).errcode() == E_BAD_ARGUMENTS);
    check(HTTPS::new_client(endpoint, nullptr).errcode() == E_BAD_ARGUMENTS);
    auto client = must(HTTPS::new_client(endpoint, client_context.get(), policy()));
    server_context.reset();
    client_context.reset();
    check(exchange_test(client.get(), server.get(), echo));
    check(identity);
    c8 authority[64];
    snprintf(authority, sizeof(authority), ipv6 ? "[%s]:%u" : "%s:%u", host,
        (u32)(ipv6 ? address.ipv6.port : address.ipv4.port));
    check(!echo.host.compare(authority));
    server->close();
    client->close();
    if(mutual)
    {
        auto expected = must(TLS::new_certificate(Fixtures::bytes(Fixtures::CLIENT_CERT)));
        check(snapshot && snapshot->get_der(0).size() == expected->get_der(0).size());
        check(!memcmp(snapshot->get_der(0).data(), expected->get_der(0).data(), expected->get_der(0).size()));
    }
    return true;
}

// Test-only second client. Its certificate uses the public fixture's server key
// under a separate disposable CA so the two client identities have different keys.
static constexpr c8 SECOND_CA[] = R"pem(-----BEGIN CERTIFICATE-----
MIIBWzCCAQGgAwIBAgIISuLU/QYjGf8wCgYIKoZIzj0EAwIwIDEeMBwGA1UEAxMV
THVuYVNESyBIVFRQUyB0ZXN0IENBMCAXDTIwMDEwMTAwMDAwMFoYDzIxMDAwMTAx
MDAwMDAwWjAgMR4wHAYDVQQDExVMdW5hU0RLIEhUVFBTIHRlc3QgQ0EwWTATBgcq
hkjOPQIBBggqhkjOPQMBBwNCAAQsHahqSJJDaQMzOMIQoXpcKHWssFdnlTXQk5SH
HJ/blfBJrwX95Vg5bihh6j14LyQ2KghOYOjQb1PLCeDfxPGboyMwITAPBgNVHRMB
Af8EBTADAQH/MA4GA1UdDwEB/wQEAwICBDAKBggqhkjOPQQDAgNIADBFAiEA89+C
tvq22zlafKWADF4mfmMTr00aWvG9N5jpsLIrkLoCIHgsNL5hl2H5jQrPQbGiDYV+
mM0D+Ylx72lIRKOClut8
-----END CERTIFICATE-----
)pem";
static constexpr c8 SECOND_CLIENT[] = R"pem(-----BEGIN CERTIFICATE-----
MIIBazCCARGgAwIBAgIBKjAKBggqhkjOPQQDAjAgMR4wHAYDVQQDExVMdW5hU0RL
IEhUVFBTIHRlc3QgQ0EwIBcNMjAwMTAxMDAwMDAwWhgPMjEwMDAxMDEwMDAwMDBa
MCUxIzAhBgNVBAMTGkx1bmFTREsgc2Vjb25kIHRlc3QgY2xpZW50MFkwEwYHKoZI
zj0CAQYIKoZIzj0DAQcDQgAE1P7ph42DnNVA0Y6ZRKy5mc3veN6nhHWp1iIz7prg
76G2XUWwBOQ1q7UdpfAAutzsocx4GhqJoBVkqI/7trjiqqM1MDMwDAYDVR0TAQH/
BAIwADAOBgNVHQ8BAf8EBAMCB4AwEwYDVR0lBAwwCgYIKwYBBQUHAwIwCgYIKoZI
zj0EAwIDSAAwRQIgEew54LaCauX97NMECzU2LrDhdIPRU8i4+lk5QsX1SL8CIQDV
h3r/yFw2RSYdI459TNq6jOL/4+UG0ZSRmQwdKlMiAA==
-----END CERTIFICATE-----
)pem";

static bool identity_test()
{
    using Fixtures::bytes;
    String roots = Fixtures::ROOT_CA;
    roots.append(SECOND_CA);
    auto trust = must(TLS::new_certificate(bytes(roots.c_str())));
    auto cert = must(TLS::new_certificate(bytes(Fixtures::SERVER_CERT)));
    auto key = must(TLS::new_private_key(bytes(Fixtures::SERVER_KEY), bytes(Fixtures::PASSWORD)));
    TLS::ContextDesc desc;
    desc.role = Role::server;
    desc.identity = {cert.get(), key.get()};
    desc.trust.trusted_ca = trust.get();
    desc.require_client_certificate = true;
    auto server_context = must(TLS::new_context(desc));
    auto first = must(TLS::new_certificate(bytes(Fixtures::CLIENT_CERT)));
    auto second = must(TLS::new_certificate(bytes(SECOND_CLIENT)));
    desc.role = Role::client;
    desc.require_client_certificate = false;
    desc.identity.certificate = second.get();
    auto second_context = must(TLS::new_context(desc));

    usize verified = 0;
    auto server = must(HTTPS::new_server(loopback(), server_context.get(),
        [&](const Request& request, const HTTPS::RequestContext& peer) -> R<Response>
        {
            if(!peer.peer_certificate) return E_BAD_DATA;
            auto actual = peer.peer_certificate->get_der(0);
            auto expected = (!request.target.compare("/one") ? first : second)->get_der(0);
            if(actual.size() != expected.size() || memcmp(actual.data(), expected.data(), actual.size()))
                return E_BAD_DATA;
            ++verified;
            return Response();
        }));
    ClientEndpoint endpoint;
    endpoint.hostname = "service.test";
    check(server->get_local_address(endpoint.address).valid());
    Ref<IClient> clients[] = {
        must(HTTPS::new_client(endpoint, context(Role::client, true).get(), policy())),
        must(HTTPS::new_client(endpoint, second_context.get(), policy()))
    };
    for(usize round = 0; round < 3; ++round)
    {
        for(usize i = 0; i < 2; ++i)
        {
            ClientRequest request;
            request.target = i ? "/two" : "/one";
            check(clients[i]->submit(move(request)).valid());
        }
        usize completed = 0;
        u64 end = timeout();
        while(completed != 2 && get_ticks() < end)
        {
            check(server->poll(1).valid());
            for(auto& client : clients)
            {
                ClientEvent event;
                auto n = client->poll({&event, 1});
                check(n.valid());
                if(!n.get()) continue;
                check(event.type == ClientEventType::completed);
                check(event.exchange->get_response_head()->status_code == 200);
                ++completed;
            }
        }
        check(completed == 2);
    }
    return verified == 6;
}

static bool authentication_test()
{
    usize calls = 0;
    auto handler = [&](const Request&) -> R<Response>
    {
        ++calls;
        return Response();
    };
    auto server = must(HTTPS::new_server(loopback(), context(Role::server, true).get(), handler));
    auto rejected = [&](IServer* listener, const c8* hostname, TLS::IContext* settings)
    {
        ClientEndpoint endpoint;
        endpoint.hostname = hostname;
        check(listener->get_local_address(endpoint.address).valid());
        auto client = must(HTTPS::new_client(endpoint, settings));
        auto exchange = must(client->submit({}));
        ClientEvent event;
        check(wait_event(client.get(), listener, event));
        check(event.type == ClientEventType::error && failed(exchange->get_error()) && !calls);
        return true;
    };
    check(rejected(server.get(), "wrong.test", context(Role::client, true).get()));
    check(rejected(server.get(), "service.test", context(Role::client, false).get()));
    auto revoke = context(Role::server, true, "http/1.1", true);
    auto revoked = must(HTTPS::new_server(loopback(), revoke.get(), handler));
    check(rejected(revoked.get(), "service.test", context(Role::client, true).get()));
    auto unsupported = must(HTTPS::new_server(loopback(), context(Role::server, false, "h2").get(), handler));
    check(rejected(unsupported.get(), "service.test", context(Role::client, false, "h2").get()));

    // A stalled connection and earlier failed handshakes must not block a valid client.
    ClientEndpoint endpoint;
    endpoint.hostname = "service.test";
    check(server->get_local_address(endpoint.address).valid());
    auto stalled = must(Network::new_tcp_socket(endpoint.address.family));
    check(stalled->connect(endpoint.address).valid());
    auto client = must(HTTPS::new_client(endpoint, context(Role::client, true).get()));
    check(client->submit({}).valid());
    ClientEvent event;
    check(wait_event(client.get(), server.get(), event) && event.type == ClientEventType::completed);
    check(calls == 1);
    client->close();
    check(stalled->get_status() == Network::TCPConnectionState::connected);
    u64 earliest = timeout(8);
    u64 end = timeout(13);
    while(get_ticks() < end)
    {
        check(server->poll(100).valid());
        u8 byte;
        usize size;
        RV r = stalled->receive(&byte, 1, &size);
        if(r.valid()) return !size && calls == 1 && get_ticks() >= earliest;
        check(r.errcode() == E_NOT_READY);
    }
    check(false);
}

static bool interop_client(u16 port, const c8* scenario)
{
    ClientEndpoint endpoint{"service.test", loopback(false, port)};
    auto options = policy();
    options.streaming_buffer_size = 7;
    auto client = must(HTTPS::new_client(endpoint, context(Role::client, true).get(), options));
    RequestOptions stream;
    stream.receive_mode = ReceiveMode::streaming;
    ClientRequest request;
    request.method = "POST";
    request.body = Blob("ping", 4);
    auto x = must(client->submit(move(request), stream));
    String body;
    for(;;)
    {
        ClientEvent event;
        check(wait_event(client.get(), nullptr, event));
        if(event.type == ClientEventType::error)
        {
            if(!strcmp(scenario, "truncated")) return x->get_error() == TLS::E_TRUNCATED;
            if(!strcmp(scenario, "short")) return x->get_error() == E_BAD_DATA;
            fprintf(stderr, "Unexpected HTTPS failure: %s\n", explain(x->get_error()));
            return false;
        }
        if(event.type == ClientEventType::body_available)
        {
            c8 data[7];
            usize size;
            check(x->receive(data, sizeof(data), &size).valid() && size);
            body.append(data, size);
        }
        if(event.type == ClientEventType::completed)
        {
            check(strcmp(scenario, "short") && strcmp(scenario, "truncated"));
            check(body.compare("independent HTTPS peer") == 0);
            auto response = must(x->take_response());
            check(response.head.status_code == 200);
            if(!strcmp(scenario, "chunked")) check(response.trailers.size() == 1);
            return true;
        }
    }
}

static bool interop_server()
{
    bool verified = false;
    auto server = must(HTTPS::new_server(loopback(), context(Role::server, true).get(),
        [&](const Request& request, const HTTPS::RequestContext& peer) -> R<Response>
        {
            verified = peer.peer_certificate && request.body.size() == 4 && !memcmp(request.body.data(), "ping", 4);
            Response response;
            response.body = Blob("pong", 4);
            response.close_connection = true;
            return response;
        }));
    Network::SocketAddress address;
    check(server->get_local_address(address).valid());
    printf("%u\n", (u32)address.ipv4.port);
    fflush(stdout);
    u64 end = timeout(10);
    while(get_ticks() < end)
    {
        auto n = server->poll(100);
        check(n.valid());
        if(n.get()) return verified;
    }
    return false;
}

static bool partial_request_half_close_test()
{
    auto server_context = context(Role::server, false, "http/1.1");
    auto client_context = context(Role::client, false, "http/1.1");
    auto server = must(HTTPS::new_server(loopback(), server_context.get(),
        [](const Request&) -> R<Response> { return Response(); }));
    Network::SocketAddress address;
    check(server->get_local_address(address).valid());
    auto socket = must(Network::new_tcp_socket(address.family));
    check(socket->connect(address).valid());
    u64 end = timeout();
    while(get_ticks() < end && socket->get_status() == Network::TCPConnectionState::connecting)
    {
        check(server->poll(1).valid());
        sleep(1);
    }
    check(socket->get_status() == Network::TCPConnectionState::connected);
    auto tls_conn = must(TLSNetwork::new_connection(client_context.get(), socket.get(), {"service.test"}));
    while(get_ticks() < end && tls_conn->get_status() == TLS::ConnectionState::handshaking)
    {
        RV r = tls_conn->handshake();
        if(failed(r)) check(r.errcode() == E_NOT_READY);
        check(server->poll(1).valid());
        sleep(1);
    }
    check(tls_conn->get_status() == TLS::ConnectionState::connected);

    constexpr c8 partial[] = "GET / HTTP/1.1\r\n";
    usize sent = 0;
    while(get_ticks() < end && sent < sizeof(partial) - 1)
    {
        usize chunk = 0;
        RV r = tls_conn->send(partial + sent, sizeof(partial) - 1 - sent, &chunk);
        if(r.valid()) sent += chunk;
        else check(r.errcode() == E_NOT_READY);
        check(server->poll(1).valid());
        sleep(1);
    }
    check(sent == sizeof(partial) - 1);
    while(get_ticks() < end && tls_conn->get_status() != TLS::ConnectionState::closed)
    {
        RV r = tls_conn->shutdown();
        if(failed(r)) check(r.errcode() == E_NOT_READY);
        check(server->poll(1).valid());
        sleep(1);
    }
    check(tls_conn->get_status() == TLS::ConnectionState::closed);

    String response;
    bool got_close_notify = false;
    while(get_ticks() < end && !got_close_notify)
    {
        c8 buffer[256];
        usize received = 0;
        RV r = tls_conn->receive(buffer, sizeof(buffer), &received);
        if(r.valid())
        {
            if(!received) got_close_notify = true;
            else response.append(buffer, received);
        }
        else check(r.errcode() == E_NOT_READY);
        check(server->poll(1).valid());
        sleep(1);
    }
    tls_conn.reset();
    socket->close();
    server->close();
    check(got_close_notify);
    check(response.find("HTTP/1.1 400 ") == 0);
    return true;
}

static void uninitialized_module_test()
{
    lupanic_if_failed(init());
    lupanic_if_failed(add_modules({HTTP::module_http(), TLS::module_tls()}));
    lupanic_if_failed(init_modules());
    auto client_context = context(Role::client, false, "http/1.1");
    auto server_context = context(Role::server, false, "http/1.1");
    auto address = loopback();
    ClientEndpoint endpoint{"service.test", address};
    luexpect_true(HTTPS::new_client(endpoint, client_context.get()).errcode() == E_BAD_CALLING_TIME);
    luexpect_true(HTTPS::new_server(address, server_context.get(),
        HTTP::RequestHandler([](const Request&) -> R<Response> { return Response(); })).errcode() == E_BAD_CALLING_TIME);
    luexpect_true(HTTPS::new_server(address, server_context.get(),
        HTTPS::RequestHandler([](const Request&, const HTTPS::RequestContext&) -> R<Response> { return Response(); })).errcode() == E_BAD_CALLING_TIME);
    client_context.reset();
    server_context.reset();
    Luna::close();
}

namespace
{
    Module* const g_https_modules[] = { HTTPS::module_https() };

    Test::RunConfig make_https_run_config()
    {
        Test::RunConfig config;
        config.suite_name = "HTTPSTest";
        config.modules = { g_https_modules, sizeof(g_https_modules) / sizeof(g_https_modules[0]) };
        return config;
    }
}

LUNA_TEST(HTTPS, LoopbackIPv4MutualHTTP11) { luexpect_true(loopback_test(false, true, "service.test", "http/1.1")); }
LUNA_TEST(HTTPS, LoopbackIPv4ServerOnly) { luexpect_true(loopback_test(false, false, "127.0.0.1", nullptr)); }
LUNA_TEST(HTTPS, LoopbackIPv6MutualHTTP11) { luexpect_true(loopback_test(true, true, "::1", "http/1.1")); }
LUNA_TEST(HTTPS, LoopbackIPv6ServerOnly) { luexpect_true(loopback_test(true, false, "::1", nullptr)); }
LUNA_TEST(HTTPS, Identity) { luexpect_true(identity_test()); }
LUNA_TEST(HTTPS, Authentication) { luexpect_true(authentication_test()); }
LUNA_TEST(HTTPS, PartialRequestHalfClose) { luexpect_true(partial_request_half_close_test()); }
LUNA_TEST_EX(HTTPS, UninitializedModule, { nullptr, Test::RuntimePolicy::manual, false, false }) { uninitialized_module_test(); }

int main(int argc, const char** argv)
{
    if((argc == 2 && !strcmp(argv[1], "--server")) || (argc == 4 && !strcmp(argv[1], "--client")))
    {
        lupanic_if_failed(init());
        lupanic_if_failed(add_modules({HTTPS::module_https()}));
        lupanic_if_failed(init_modules());
        bool passed = argc == 2
            ? interop_server()
            : interop_client((u16)atoi(argv[2]), argv[3]);
        Luna::close();
        return passed ? 0 : 1;
    }
    return Test::run_tests(argc, argv, make_https_run_config());
}
