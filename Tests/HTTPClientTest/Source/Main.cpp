/*!
* This file is a portion of LunaSDK.
* For conditions of distribution and use, see the disclaimer
* and license in LICENSE.txt
*
* @file Main.cpp
* @author JXMaster
* @date 2026/12/22
*/
#include "../../Shared/HTTPChecks.hpp"
#include "TestTransport.hpp"
#include "HTTPClientTest.meta.generated.hpp"

using namespace HTTPChecks;

static bool client_test()
{
    Echo echo;
    auto server = new_server(loopback(), [&](const Request& request) { return echo(request); });
    check(server.valid());
    ClientEndpoint endpoint;
    endpoint.hostname = "service.test";
    check(server.get()->get_local_address(endpoint.address).valid());
    for(const c8* bad : {"", "a:80", "http://host", "[::1]", "x\r\ny", "1:2:3", "127.0.0.256"})
        check(new_client({bad, endpoint.address}).errcode() == E_BAD_ARGUMENTS);
    auto owner = new_client(endpoint, policy());
    check(owner.valid());
    auto client = owner.get();
    check(client->poll({}).errcode() == E_BAD_ARGUMENTS);
    for(const c8* bad : {"Host", "Content-Length", "transfer-Encoding", "connection", "in valid"})
    {
        ClientRequest request;
        request.headers.push_back({Name(bad), "value"});
        check(client->submit(move(request)).errcode() == E_BAD_ARGUMENTS);
    }
    for(const c8* bad : {"", "x", "/bad\n", "/#frag", "/xx%zz"})
    {
        ClientRequest request;
        request.target = bad;
        check(client->submit(move(request)).errcode() == E_BAD_ARGUMENTS);
    }
    check(exchange_test(client.get(), server.get().get(), echo));
    c8 host[64];
    snprintf(host, sizeof(host), "service.test:%u", (u32)endpoint.address.ipv4.port);
    check(echo.host.compare(host) == 0);

    ClientEvent event;
    check(client->submit(payload(33)).valid());
    check(wait_event(client.get(), server.get().get(), event));
    check(event.type == ClientEventType::error && event.exchange->get_error() == E_DATA_TOO_BIG);
    RequestOptions immediate;
    immediate.timeout_ms = 0;
    auto queued = client->submit({});
    check(queued.valid() && queued.get()->cancel().valid());
    check(queued.get()->cancel().errcode() == E_BAD_CALLING_TIME);
    check(queued.get()->take_response().errcode() == E_BAD_CALLING_TIME);
    auto expired = client->submit({}, immediate);
    check(expired.valid());
    for(int i = 0; i < 2; ++i)
    {
        auto n = client->poll({&event, 1}, U32_MAX);
        check(n.valid() && n.get() == 1);
        if(i == 0) check(event.type == ClientEventType::cancelled);
        else check(event.type == ClientEventType::error && event.exchange->get_error() == E_TIMEOUT);
    }

    auto live = client->submit({});
    check(live.valid() && client->poll({&event, 1}).valid());
    check(live.get()->cancel().valid());
    check(wait_event(client.get(), nullptr, event) && event.type == ClientEventType::cancelled);
    auto wake = new_thread([](void* data) { sleep(10); static_cast<IClient*>(data)->wake(); },
        client.get(), "HTTPClientWake");
    check(wake.valid());
    u64 end = timeout(1);
    auto n = client->poll({&event, 1}, 2000);
    wake.get()->wait();
    check(n.valid() && n.get() == 0 && get_ticks() < end);
    auto unfinished = client->submit({});
    check(unfinished.valid());
    client->close();
    client->close();
    check(client->is_closed() && unfinished.get()->get_status() == ExchangeState::cancelled);
    check(client->submit({}).errcode() == E_BAD_CALLING_TIME);
    check(client->poll({&event, 1}).errcode() == E_BAD_CALLING_TIME);
    return true;
}

