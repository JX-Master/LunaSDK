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
#include <Luna/Runtime/Time.hpp>
#include <Luna/TLSNetwork/TLSNetwork.hpp>
#include <Luna/Test/Main.hpp>
#include "../../Shared/TLSFixtures.hpp"

using namespace Luna;
using namespace Luna::Network;
using namespace Fixtures;

#define check(expr) luexpect_true(expr)

static SocketAddress loopback(AddressFamily family)
{
    SocketAddress address = {};
    address.family = family;
    if(family == AddressFamily::ipv4) address.ipv4.address = {127, 0, 0, 1};
    else address.ipv6.address.bytes[15] = 1;
    return address;
}

struct Endpoint
{
    Ref<ITCPSocket> socket;
    socket_poll_token_t token;
    Ref<TLS::IConnection> tls;

    void bind_tls(TLS::IContext* context, const c8* host)
    {
        auto refs = object_ref_count(socket.object());
        tls = must(TLSNetwork::new_connection(context, socket.get(), {host}));
        check(object_ref_count(socket.object()) == refs + 1);
        check(tls->get_status() == TLS::ConnectionState::handshaking);
        check(TLSNetwork::get_wait_events(tls.get()) == SocketEventFlag::none);
    }

    void close(ISocketPoller* poller)
    {
        tls.reset();
        if(token)
        {
            lupanic_if_failed(poller->remove(token));
            token = {};
        }
        socket->close();
    }
};

struct Loopback
{
    Ref<ISocketPoller> poller = must(new_socket_poller());
    Endpoint client, server;
    u64 deadline = get_ticks() + (u64)(10 * get_ticks_per_second());

    SocketPollEvent next_event()
    {
        SocketPollEvent event;
        while(get_ticks() < deadline)
        {
            auto result = poller->poll({&event, 1}, 100);
            if(result.errcode() == E_INTERRUPTED) continue;
            lupanic_if_failed(result);
            if(result.get()) return event;
        }
        check(false && "Timed out waiting for loopback readiness");
        return {};
    }

    Loopback(AddressFamily family, TLS::IContext* c, TLS::IContext* s, const c8* host = "service.test")
    {
        auto listener = must(new_tcp_socket(family));
        lupanic_if_failed(listener->bind(loopback(family)));
        SocketAddress address = {};
        lupanic_if_failed(listener->get_local_address(address));
        lupanic_if_failed(listener->listen(4));
        check(TLSNetwork::new_connection(s, listener.get(), {}).errcode() == E_NOT_CONNECTED);

        client.socket = must(new_tcp_socket(family));
        lupanic_if_failed(client.socket->connect(address));
        if(client.socket->get_status() == TCPConnectionState::connecting)
        {
            // The status check inside the adapter may observe completion on a fast loopback.
            auto pending = TLSNetwork::new_connection(c, client.socket.get(), {host});
            if(pending.valid()) check(client.socket->get_status() == TCPConnectionState::connected);
            else check(pending.errcode() == E_NOT_READY);
        }
        client.token = must(poller->add(client.socket.get(), SocketEventFlag::writable, &client));
        for(;;)
        {
            auto event = next_event();
            check(event.token == client.token);
            auto state = client.socket->get_status();
            if(state == TCPConnectionState::connected) break;
            check(state == TCPConnectionState::connecting);
        }
        // Keep the same registration throughout TCP setup, TLS handshake and data transfer.
        lupanic_if_failed(poller->modify(client.token, SocketEventFlag::none));
        auto listener_token = must(poller->add(listener.get(), SocketEventFlag::readable));
        check(next_event().token == listener_token);
        SocketAddress remote = {};
        server.socket = must(listener->accept(remote));
        lupanic_if_failed(poller->remove(listener_token));
        listener->close();
        server.token = must(poller->add(server.socket.get(), SocketEventFlag::readable, &server));

        check(TLSNetwork::new_connection(c, client.socket.get(), {}).errcode() == E_BAD_ARGUMENTS);
        client.bind_tls(c, host);
        server.bind_tls(s, nullptr);
        SocketPollEvent event;
        check(must(poller->poll({&event, 1}, 0)) == 0);
    }

    ~Loopback()
    {
        client.close(poller.get());
        server.close(poller.get());
    }

    // Start each operation once. Only the poller may resume a blocked endpoint.
    template <typename Operation>
    RV drive(Operation operation)
    {
        usize pending = 2;
        auto advance = [&](Endpoint& side) -> RV
        {
            RV result = operation(side);
            auto interests = TLSNetwork::get_wait_events(side.tls.get());
            if(result.errcode() == E_NOT_READY)
            {
                check(interests == SocketEventFlag::readable || interests == SocketEventFlag::writable);
            }
            else
            {
                check(interests == SocketEventFlag::none);
                if(failed(result)) return result;
                --pending;
            }
            return poller->modify(side.token, interests);
        };

        RV result = advance(client);
        if(failed(result)) return result;
        result = advance(server);
        if(failed(result)) return result;
        while(pending)
        {
            auto event = next_event();
            auto side = static_cast<Endpoint*>(event.user_data);
            check(side == &client || side == &server);
            check(event.token == side->token);
            auto wait = TLSNetwork::get_wait_events(side->tls.get());
            check(wait != SocketEventFlag::none);
            check(test_flags(event.events, wait) || test_flags(event.events, SocketEventFlag::hang_up) ||
                test_flags(event.events, SocketEventFlag::error));
            result = advance(*side);
            if(failed(result)) return result;
        }
        return ok;
    }

