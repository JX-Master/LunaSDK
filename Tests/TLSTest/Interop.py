"""Run with python Tests/TLSTest/Interop.py <path-to-built-TLSTest>.

Use OpenSSL through Python's standard library as an independent mTLS peer.
The child process exchanges TLS records through its standard streams.
"""
from pathlib import Path
import re
import ssl
import subprocess
import sys
import tempfile
import threading


def run_peer(executable, context, host, version, expected_cert):
    server_side = context.protocol == ssl.PROTOCOL_TLS_SERVER
    names = []
    if server_side:
        context.sni_callback = lambda connection, name, ctx: names.append(name)
        args = [executable, "--interop-client", host]
    else:
        args = [executable, "--interop-server"]
    incoming, outgoing = ssl.MemoryBIO(), ssl.MemoryBIO()
    peer = context.wrap_bio(incoming, outgoing, server_side=server_side,
                            server_hostname=None if server_side else host)
    with subprocess.Popen(args, stdin=subprocess.PIPE, stdout=subprocess.PIPE) as child:
        def flush():
            if outgoing.pending:
                child.stdin.write(outgoing.read())
                child.stdin.flush()

        def drive(operation):
            while True:
                try:
                    value = operation()
                except ssl.SSLWantReadError:
                    flush()
                    record = child.stdout.read1(16384)
                    if not record:
                        raise RuntimeError("TLS peer disconnected unexpectedly")
                    incoming.write(record)
                else:
                    flush()
                    return value

        watchdog = threading.Timer(15, child.kill)
        watchdog.start()
        try:
            drive(peer.do_handshake)
            assert peer.version() == version
            if server_side:
                assert names == [host if host == "service.test" else None]
            assert peer.selected_alpn_protocol() == "test/1"
            assert peer.getpeercert(binary_form=True) == expected_cert
            request = drive(lambda: peer.read(4))
            assert request == b"ping"
            sent = drive(lambda: peer.write(b"pong"))
            assert sent == 4
            close = drive(lambda: peer.read(1))
            assert close == b""  # TLS close_notify
            if child.wait(timeout=5):
                raise RuntimeError("TLSTest failed")
        finally:
            watchdog.cancel()
            if child.poll() is None:
                child.kill()
    role = "server" if server_side else "client"
    print(f"OpenSSL {role} mTLS passed for {host} with {version}.")


def main(executable):
    source = Path(__file__).resolve().parents[1] / "Shared" / "TLSFixtures.hpp"
    fixtures = dict(re.findall(r'constexpr char (\w+)\[\] = R"pem\((.*?)\)pem";',
                               source.read_text(encoding="utf-8"), re.DOTALL))
    for protocol, local, remote in ((ssl.PROTOCOL_TLS_SERVER, "SERVER", "CLIENT"),
                                    (ssl.PROTOCOL_TLS_CLIENT, "CLIENT", "SERVER")):
        context = ssl.SSLContext(protocol)
        context.verify_mode = ssl.CERT_REQUIRED
        context.load_verify_locations(cadata=fixtures["ROOT_CA"])
        expected = ssl.PEM_cert_to_DER_cert(fixtures[remote + "_CERT"])
        with tempfile.TemporaryDirectory(prefix="luna-tls-") as temp:
            identity = Path(temp) / "identity.pem"
            identity.write_text(fixtures[local + "_CERT"] + fixtures[local + "_KEY"], encoding="ascii")
            context.load_cert_chain(identity, password="test-only")
        context.set_alpn_protocols(["test/1"])
        context.minimum_version = ssl.TLSVersion.TLSv1_2
        context.maximum_version = ssl.TLSVersion.TLSv1_2
        run_peer(executable, context, "service.test", "TLSv1.2", expected)
        context.maximum_version = ssl.TLSVersion.TLSv1_3
        for host in ("service.test", "127.0.0.1", "::1"):
            run_peer(executable, context, host, "TLSv1.3", expected)


if __name__ == "__main__":
    main(sys.argv[1])