static bool concurrency_test()
{
    Echo echo;
    auto server = new_server(loopback(), [&](const Request& request) { return echo(request); });
    check(server.valid());
    ClientEndpoint endpoint;
    endpoint.hostname = "127.0.0.1";
    check(server.get()->get_local_address(endpoint.address).valid());
    ClientOptions options;
    options.streaming_buffer_size = 3;
    auto client = new_client(endpoint, options);
    check(client.valid());
    RequestOptions stream;
    stream.receive_mode = ReceiveMode::streaming;
    stream.receive_idle_timeout_ms = 100;
    auto paused = client.get()->submit(payload(64), stream);
    check(paused.valid());
    ClientEvent event;
    check(wait_event(client.get().get(), server.get().get(), event) && event.type == ClientEventType::headers_received);
    check(wait_event(client.get().get(), server.get().get(), event) && event.type == ClientEventType::body_available);
    sleep(125);
    check(client.get()->submit({}).valid());
    check(wait_event(client.get().get(), server.get().get(), event) && event.type == ClientEventType::completed);
    check(paused.get()->get_status() == ExchangeState::receiving_body && paused.get()->get_available_bytes() == 3);
    check(paused.get()->cancel().valid());
    check(wait_event(client.get().get(), nullptr, event) && event.type == ClientEventType::cancelled);
    stream.timeout_ms = 100;
    auto slow = client.get()->submit(payload(64), stream);
    check(slow.valid());
    check(wait_event(client.get().get(), server.get().get(), event) && event.type == ClientEventType::headers_received);
    check(wait_event(client.get().get(), server.get().get(), event) && event.type == ClientEventType::body_available);
    check(wait_event(client.get().get(), server.get().get(), event) && event.type == ClientEventType::error);
    check(slow.get()->get_error() == E_TIMEOUT);
    return true;
}

// A byte-at-a-time TCP peer exercises every split in status lines, chunk framing and trailers.
static bool wire(const c8* reply, ResultCode expected, const c8* body = "", bool trailers = false, u64 limit = 64)
{
    auto listener = Network::new_tcp_socket(Network::AddressFamily::ipv4);
    check(listener.valid());
    check(listener.get()->bind(loopback()).valid() && listener.get()->listen(4).valid());
    ClientEndpoint endpoint;
    endpoint.hostname = "localhost";
    check(listener.get()->get_local_address(endpoint.address).valid());
    auto options = policy();
    options.streaming_buffer_size = 3;
    auto client = new_client(endpoint, options);
    check(client.valid());
    RequestOptions stream;
    stream.receive_mode = ReceiveMode::streaming;
    stream.max_body_size = limit;
    stream.receive_idle_timeout_ms = 500;
    auto x = client.get()->submit({}, stream);
    check(x.valid());
    Ref<Network::ITCPSocket> peer;
    String received;
    String request;
    u64 end = timeout();
    bool head = false;
    bool closed = false;
    while(get_ticks() < end)
    {
        ClientEvent event;
        auto n = client.get()->poll({&event, 1}, 0);
        check(n.valid());
        if(n.get())
        {
            if(event.type == ClientEventType::error)
            {
                check(failed(expected) && x.get()->get_error() == expected);
                check(x.get()->take_response().errcode() == expected);
                return true;
            }
            if(event.type == ClientEventType::headers_received)
            {
                check(!head && x.get()->get_response_head()->status_code >= 200);
                head = true;
            }
            if(event.type == ClientEventType::body_available)
            {
                check(head && x.get()->get_available_bytes() <= 3);
                c8 data[4];
                usize bytes;
                check(x.get()->receive(data, sizeof(data), &bytes).valid() && bytes);
                received.append(data, bytes);
            }
            if(event.type == ClientEventType::completed)
            {
                check(head && succeeded(expected) && !received.compare(body));
                auto result = x.get()->take_response();
                check(result.valid() && result.get().trailers.size() == (trailers ? 1 : 0));
                if(trailers) check(!result.get().trailers[0].value.compare("ok"));
                return true;
            }
        }
        if(!peer)
        {
            Network::SocketAddress address;
            auto accepted = listener.get()->accept(address);
            if(accepted.valid()) peer = accepted.get();
            else check(accepted.errcode() == E_NOT_READY);
        }
        if(!peer || closed) continue;
        if(request.find("\r\n\r\n") == String::npos)
        {
            c8 buffer[512];
            usize size;
            RV r = peer->receive(buffer, sizeof(buffer), &size);
            if(r.valid()) request.append(buffer, size);
            else check(r.errcode() == E_NOT_READY);
        }
        else if(!reply) sleep(1);
        else if(!*reply)
        {
            peer->close();
            closed = true;
        }
        else
        {
            usize sent;
            RV result = peer->send(reply, 1, &sent);
            if(result.valid()) reply += sent;
            else if(result.errcode() != E_NOT_READY) closed = true;
        }
    }
    check(false);
}

