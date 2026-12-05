/* Host-side check of source/tlsget.c against a real HTTPS server.
 *   tests/tlsget_host.sh [url]   (default: the published update.json) */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "tlsget.h"
#include "sha.h"

typedef struct { Sha256 sha; uint64_t n; char head[200]; } Acc;
static bool sink(const uint8_t *d, uint32_t n, void *u)
{
    Acc *a = u;
    if (a->n < sizeof(a->head) - 1) {
        size_t k = sizeof(a->head) - 1 - a->n; if (k > n) k = n;
        memcpy(a->head + a->n, d, k); a->head[a->n + k] = 0;
    }
    sha256_update(&a->sha, d, n);
    a->n += n;
    return true;
}

int main(int argc, char **argv)
{
    const char *url = argc > 1 ? argv[1]
        : "https://github.com/Monta0127/hamdoku-3ds/releases/latest/download/update.json";
    char diag[96] = "";
    Acc a; memset(&a, 0, sizeof(a)); sha256_init(&a.sha);
    uint32_t status = 0; volatile uint32_t bytes = 0; volatile bool cancel = false;
    if (!tls_global_init(diag, sizeof(diag))) { printf("init failed: %s\n", diag); return 2; }
    int rc = tls_http_get(url, "HamDoku-test", sink, &a, &status, &cancel, &bytes, diag, sizeof(diag));
    uint8_t d[32]; char hex[65]; sha256_final(&a.sha, d); sha256_to_hex(d, hex);
    printf("rc=%d status=%u bytes=%llu counter=%u diag='%s'\nsha256=%s\nhead: %.80s\n",
           rc, status, (unsigned long long)a.n, (unsigned)bytes, diag, hex, a.head);
    tls_global_exit();
    return rc;
}
