"""Run with python Tests/HTTPSTest/Interop.py <path-to-built-HTTPSTest>.

Exercise both HTTPS roles against Python's OpenSSL-backed TLS sockets on loopback.
"""
from contextlib import contextmanager
from pathlib import Path
import http.client
import re
import socket
import ssl
import subprocess
import sys
import tempfile
import threading


@contextmanager
def peer(executable, *args):
    with subprocess.Popen([executable, *args], stdout=subprocess.PIPE) as process:
        watchdog = threading.Timer(15, process.kill)
        watchdog.start()
        try:
            yield process
            if process.wait(timeout=5):
                raise RuntimeError(f"HTTPSTest failed for {args}")
        finally:
            watchdog.cancel()
            if process.poll() is None:
                process.kill()


def context(fixtures, server):
    role = "SERVER" if server else "CLIENT"
    ctx = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER if server else ssl.PROTOCOL_TLS_CLIENT)
    ctx.verify_mode = ssl.CERT_REQUIRED
    ctx.load_verify_locations(cadata=fixtures["ROOT_CA"])
    with tempfile.TemporaryDirectory(prefix="luna-https-") as directory:
        pem = Path(directory) / "identity.pem"
        pem.write_text(fixtures[role + "_CERT"] + fixtures[role + "_KEY"], encoding="ascii")
        ctx.load_cert_chain(pem, password="test-only")
    ctx.set_alpn_protocols(["http/1.1"])
    return ctx


def check_server(executable, fixtures):
    ctx = context(fixtures, False)
    with peer(executable, "--server") as process:
        port = int(process.stdout.readline())
        with socket.create_connection(("127.0.0.1", port), timeout=5) as raw:
            with ctx.wrap_socket(raw, server_hostname="service.test", suppress_ragged_eofs=False) as stream:
                assert stream.selected_alpn_protocol() == "http/1.1"
                stream.sendall(b"POST / HTTP/1.1\r\nHost: service.test\r\n"
                               b"Transfer-Encoding: chunked\r\nExpect: 100-continue\r\n\r\n")
                line = b""
                while not line.endswith(b"\r\n\r\n"):
                    byte = stream.recv(1)
                    assert byte
                    line += byte
                assert line == b"HTTP/1.1 100 Continue\r\n\r\n"
                stream.sendall(b"4\r\nping\r\n0\r\nX-End: ok\r\n\r\n")
                response = http.client.HTTPResponse(stream)
                response.begin()
                assert response.status == 200 and response.read() == b"pong"
                assert stream.recv(1) == b""  # Verified close_notify.
    print("HTTPS server passed with an independent mTLS client.")


def check_client(executable, fixtures, version, scenario):
    ctx = context(fixtures, True)
    ctx.minimum_version = ctx.maximum_version = version
    names = []
    ctx.sni_callback = lambda stream, name, context: names.append(name)
    with socket.socket() as listener:
        listener.bind(("127.0.0.1", 0))
        listener.settimeout(5)
        listener.listen()
        port = listener.getsockname()[1]
        with peer(executable, "--client", str(port), scenario):
            raw, _ = listener.accept()
            raw.settimeout(5)
            with raw, ctx.wrap_socket(raw, server_side=True) as stream:
                assert names == ["service.test"] and stream.selected_alpn_protocol() == "http/1.1"
                assert stream.getpeercert(binary_form=True) == ssl.PEM_cert_to_DER_cert(fixtures["CLIENT_CERT"])
                with stream.makefile("rb") as request:
                    assert request.readline() == b"POST / HTTP/1.1\r\n"
                    fields = http.client.parse_headers(request)
                    assert fields["Host"] == f"service.test:{port}" and fields["Content-Length"] == "4"
                    assert request.read(4) == b"ping"
                body = b"independent HTTPS peer"
                head = b"HTTP/1.1 200 OK\r\nConnection: close\r\n"
                if scenario == "chunked":
                    stream.sendall(b"HTTP/1.1 103 Early Hints\r\n\r\n" + head +
                                   b"Transfer-Encoding: chunked\r\n\r\n%x\r\n" % len(body) +
                                   body + b"\r\n0\r\nX-End: ok\r\n\r\n")
                elif scenario in ("short", "fixed"):
                    size = len(body) + (scenario == "short")
                    stream.sendall(head + b"Content-Length: %d\r\n\r\n" % size + body)
                else:
                    stream.sendall(head + b"\r\n" + body)
                if scenario in ("clean", "short"):
                    try:
                        stream.unwrap().close()
                    except (ssl.SSLEOFError, ConnectionResetError):
                        if scenario != "short":
                            raise
                # Leaving the context without unwrap deliberately sends bare TCP EOF.
    print(f"HTTPS client passed with {version.name} and {scenario} framing.")


def main(executable):
    source = Path(__file__).resolve().parents[1] / "Shared" / "TLSFixtures.hpp"
    fixtures = dict(re.findall(r'constexpr char (\w+)\[\] = R"pem\((.*?)\)pem";',
                               source.read_text(encoding="utf-8"), re.DOTALL))
    check_server(executable, fixtures)
    for version in (ssl.TLSVersion.TLSv1_2, ssl.TLSVersion.TLSv1_3):
        for scenario in ("chunked", "fixed", "short", "clean", "truncated"):
            check_client(executable, fixtures, version, scenario)


if __name__ == "__main__":
    main(sys.argv[1])