static bool protocol_test()
{
    check(wire("HTTP/1.1 100 Continue\r\n\r\nHTTP/1.1 103 Early Hints\r\n\r\n"
        "HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n"
        "A;part=\"test\"\r\n0123456789\r\n0\r\nX-End: ok\r\n\r\n", {}, "0123456789", true));
    check(wire("HTTP/1.1 200\r\nContent-Length: 2\r\n\r\nok", {}, "ok"));
    check(wire("HTTP/1.1 200 \r\nContent-Length: 2\r\n\r\nok", {}, "ok"));
    check(wire("HTTP/1.1 200X\r\nContent-Length: 0\r\n\r\n", E_BAD_DATA));
    String too_many_1xx;
    for(usize i = 0; i < 9; ++i) too_many_1xx.append("HTTP/1.1 103 Early Hints\r\n\r\n");
    too_many_1xx.append("HTTP/1.1 200 OK\r\nContent-Length: 2\r\n\r\nok");
    check(wire(too_many_1xx.c_str(), E_DATA_TOO_BIG));
    check(wire("HTTP/1.0 200 OK\r\n\r\nabcdef", {}, "abcdef"));
    check(wire("HTTP/1.1 204 No Content\r\n\r\n", {}));
    check(wire("HTTP/1.1 304 Same\r\nContent-Length: 999\r\n\r\n", {}));
    check(wire("HTTP/1.1 500 Error\r\nContent-Length: 3, 3\r\n\r\n123", {}, "123"));
    check(wire("HTTP/1.1 101 Switching Protocols\r\n\r\n", E_NOT_SUPPORTED));
    check(wire("HTTP/1.1 200 OK\r\nContent-Length: 9\r\n\r\n1", E_BAD_DATA));
    check(wire("HTTP/1.1 200 OK\r\nContent-Length: 1, 2\r\n\r\n", E_BAD_DATA));
    check(wire("HTTP/1.1 200 OK\r\nContent-Length: 18446744073709551616\r\n\r\n", E_BAD_DATA));
    check(wire("HTTP/1.1 200 OK\r\nContent-Length: 2\r\nTransfer-Encoding: chunked\r\n\r\n", E_BAD_DATA));
    check(wire("HTTP/1.1 200 OK\r\nTransfer-Encoding: gzip\r\n\r\n", E_BAD_DATA));
    check(wire("HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n1\r\na\r\n0\r\nHost: x\r\n\r\n", E_BAD_DATA));
    check(wire("HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n2\r\nxy\r\n0\r\n", E_BAD_DATA));
    check(wire("HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n2\r\nxy\r\n2\r\n", E_DATA_TOO_BIG, "", false, 3));
    check(wire(nullptr, E_TIMEOUT));
    return true;
}