    RV handshake()
    {
        return drive([](Endpoint& side) { return side.tls->handshake(); });
    }

    void transfer(Endpoint& sender, const c8* text)
    {
        c8 data[128];
        usize size = strlen(text);
        check(size > 1 && size <= sizeof(data));
        lupanic_if_failed(drive([&](Endpoint& side) -> RV
        {
            usize count;
            if(&side == &sender)
            {
                RV result = side.tls->send(text, size, &count);
                if(succeeded(result)) check(count == size);
                return result;
            }
            RV result = side.tls->receive(data, 1, &count);
            if(failed(result)) return result;
            check(count == 1 && side.tls->get_available_bytes() == size - 1);
            // Decrypted plaintext needs no additional socket event.
            lupanic_if_failed(side.tls->receive(data + 1, size - 1, &count));
            check(count == size - 1 && !memcmp(data, text, size));
            return ok;
        }));
    }

    void backpressure()
    {
        // Withhold reads until TCP blocks the sender. Keep the blocked record stable across retries.
        u8 data[32768], buffer[8192];
        for(usize i = 0; i < sizeof(data); ++i) data[i] = (u8)(i ^ (i >> 8));
        usize sent = 0, received = 0, target = 0;
        lupanic_if_failed(drive([&](Endpoint& side) -> RV
        {
            usize count;
            if(&side == &client)
            {
                while(!target || sent < target)
                {
                    check(sent < 64 * 1024 * 1024);
                    usize offset = sent % sizeof(data);
                    usize size = sizeof(data) - offset;
                    RV result = side.tls->send(data + offset, size, &count);
                    if(result.errcode() == E_NOT_READY)
                    {
                        check(!count && TLSNetwork::get_wait_events(side.tls.get()) == SocketEventFlag::writable);
                        target = sent + size;
                        return result;
                    }
                    if(failed(result)) return result;
                    check(count && count <= size);
                    sent += count;
                }
            }
            else
            {
                while(received < target)
                {
                    usize offset = received % sizeof(data);
                    usize size = sizeof(data) - offset;
                    if(size > sizeof(buffer)) size = sizeof(buffer);
                    RV result = side.tls->receive(buffer, size, &count);
                    if(failed(result)) return result;
                    check(count && count <= size && !memcmp(buffer, data + offset, count));
                    received += count;
                }
            }
            return ok;
        }));
        check(target && sent == target && received == target);
        printf("Resumed a blocked TLS write and verified %zu bytes.\n", received);
    }

    void shutdown()
    {
        lupanic_if_failed(drive([&](Endpoint& side) -> RV
        {
            if(&side == &server && side.tls->get_status() == TLS::ConnectionState::connected)
            {
                u8 byte;
                usize count;
                RV result = side.tls->receive(&byte, 1, &count);
                if(failed(result)) return result;
                check(!count && side.tls->get_status() == TLS::ConnectionState::closing);
            }
            return side.tls->shutdown();
        }));
        for(auto side : {&client, &server})
        {
            check(side->tls->get_status() == TLS::ConnectionState::closed);
            auto refs = object_ref_count(side->socket.object());
            side->tls.reset();
            check(object_ref_count(side->socket.object()) == refs - 1);
            check(side->socket->get_status() == TCPConnectionState::connected);
        }
    }
};

static void test_session(AddressFamily family, TLS::Version version, bool mutual)
{
    auto c = make_context(TLS::Role::client, mutual, version);
    auto s = make_context(TLS::Role::server, mutual, version);
    const c8* ip = family == AddressFamily::ipv4 ? "127.0.0.1" : "::1";
    Loopback pair(family, c.get(), s.get(), mutual ? ip : "service.test");
    lupanic_if_failed(pair.handshake());
    check(pair.client.tls->get_version() == version && pair.server.tls->get_version() == version);
    const c8* protocol = pair.client.tls->get_alpn_protocol();
    check(protocol && !strcmp(protocol, "test/1"));
    check(pair.server.tls->get_peer_certificate().valid() == mutual);
    pair.transfer(pair.client, "request");
    pair.transfer(pair.server, "response");
    if(mutual) pair.backpressure();
    pair.shutdown();
    printf("%s TLS %s %s passed.\n", family == AddressFamily::ipv4 ? "IPv4" : "IPv6",
        version == TLS::Version::tls_1_2 ? "1.2" : "1.3", mutual ? "mutual authentication" : "server authentication");
}

