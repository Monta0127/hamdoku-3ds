#ifndef HAMDOKU_TLSGET_H
#define HAMDOKU_TLSGET_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Minimal HTTPS GET client: BSD sockets + mbedtls (TLS 1.2, ECDHE/RSA + AES-GCM).
 *
 * Why not the 3DS system HTTP module (httpc)? Its SSL service only knows old
 * cipher suites, and github.com / release-assets.githubusercontent.com only
 * accept modern AEAD ones, so httpc cannot connect to GitHub Releases.
 *
 * Certificates are NOT verified here. The caller authenticates the payload itself
 * (Ed25519-signed manifest + SHA-256), TLS only adds privacy.
 *
 * The same file builds on a PC (no __3DS__) so the real code path can be tested
 * against github.com (tests/tlsget_host.sh). */

#define TLS_OK             0
#define TLS_ERR_BAD_STATUS 1   /* HTTP status != 200 (see *status_out) */
#define TLS_ERR_ABORTED    2   /* sink returned false or cancel flag set */
#define TLS_ERR_NOMEM      3
#define TLS_ERR_NO_LOCATION 4
#define TLS_ERR_TOO_MANY_REDIRECTS 5
#define TLS_ERR_NET        10  /* DNS/connect/TLS/IO failure; see diag text */
#define TLS_ERR_UNAVAILABLE 11 /* network layer could not be initialised */

typedef bool (*TlsSinkFn)(const uint8_t *data, uint32_t len, void *user);

/* Call once before / after use (3DS: socInit / socExit). Returns false (and a
 * reason in diag) if the network layer is unavailable. */
bool tls_global_init(char *diag, size_t diag_cap);
void tls_global_exit(void);

/* GET `url` (https:// only), following redirects, streaming the body to `sink`.
 *  status_out   final HTTP status (0 if none was received)
 *  cancel       optional flag polled while waiting for the network
 *  bytes        optional counter, incremented by the body bytes delivered
 *  diag         short text such as "handshake -0x7780" describing a TLS_ERR_NET */
int tls_http_get(const char *url, const char *user_agent, TlsSinkFn sink, void *user,
                 uint32_t *status_out, volatile bool *cancel, volatile uint32_t *bytes,
                 char *diag, size_t diag_cap);

#endif