static bool transport_test(bool early_reply)
{
    auto listener = Network::new_tcp_socket(Network::AddressFamily::ipv4);
    check(listener.valid());
    check(listener.get()->bind(loopback()).valid() && listener.get()->listen(4).valid());
    ClientEndpoint endpoint;
    endpoint.hostname = "service.test";
    check(listener.get()->get_local_address(endpoint.address).valid());
    auto adapter = new_object<TestTransport>();
    auto client = early_reply ? new_client(endpoint) :
        new_client_with_transport(endpoint, {}, endpoint.address.ipv4.port,
            [&](Network::ITCPSocket*) -> R<Ref<ITransport>> { return Ref<ITransport>(adapter); });
    check(client.valid());
    auto exchange = client.get()->submit(payload(early_reply ? 8 * 1024 * 1024 : 23));
    check(exchange.valid());
    ClientEvent event;
    Ref<Network::ITCPSocket> peer;
    u64 end = timeout();
    while(get_ticks() < end && (!peer || exchange.get()->get_status() != ExchangeState::sending))
    {
        auto n = client.get()->poll({&event, 1}, 1);
        check(n.valid() && !n.get());
        if(!peer)
        {
            Network::SocketAddress remote;
            auto result = listener.get()->accept(remote);
            if(result.valid()) peer = result.get();
            else check(result.errcode() == E_NOT_READY);
        }
    }
    check(peer && exchange.get()->get_status() == ExchangeState::sending);
    if(!early_reply)
    {
        check(client.get()->poll({&event, 1}, 5).valid());
        check(adapter->writes == 1 && adapter->pending);
    }
    const c8* response = early_reply ?
        "HTTP/1.1 413 Content Too Large\r\nContent-Length: 0\r\nConnection: close\r\n\r\n" : "x";
    usize sent;
    check(peer->send(response, strlen(response), &sent).valid() && sent == strlen(response));
    check(wait_event(client.get().get(), nullptr, event));
    check(event.type == ClientEventType::completed);
    auto result = event.exchange->take_response();
    check(result.valid() && result.get().head.status_code == (early_reply ? 413 : 200));
    if(!early_reply)
    {
        check(adapter->handshakes == 2 && adapter->writes > 4 && adapter->reads == 2);
        check(adapter->sent.find("host: service.test\r\n") != String::npos);
        check(adapter->sent.size() > 23 && !memcmp(adapter->sent.data() + adapter->sent.size() - 23,
            payload(23).body.data(), 23));
        check(client.get()->poll({&event, 1}, 10).valid() && adapter->shutdowns == 2);
    }
    return true;
}

static bool close_delimited_drain_timeout_test()
{
    auto listener = Network::new_tcp_socket(Network::AddressFamily::ipv4);
    check(listener.valid());
    check(listener.get()->bind(loopback()).valid() && listener.get()->listen(4).valid());
    ClientEndpoint endpoint;
    endpoint.hostname = "localhost";
    check(listener.get()->get_local_address(endpoint.address).valid());
    ClientOptions options;
    options.streaming_buffer_size = 64;
    auto client = new_client(endpoint, options);
    check(client.valid());
    RequestOptions stream;
    stream.receive_mode = ReceiveMode::streaming;
    stream.receive_idle_timeout_ms = 50;
    stream.timeout_ms = 5000;
    auto x = client.get()->submit({}, stream);
    check(x.valid());

    Ref<Network::ITCPSocket> peer;
    String request;
    bool sent_reply = false;
    bool got_head = false;
    bool got_body = false;
    u64 end = timeout();
    while(get_ticks() < end && !(got_head && got_body && sent_reply))
    {
        ClientEvent event;
        auto n = client.get()->poll({&event, 1}, 0);
        check(n.valid());
        if(n.get())
        {
            if(event.type == ClientEventType::headers_received) got_head = true;
            else if(event.type == ClientEventType::body_available) got_body = true;
            else check(false);
        }
        if(!peer)
        {
            Network::SocketAddress address;
            auto accepted = listener.get()->accept(address);
            if(accepted.valid()) peer = accepted.get();
            else check(accepted.errcode() == E_NOT_READY);
        }
        if(peer && !sent_reply)
        {
            c8 buffer[512];
            usize size;
            RV r = peer->receive(buffer, sizeof(buffer), &size);
            if(r.valid()) request.append(buffer, size);
            else check(r.errcode() == E_NOT_READY);
            if(request.find("\r\n\r\n") != String::npos)
            {
                const c8 reply[] = "HTTP/1.0 200 OK\r\n\r\nhello";
                usize sent = 0;
                check(peer->send(reply, sizeof(reply) - 1, &sent).valid() && sent == sizeof(reply) - 1);
                peer->close();
                sent_reply = true;
            }
        }
    }
    check(got_head && got_body && sent_reply);
    // Allow the client to observe TCP FIN while "hello" remains undrained in the ring.
    u64 read_fin_end = get_ticks() + (u64)(get_ticks_per_second() * 0.02);
    while(get_ticks() < read_fin_end)
    {
        ClientEvent event;
        auto n = client.get()->poll({&event, 1}, 1);
        check(n.valid() && !n.get());
    }
    // Exceed receive_idle_timeout_ms before draining; the exchange must not time out.
    sleep(80);
    ClientEvent event;
    auto n = client.get()->poll({&event, 1}, 0);
    check(n.valid() && !n.get());
    check(x.get()->get_status() != ExchangeState::error);

    c8 data[16] = {};
    usize received = 0;
    check(x.get()->receive(data, sizeof(data), &received).valid() && received == 5 && !memcmp(data, "hello", 5));
    check(x.get()->receive(data, sizeof(data), &received).valid() && received == 0);
    check(wait_event(client.get().get(), nullptr, event) && event.type == ClientEventType::completed);
    check(x.get()->take_response().valid());
    return true;
}