static void test_failures()
{
    auto c = make_context(TLS::Role::client, false, TLS::Version::unknown);
    auto s = make_context(TLS::Role::server, false, TLS::Version::unknown);
    auto socket = must(new_tcp_socket(AddressFamily::ipv4));
    check(TLSNetwork::get_wait_events(nullptr) == SocketEventFlag::none);
    check(TLSNetwork::new_connection(c.get(), nullptr, {}).errcode() == E_BAD_ARGUMENTS);
    check(TLSNetwork::new_connection(nullptr, socket.get(), {}).errcode() == E_BAD_ARGUMENTS);
    check(TLSNetwork::new_connection(c.get(), socket.get(), {}).errcode() == E_NOT_CONNECTED);
    check(failed(socket->connect(loopback(AddressFamily::ipv6))));
    check(socket->get_status() == TCPConnectionState::error);
    check(TLSNetwork::new_connection(c.get(), socket.get(), {}).errcode() == socket->get_error());
    socket->close();
    check(TLSNetwork::new_connection(c.get(), socket.get(), {}).errcode() == E_NOT_CONNECTED);

    {
        Loopback pair(AddressFamily::ipv4, c.get(), s.get(), "wrong.test");
        check(pair.handshake().errcode() == TLS::E_CERTIFICATE_VERIFY_FAILED);
        check(pair.client.tls->get_error() == TLS::E_CERTIFICATE_VERIFY_FAILED);
        check(pair.client.socket->get_error() == ResultCode(0));
    }
    {
        auto device = make_context(TLS::Role::client, true, TLS::Version::unknown);
        auto strict = make_context(TLS::Role::server, true, TLS::Version::unknown, SERVER_CERT, true);
        Loopback pair(AddressFamily::ipv6, device.get(), strict.get());
        check(pair.handshake().errcode() == TLS::E_CERTIFICATE_VERIFY_FAILED);
        check(pair.server.tls->get_error() == TLS::E_CERTIFICATE_VERIFY_FAILED);
    }
    {
        // Cancel a waiting handshake without advancing it or implicitly closing TCP.
        Loopback pair(AddressFamily::ipv4, c.get(), s.get());
        check(pair.server.tls->handshake().errcode() == E_NOT_READY);
        check(TLSNetwork::get_wait_events(pair.server.tls.get()) == SocketEventFlag::readable);
        pair.server.tls.reset();
        check(pair.server.socket->get_status() == TCPConnectionState::connected);
    }
    {
        Loopback pair(AddressFamily::ipv4, c.get(), s.get());
        lupanic_if_failed(pair.handshake());
        pair.client.close(pair.poller.get());
        lupanic_if_failed(pair.poller->modify(pair.server.token, SocketEventFlag::readable));
        check(pair.next_event().token == pair.server.token);
        u8 byte;
        usize count;
        check(pair.server.tls->receive(&byte, 1, &count).errcode() == TLS::E_TRUNCATED);
        check(pair.server.socket->get_status() == TCPConnectionState::peer_closed);
        check(TLSNetwork::new_connection(s.get(), pair.server.socket.get(), {}).errcode() == E_NOT_CONNECTED);
    }
    {
        // A strong reference cannot protect against an explicit local socket close.
        Loopback pair(AddressFamily::ipv4, c.get(), s.get());
        lupanic_if_failed(pair.poller->remove(pair.client.token));
        pair.client.token = {};
        pair.client.socket->close();
        check(pair.client.tls->handshake().errcode() == E_IO_ERROR);
        check(pair.client.tls->get_error() == E_IO_ERROR);
    }
}

namespace
{
    Module* const g_tls_net_modules[] = { TLSNetwork::module_tls_network() };

    Test::RunConfig make_tls_net_run_config()
    {
        Test::RunConfig config;
        config.suite_name = "TLSNetworkTest";
        config.modules = { g_tls_net_modules, sizeof(g_tls_net_modules) / sizeof(g_tls_net_modules[0]) };
        return config;
    }
}

LUNA_TEST(TLSNetwork, DependenciesInitialized)
{
    luexpect_true(is_module_initialized(TLS::module_tls()) && is_module_initialized(module_network()));
}
LUNA_TEST(TLSNetwork, IPv4TLS12) { test_session(AddressFamily::ipv4, TLS::Version::tls_1_2, false); }
LUNA_TEST(TLSNetwork, IPv4TLS13) { test_session(AddressFamily::ipv4, TLS::Version::tls_1_3, true); }
LUNA_TEST(TLSNetwork, IPv6TLS12) { test_session(AddressFamily::ipv6, TLS::Version::tls_1_2, true); }
LUNA_TEST(TLSNetwork, IPv6TLS13) { test_session(AddressFamily::ipv6, TLS::Version::tls_1_3, false); }
LUNA_TEST(TLSNetwork, Failures) { test_failures(); }

LUNA_TEST_MAIN_WITH_CONFIG(make_tls_net_run_config())
