/*!
* This file is a portion of LunaSDK.
* For conditions of distribution and use, see the disclaimer
* and license in LICENSE.txt
*
* @file TLSFixtures.hpp
* @author JXMaster
* @date 2026/12/21
*/
#pragma once
#include <Luna/TLS/TLS.hpp>
#include <cstdio>
#include <cstdlib>

// Disposable P-256 test identities. All keys here are public test data.
// The issuing key was discarded. Only the client (serial 3) is revoked.
namespace Fixtures
{
    constexpr char PASSWORD[] = "test-only";
    constexpr char ROOT_CA[] = R"pem(-----BEGIN CERTIFICATE-----
MIIBNjCB3qADAgECAgEBMAoGCCqGSM49BAMCMBoxGDAWBgNVBAMMD0x1bmFTREsg
dGVzdCBDQTAgFw0yMDAxMDEwMDAwMDBaGA8yMTAwMDEwMTAwMDAwMFowGjEYMBYG
A1UEAwwPTHVuYVNESyB0ZXN0IENBMFkwEwYHKoZIzj0CAQYIKoZIzj0DAQcDQgAE
Pw3RrW7R3rGAeuLCqorcS9F5BZi2Gnl/qg1/36K5LZwKvQ20p5gO7nFWzsB44xhg
FUzySyIwD77lXzi2NSUVgqMTMBEwDwYDVR0TAQH/BAUwAwEB/zAKBggqhkjOPQQD
AgNHADBEAiAICFTs0otqRV1lCRKjWWZvPUD0jcTowIOBbqqk4Sc10AIgGutSoHPQ
06BEKzDhKnnz9tBYktIfsxzqEsXthfD1WX0=
-----END CERTIFICATE-----
)pem";
    constexpr char SERVER_CERT[] = R"pem(-----BEGIN CERTIFICATE-----
MIIBeDCCAR6gAwIBAgIBAjAKBggqhkjOPQQDAjAaMRgwFgYDVQQDDA9MdW5hU0RL
IHRlc3QgQ0EwIBcNMjAwMTAxMDAwMDAwWhgPMjEwMDAxMDEwMDAwMDBaMBcxFTAT
BgNVBAMMDHNlcnZpY2UudGVzdDBZMBMGByqGSM49AgEGCCqGSM49AwEHA0IABNT+
6YeNg5zVQNGOmUSsuZnN73jep4R1qdYiM+6a4O+htl1FsATkNau1HaXwALrc7KHM
eBoaiaAVZKiP+7a44qqjVjBUMAwGA1UdEwEB/wQCMAAwEwYDVR0lBAwwCgYIKwYB
BQUHAwEwLwYDVR0RBCgwJoIMc2VydmljZS50ZXN0hwR/AAABhxAAAAAAAAAAAAAA
AAAAAAABMAoGCCqGSM49BAMCA0gAMEUCIH9YB/Z0ZfEz41VBMA5aI4Fn+XaLgPYw
2lE0Y9CZXuqdAiEA7jBI7q1BsPkANi0EL+rqRDU3X+iG7R+xOknOmWZLJho=
-----END CERTIFICATE-----
)pem";
    constexpr char CLIENT_CERT[] = R"pem(-----BEGIN CERTIFICATE-----
MIIBPzCB56ADAgECAgEDMAoGCCqGSM49BAMCMBoxGDAWBgNVBAMMD0x1bmFTREsg
dGVzdCBDQTAgFw0yMDAxMDEwMDAwMDBaGA8yMTAwMDEwMTAwMDAwMFowETEPMA0G
A1UEAwwGZGV2aWNlMFkwEwYHKoZIzj0CAQYIKoZIzj0DAQcDQgAE9hmHIv1Rz42/
+SwdD7VD21LZJFD2TNI83GLFMqfeZ9E4JXp1etrP+/r6Bc8TrON+z+yhprt7jxzh
9nRrrpC1zKMlMCMwDAYDVR0TAQH/BAIwADATBgNVHSUEDDAKBggrBgEFBQcDAjAK
BggqhkjOPQQDAgNHADBEAiBJRHgque4LzkgRlepGI7EuGHDKyQsxr9y5u4N/h95K
+QIgEknq33w7XhiOcYBXlgYWgUXWrJOfDNeV/SOvEwPeduE=
-----END CERTIFICATE-----
)pem";
    constexpr char CN_ONLY[] = R"pem(-----BEGIN CERTIFICATE-----
MIIBRTCB7aADAgECAgEEMAoGCCqGSM49BAMCMBoxGDAWBgNVBAMMD0x1bmFTREsg
dGVzdCBDQTAgFw0yMDAxMDEwMDAwMDBaGA8yMTAwMDEwMTAwMDAwMFowFzEVMBMG
A1UEAwwMc2VydmljZS50ZXN0MFkwEwYHKoZIzj0CAQYIKoZIzj0DAQcDQgAE1P7p
h42DnNVA0Y6ZRKy5mc3veN6nhHWp1iIz7prg76G2XUWwBOQ1q7UdpfAAutzsocx4
GhqJoBVkqI/7trjiqqMlMCMwDAYDVR0TAQH/BAIwADATBgNVHSUEDDAKBggrBgEF
BQcDATAKBggqhkjOPQQDAgNHADBEAiBcJtburj4jzUNHUTzbgvpCIF+O0pJj+AHG
W7kpgCm2BgIgZ4LRaN3eyLJDrgdJrlc+DhiyKLLljuJZuTRP9no4OyA=
-----END CERTIFICATE-----
)pem";
    constexpr char EXPIRED[] = R"pem(-----BEGIN CERTIFICATE-----
