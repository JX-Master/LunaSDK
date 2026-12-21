// Luna supplies its own transport callbacks and performs a full handshake for every connection.
#undef MBEDTLS_NET_C
#undef MBEDTLS_SSL_RENEGOTIATION
#undef MBEDTLS_SSL_EARLY_DATA
#undef MBEDTLS_SSL_CACHE_C
#undef MBEDTLS_SSL_TICKET_C
// Ignore TLS 1.3 NewSessionTicket messages internally, including on blocking transports.
#undef MBEDTLS_SSL_SESSION_TICKETS