static bool request_content_length_header_test()
{
    struct Observed
    {
        String method;
        bool has_content_length = false;
        String content_length;
    };
    Vector<Observed> observed;
    auto server = new_server(loopback(), [&](const Request& request) -> R<Response>
    {
        Observed entry;
        entry.method = request.method.c_str();
        for(const auto& header : request.headers)
        {
            if(header.name == Name("content-length"))
            {
                entry.has_content_length = true;
                entry.content_length = header.value;
            }
        }
        observed.push_back(move(entry));
        return Response();
    });
    check(server.valid());
    ClientEndpoint endpoint;
    endpoint.hostname = "127.0.0.1";
    check(server.get()->get_local_address(endpoint.address).valid());
    auto client = new_client(endpoint);
    check(client.valid());

    struct Case
    {
        const c8* method;
        const c8* body;
        bool expect_header;
        const c8* expect_value;
    };
    const Case cases[] = {
        {"GET", "", false, ""},
        {"HEAD", "", false, ""},
        {"DELETE", "", false, ""},
        {"POST", "", true, "0"},
        {"POST", "abc", true, "3"},
    };
    for(const auto& tc : cases)
    {
        ClientRequest request;
        request.method = Name(tc.method);
        usize len = strlen(tc.body);
        if(len) request.body = Blob(tc.body, len);
        check(client.get()->submit(move(request)).valid());
        ClientEvent event;
        check(wait_event(client.get().get(), server.get().get(), event) && event.type == ClientEventType::completed);
    }
    check(observed.size() == 5);
    for(usize i = 0; i < 5; ++i)
    {
        check(!observed[i].method.compare(cases[i].method));
        check(observed[i].has_content_length == cases[i].expect_header);
        if(cases[i].expect_header) check(!observed[i].content_length.compare(cases[i].expect_value));
    }
    return true;
}

namespace
{
    Module* const g_http_client_modules[] = { module_http() };

    void register_http_client_types()
    {
        Meta::register_HTTPClientTest_types();
    }

    Test::RunConfig make_http_client_run_config()
    {
        Test::RunConfig config;
        config.suite_name = "HTTPClientTest";
        config.modules = { g_http_client_modules, sizeof(g_http_client_modules) / sizeof(g_http_client_modules[0]) };
        config.after_runtime_init = &register_http_client_types;
        return config;
    }
}

LUNA_TEST(HTTPClient, Client) { luexpect_true(client_test()); }
LUNA_TEST(HTTPClient, Concurrency) { luexpect_true(concurrency_test()); }
LUNA_TEST(HTTPClient, Protocol) { luexpect_true(protocol_test()); }
LUNA_TEST(HTTPClient, TransportTLS12) { luexpect_true(transport_test(true)); }
LUNA_TEST(HTTPClient, TransportPlain) { luexpect_true(transport_test(false)); }
LUNA_TEST(HTTPClient, CloseDelimitedDrainTimeout) { luexpect_true(close_delimited_drain_timeout_test()); }
LUNA_TEST(HTTPClient, RequestContentLengthHeader) { luexpect_true(request_content_length_header_test()); }

int main(int argc, const char* argv[])
{
    return Test::run_tests(argc, argv, make_http_client_run_config());
}