MIIBdzCCARygAwIBAgIBBTAKBggqhkjOPQQDAjAaMRgwFgYDVQQDDA9MdW5hU0RL
IHRlc3QgQ0EwHhcNMjAwMTAxMDAwMDAwWhcNMjIwMTAxMDAwMDAwWjAXMRUwEwYD
VQQDDAxzZXJ2aWNlLnRlc3QwWTATBgcqhkjOPQIBBggqhkjOPQMBBwNCAATU/umH
jYOc1UDRjplErLmZze943qeEdanWIjPumuDvobZdRbAE5DWrtR2l8AC63OyhzHga
GomgFWSoj/u2uOKqo1YwVDAMBgNVHRMBAf8EAjAAMBMGA1UdJQQMMAoGCCsGAQUF
BwMBMC8GA1UdEQQoMCaCDHNlcnZpY2UudGVzdIcEfwAAAYcQAAAAAAAAAAAAAAAA
AAAAATAKBggqhkjOPQQDAgNJADBGAiEAr7XzEGY2ZTOYOeRRLfP8UO8SmwQrAE9e
7fdBk1uzWh8CIQCgKzLW1IbAwqYBD3n2hAupXrkfqDt305GIjBxKnk+Dbg==
-----END CERTIFICATE-----
)pem";
    constexpr char CLIENT_CRL[] = R"pem(-----BEGIN X509 CRL-----
MIG5MGECAQEwCgYIKoZIzj0EAwIwGjEYMBYGA1UEAwwPTHVuYVNESyB0ZXN0IENB
Fw0yMTAxMDEwMDAwMDBaGA8yMTAwMDEwMTAwMDAwMFowFDASAgEDFw0yMTAxMDEw
MDAwMDBaMAoGCCqGSM49BAMCA0gAMEUCIHSwcAhrEIdsTp2Hgqd+82HalhAMRJS2
C+zLSWfNlmW8AiEA3o5pXZtyvtkolOAIyHFoLhQpgQ0YDUx9L5mhrnw7AH8=
-----END X509 CRL-----
)pem";
    constexpr char SERVER_KEY[] = R"pem(-----BEGIN ENCRYPTED PRIVATE KEY-----
MIH0MF8GCSqGSIb3DQEFDTBSMDEGCSqGSIb3DQEFDDAkBBA9liy4Sz83sjfZZorS
fMUmAgIIADAMBggqhkiG9w0CCQUAMB0GCWCGSAFlAwQBKgQQ3zZULZEgr1Fd6IYL
EqqpPQSBkPhO6ptzBq/UigMITOYLu/BtOdUu5C+uU8ZU2sGZmu9MqhI4pwBq7TVi
BBUunJNbLSAhM6IiMozQzeAs4rGC2dThx2R7QDHiry7v44D+ybkgVQUves1Q5gxV
dixAikHqjEj6y6+BwuNi29qOHdYNUYz3UIOJeC7i1lB1V2JWuzALyPzdgs4CutO9
SyeRGo+rqQ==
-----END ENCRYPTED PRIVATE KEY-----
)pem";
    constexpr char CLIENT_KEY[] = R"pem(-----BEGIN ENCRYPTED PRIVATE KEY-----
MIH0MF8GCSqGSIb3DQEFDTBSMDEGCSqGSIb3DQEFDDAkBBBnEd3i/kcdTFGVUNIT
etuSAgIIADAMBggqhkiG9w0CCQUAMB0GCWCGSAFlAwQBKgQQ3n0dNfy5miv2PC+Y
y4vmQQSBkA/BpslnVcejPlB0yZ5cIYnCfeUNNYVc+WKooA939uS3wK/Uo6cbZ89f
5bFLurOWYn0Btkkls3wlsvXtcahV+EgCZxvrLoONHO8+vLmaoPR5nWQgMQraNJs1
FR5ZrUxeFAPMMh7oI8cNt/e1blkAcB6C8uKnpfg29WckbPTT3mGeQrOOU9bZ98Gx
qRmtcqYOAA==
-----END ENCRYPTED PRIVATE KEY-----
)pem";

    using namespace Luna;
    using namespace Luna::TLS;

    template <typename T>
    static T must(R<T> result)
    {
        if(failed(result))
        {
            fprintf(stderr, "Unexpected test error: %s\n", explain(result.errcode()));
            exit(1);
        }
        return move(result.get());
    }

    static Span<const u8> bytes(const c8* text)
    {
        return {(const u8*)text, strlen(text)};
    }

    static Ref<IContext> make_context(Role role, bool mutual, TLS::Version version,
        const c8* server_cert = SERVER_CERT, bool revoke = false, const c8* protocol = "test/1")
    {
        ContextDesc desc;
        desc.role = role;
        if(version != TLS::Version::unknown) desc.min_version = desc.max_version = version;
        desc.require_client_certificate = role == Role::server && mutual;
        Ref<ICertificate> cert;
        Ref<IPrivateKey> key;
        Ref<ICertificate> ca;
        Ref<ICertificateRevocationList> crl;
        if(role == Role::server || mutual)
        {
            cert = must(new_certificate(bytes(role == Role::server ? server_cert : CLIENT_CERT)));
            key = must(new_private_key(bytes(role == Role::server ? SERVER_KEY : CLIENT_KEY), bytes(PASSWORD)));
            desc.identity = {cert.get(), key.get()};
        }
        if(role == Role::client || mutual)
        {
            ca = must(new_certificate(bytes(ROOT_CA)));
            desc.trust.trusted_ca = ca.get();
        }
        if(revoke)
        {
            crl = must(new_certificate_revocation_list(bytes(CLIENT_CRL)));
            desc.trust.crl = crl.get();
        }
        const c8* protocols[] = {protocol};
        if(protocol) desc.alpn_protocols = {protocols, 1};
        return must(new_context(desc));
    }
}
