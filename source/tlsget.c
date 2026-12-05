#define _GNU_SOURCE 1
#include "tlsget.h"

#include <errno.h>
#include <fcntl.h>
#include <netdb.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/socket.h>
#include <unistd.h>

#include "mbedtls/ctr_drbg.h"
#include "mbedtls/entropy.h"
#include "mbedtls/error.h"
#include "mbedtls/ssl.h"

#ifdef __3DS__
#include <3ds.h>
#include <malloc.h>
#endif

#define SOC_BUF_SIZE     0x40000
#define IO_TIMEOUT_MS    20000
#define POLL_SLICE_MS    250
#define HDR_MAX          8192
#define BODY_BUF         16384
#define MAX_REDIRECTS    8

#define ERR_NET_SEND_FAILED  (-0x004E)
#define ERR_NET_RECV_FAILED  (-0x004C)
#define ERR_NET_TIMEOUT      (-0x0051)
#define ERR_NET_CANCELLED    (-0x0052)

/* ------------------------------------------------------------ platform */

#ifdef __3DS__
static u32  *g_soc_buf;
static bool  g_sslc_up;
#endif
static bool  g_net_up;

bool tls_global_init(char *diag, size_t cap)
{
    if (g_net_up) return true;
#ifdef __3DS__
    g_soc_buf = memalign(0x1000, SOC_BUF_SIZE);
    if (!g_soc_buf) { snprintf(diag, cap, "soc buffer"); return false; }
    Result rc = socInit(g_soc_buf, SOC_BUF_SIZE);
    if (R_FAILED(rc)) {
        free(g_soc_buf);
        g_soc_buf = NULL;
        snprintf(diag, cap, "socInit 0x%08lX", (unsigned long)rc);
        return false;
    }
    /* best effort: hardware RNG through the ssl service */
    g_sslc_up = R_SUCCEEDED(sslcInit(0));
#endif
    g_net_up = true;
    return true;
}

void tls_global_exit(void)
{
    if (!g_net_up) return;
#ifdef __3DS__
    if (g_sslc_up) { sslcExit(); g_sslc_up = false; }
    socExit();
    free(g_soc_buf);
    g_soc_buf = NULL;
#endif
    g_net_up = false;
}

/* entropy source for mbedtls (MBEDTLS_ENTROPY_HARDWARE_ALT) */
int mbedtls_hardware_poll(void *data, unsigned char *output, size_t len, size_t *olen);
int mbedtls_hardware_poll(void *data, unsigned char *output, size_t len, size_t *olen)
{
    (void)data;
#ifdef __3DS__
    size_t done = 0;
    if (g_sslc_up) {
        while (done < len) {
            u32 n = (len - done) > 0x100 ? 0x100 : (u32)(len - done);
            if (R_FAILED(sslcGenerateRandomData(output + done, n))) break;
            done += n;
        }
    }
    /* mix in the CPU tick counter (also the fallback if ssl:C is unavailable) */
    {
        u64 t = svcGetSystemTick();
        for (size_t i = 0; i < len; i++) {
            output[i] ^= (unsigned char)(t >> ((i & 7) * 8));
            t = t * 6364136223846793005ULL + 1442695040888963407ULL;
        }
    }
    *olen = len;
    return 0;
#else
    arc4random_buf(output, len);   /* host build (tests) only */
    *olen = len;
    return 0;
#endif
}

/* ------------------------------------------------------------ sockets */

typedef struct {
    int           fd;
    volatile bool *cancel;
} Conn;

/* 1 = ready, 0 = timeout, -1 = error, -2 = cancelled */
static int wait_fd(Conn *c, short ev)
{
    for (int waited = 0; waited < IO_TIMEOUT_MS; waited += POLL_SLICE_MS) {
        if (c->cancel && *c->cancel) return -2;
        struct pollfd p;
        p.fd = c->fd;
        p.events = ev;
        p.revents = 0;
        int r = poll(&p, 1, POLL_SLICE_MS);
        if (r > 0) return 1;
        if (r < 0 && errno != EINTR) return -1;
    }
    return 0;
}

static int bio_send(void *ctx, const unsigned char *buf, size_t len)
{
    Conn *c = (Conn *)ctx;
    for (;;) {
        ssize_t n = send(c->fd, buf, len, 0);
        if (n >= 0) return (int)n;
        if (errno == EINTR) continue;
        if (errno == EWOULDBLOCK || errno == EAGAIN || errno == EINPROGRESS) {
            int w = wait_fd(c, POLLOUT);
            if (w == 1) continue;
            return w == 0 ? ERR_NET_TIMEOUT : (w == -2 ? ERR_NET_CANCELLED : ERR_NET_SEND_FAILED);
        }
        return ERR_NET_SEND_FAILED;
    }
}

static int bio_recv(void *ctx, unsigned char *buf, size_t len)
{
    Conn *c = (Conn *)ctx;
    for (;;) {
        ssize_t n = recv(c->fd, buf, len, 0);
        if (n >= 0) return (int)n;   /* 0 = orderly shutdown */
        if (errno == EINTR) continue;
        if (errno == EWOULDBLOCK || errno == EAGAIN) {
            int w = wait_fd(c, POLLIN);
            if (w == 1) continue;
            return w == 0 ? ERR_NET_TIMEOUT : (w == -2 ? ERR_NET_CANCELLED : ERR_NET_RECV_FAILED);
        }
        return ERR_NET_RECV_FAILED;
    }
}

static int open_socket(const char *host, const char *port, char *diag, size_t cap)
{
    struct addrinfo hints, *res = NULL, *ai;
    int fd = -1;

    memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
    int gr = getaddrinfo(host, port, &hints, &res);
    if (gr != 0 || !res) {
        snprintf(diag, cap, "dns %d", gr);
        return -1;
    }
    for (ai = res; ai; ai = ai->ai_next) {
        fd = socket(ai->ai_family, ai->ai_socktype, ai->ai_protocol);
        if (fd < 0) continue;
        if (connect(fd, ai->ai_addr, ai->ai_addrlen) == 0) break;
        close(fd);
        fd = -1;
    }
    freeaddrinfo(res);
    if (fd < 0) {
        snprintf(diag, cap, "connect errno %d", errno);
        return -1;
    }
    {
        int fl = fcntl(fd, F_GETFL, 0);
        fcntl(fd, F_SETFL, fl | O_NONBLOCK);
    }
    return fd;
}

/* ------------------------------------------------------------ URL helpers */

typedef struct {
    char host[160];
    char port[8];
    char path[512];
} Url;

static bool parse_url(const char *url, Url *u)
{
    const char *p, *e, *colon;
    size_t hl;

    if (strncmp(url, "https://", 8) != 0) return false;
    p = url + 8;
    e = p;
    while (*e && *e != '/' && *e != '?' && *e != '#') e++;
    colon = memchr(p, ':', (size_t)(e - p));
    hl = (size_t)((colon ? colon : e) - p);
    if (hl == 0 || hl >= sizeof(u->host)) return false;
    memcpy(u->host, p, hl);
    u->host[hl] = 0;
    if (colon) {
        size_t pl = (size_t)(e - colon - 1);
        if (pl == 0 || pl >= sizeof(u->port)) return false;
        memcpy(u->port, colon + 1, pl);
        u->port[pl] = 0;
    } else {
        strcpy(u->port, "443");
    }
    if (*e == '/') snprintf(u->path, sizeof(u->path), "%s", e);
    else if (*e == '?') snprintf(u->path, sizeof(u->path), "/%s", e);
    else strcpy(u->path, "/");
    {   /* drop #fragment */
        char *h = strchr(u->path, '#');
        if (h) *h = 0;
    }
    return true;
}

static void resolve_location(const char *base, const char *loc, char *out, size_t cap)
{
    if (!strncmp(loc, "https://", 8) || !strncmp(loc, "http://", 7)) {
        snprintf(out, cap, "%s", loc);
    } else if (loc[0] == '/') {
        const char *host = strstr(base, "://");
        size_t n = 0;
        if (host) {
            const char *slash = strchr(host + 3, '/');
            n = slash ? (size_t)(slash - base) : strlen(base);
        }
        snprintf(out, cap, "%.*s%s", (int)n, base, loc);
    } else {
        snprintf(out, cap, "%s", loc);
    }
}

/* ------------------------------------------------------------ body decoding */

typedef struct {
    TlsSinkFn       sink;
    void           *user;
    volatile uint32_t *counter;
    volatile bool  *cancel;
    uint64_t        delivered;
    bool            aborted;
} Out;

static bool emit(Out *o, const uint8_t *d, size_t n)
{
    if (!n) return true;
    if (!o->sink(d, (uint32_t)n, o->user) || (o->cancel && *o->cancel)) {
        o->aborted = true;
        return false;
    }
    o->delivered += n;
    if (o->counter) *o->counter += (uint32_t)n;
    return true;
}

typedef enum { CS_SIZE, CS_DATA, CS_CRLF, CS_DONE } ChunkMode;

typedef struct {
    ChunkMode mode;
    char      line[24];
    int       len;
    uint64_t  remaining;
} Chunk;

/* returns 0 = need more, 1 = final chunk seen, -1 = malformed, -2 = sink stopped */
static int chunk_feed(Chunk *c, const uint8_t *p, size_t n, Out *o)
{
    size_t i = 0;
    while (i < n) {
        switch (c->mode) {
        case CS_SIZE: {
            char ch = (char)p[i++];
            if (ch == '\n') {
                char *end;
                c->line[c->len] = 0;
                unsigned long long v = strtoull(c->line, &end, 16);
                if (end == c->line) return -1;
                c->len = 0;
                if (v == 0) { c->mode = CS_DONE; return 1; }
                c->remaining = v;
                c->mode = CS_DATA;
            } else if (ch != '\r') {
                if (c->len < (int)sizeof(c->line) - 1) c->line[c->len++] = ch;
            }
            break;
        }
        case CS_DATA: {
            size_t take = n - i;
            if ((uint64_t)take > c->remaining) take = (size_t)c->remaining;
            if (!emit(o, p + i, take)) return -2;
            i += take;
            c->remaining -= take;
            if (c->remaining == 0) c->mode = CS_CRLF;
            break;
        }
        case CS_CRLF:
            if (p[i++] == '\n') c->mode = CS_SIZE;
            break;
        case CS_DONE:
            return 1;
        }
    }
    return c->mode == CS_DONE ? 1 : 0;
}

/* ------------------------------------------------------------ one request */

typedef struct {
    mbedtls_ssl_context      ssl;
    mbedtls_ssl_config       conf;
    mbedtls_entropy_context  ent;
    mbedtls_ctr_drbg_context drbg;
} Tls;

static void diag_tls(char *diag, size_t cap, const char *step, int code)
{
    snprintf(diag, cap, "%s -0x%04X", step, (unsigned)(-code));
}

static bool ssl_write_all(Tls *t, const char *s, size_t len)
{
    size_t off = 0;
    while (off < len) {
        int r = mbedtls_ssl_write(&t->ssl, (const unsigned char *)s + off, len - off);
        if (r == MBEDTLS_ERR_SSL_WANT_READ || r == MBEDTLS_ERR_SSL_WANT_WRITE) continue;
        if (r <= 0) return false;
        off += (size_t)r;
    }
    return true;
}

/* Performs one request. On a redirect returns TLS_OK with *redirect filled. */
static int do_request(const Url *u, const char *ua, Out *out, volatile bool *cancel,
                      uint32_t *status_out, char *redirect, size_t redirect_cap,
                      char *diag, size_t dcap)
{
    Conn conn = { -1, cancel };
    Tls *t = calloc(1, sizeof(Tls));
    uint8_t *buf = malloc(BODY_BUF);
    char *hdr = malloc(HDR_MAX + 1);
    int rc = TLS_ERR_NET;
    int r;
    size_t hl = 0;
    char req[900];

    if (!t || !buf || !hdr) { rc = TLS_ERR_NOMEM; goto done; }
    redirect[0] = 0;

    mbedtls_ssl_init(&t->ssl);
    mbedtls_ssl_config_init(&t->conf);
    mbedtls_entropy_init(&t->ent);
    mbedtls_ctr_drbg_init(&t->drbg);

    conn.fd = open_socket(u->host, u->port, diag, dcap);
    if (conn.fd < 0) goto done;

    r = mbedtls_ctr_drbg_seed(&t->drbg, mbedtls_entropy_func, &t->ent,
                              (const unsigned char *)"hamdoku", 7);
    if (r) { diag_tls(diag, dcap, "rng", r); goto done; }
    r = mbedtls_ssl_config_defaults(&t->conf, MBEDTLS_SSL_IS_CLIENT, MBEDTLS_SSL_TRANSPORT_STREAM,
                                    MBEDTLS_SSL_PRESET_DEFAULT);
    if (r) { diag_tls(diag, dcap, "config", r); goto done; }
    mbedtls_ssl_conf_authmode(&t->conf, MBEDTLS_SSL_VERIFY_NONE);
    mbedtls_ssl_conf_rng(&t->conf, mbedtls_ctr_drbg_random, &t->drbg);
    mbedtls_ssl_conf_min_tls_version(&t->conf, MBEDTLS_SSL_VERSION_TLS1_2);
    mbedtls_ssl_conf_max_tls_version(&t->conf, MBEDTLS_SSL_VERSION_TLS1_2);
    r = mbedtls_ssl_setup(&t->ssl, &t->conf);
    if (r) { diag_tls(diag, dcap, "setup", r); goto done; }
    r = mbedtls_ssl_set_hostname(&t->ssl, u->host);
    if (r) { diag_tls(diag, dcap, "sni", r); goto done; }
    mbedtls_ssl_set_bio(&t->ssl, &conn, bio_send, bio_recv, NULL);

    while ((r = mbedtls_ssl_handshake(&t->ssl)) != 0) {
        if (r == MBEDTLS_ERR_SSL_WANT_READ || r == MBEDTLS_ERR_SSL_WANT_WRITE) continue;
        if (cancel && *cancel) { rc = TLS_ERR_ABORTED; goto done; }
        diag_tls(diag, dcap, "handshake", r);
        goto done;
    }

    snprintf(req, sizeof(req),
             "GET %s HTTP/1.1\r\nHost: %s\r\nUser-Agent: %s\r\nAccept: */*\r\n"
             "Accept-Encoding: identity\r\nConnection: close\r\n\r\n",
             u->path, u->host, ua);
    if (!ssl_write_all(t, req, strlen(req))) { snprintf(diag, dcap, "send"); goto done; }

    /* ---- headers */
    {
        char *eoh = NULL;
        while (!eoh) {
            if (hl >= HDR_MAX) { snprintf(diag, dcap, "header too large"); goto done; }
            r = mbedtls_ssl_read(&t->ssl, (unsigned char *)hdr + hl, HDR_MAX - hl);
            if (r == MBEDTLS_ERR_SSL_WANT_READ || r == MBEDTLS_ERR_SSL_WANT_WRITE) continue;
            if (r <= 0) {
                if (cancel && *cancel) { rc = TLS_ERR_ABORTED; goto done; }
                diag_tls(diag, dcap, "header", r ? r : -1);
                goto done;
            }
            hl += (size_t)r;
            hdr[hl] = 0;
            eoh = strstr(hdr, "\r\n\r\n");
        }
        size_t body_off = (size_t)(eoh - hdr) + 4;
        *eoh = 0;   /* header block is now a NUL-terminated string */

        /* status line */
        unsigned status = 0;
        if (strncmp(hdr, "HTTP/1.", 7) != 0 || sscanf(hdr + 9, "%u", &status) != 1) {
            snprintf(diag, dcap, "bad response");
            goto done;
        }
        *status_out = status;

        bool chunked = false;
        bool have_len = false;
        uint64_t content_len = 0;
        for (char *line = strstr(hdr, "\r\n"); line; line = strstr(line + 2, "\r\n")) {
            char *l = line + 2;
            if (!strncasecmp(l, "Location:", 9)) {
                char *v = l + 9;
                char *e = strstr(v, "\r\n");
                while (*v == ' ') v++;
                size_t n = e ? (size_t)(e - v) : strlen(v);
                if (n >= redirect_cap) n = redirect_cap - 1;
                memcpy(redirect, v, n);
                redirect[n] = 0;
            } else if (!strncasecmp(l, "Content-Length:", 15)) {
                content_len = strtoull(l + 15, NULL, 10);
                have_len = true;
            } else if (!strncasecmp(l, "Transfer-Encoding:", 18)) {
                char *e = strstr(l, "\r\n");
                char save = e ? *e : 0;
                if (e) *e = 0;
                if (strcasestr(l + 18, "chunked")) chunked = true;
                if (e) *e = save;
            }
        }

        if (status == 301 || status == 302 || status == 303 || status == 307 || status == 308) {
            rc = redirect[0] ? TLS_OK : TLS_ERR_NO_LOCATION;
            goto done;
        }
        redirect[0] = 0;
        if (status != 200) { rc = TLS_ERR_BAD_STATUS; goto done; }

        /* ---- body */
        Chunk ck;
        memset(&ck, 0, sizeof(ck));
        ck.mode = CS_SIZE;
        const uint8_t *first = (const uint8_t *)hdr + body_off;
        size_t first_n = hl - body_off;
        bool finished = false;

        if (chunked) {
            int cr = chunk_feed(&ck, first, first_n, out);
            if (cr == -2) { rc = TLS_ERR_ABORTED; goto done; }
            if (cr < 0) { snprintf(diag, dcap, "bad chunk"); goto done; }
            finished = (cr == 1);
        } else {
            if (!emit(out, first, first_n)) { rc = TLS_ERR_ABORTED; goto done; }
            finished = have_len && out->delivered >= content_len;
        }

        while (!finished) {
            r = mbedtls_ssl_read(&t->ssl, buf, BODY_BUF);
            if (r == MBEDTLS_ERR_SSL_WANT_READ || r == MBEDTLS_ERR_SSL_WANT_WRITE) continue;
            if (r == 0 || r == MBEDTLS_ERR_SSL_PEER_CLOSE_NOTIFY || r == MBEDTLS_ERR_SSL_CONN_EOF) {
                /* server closed the connection */
                if (chunked || (have_len && out->delivered < content_len)) {
                    snprintf(diag, dcap, "truncated body");
                    goto done;
                }
                break;
            }
            if (r < 0) {
                if (cancel && *cancel) { rc = TLS_ERR_ABORTED; goto done; }
                diag_tls(diag, dcap, "recv", r);
                goto done;
            }
            if (chunked) {
                int cr = chunk_feed(&ck, buf, (size_t)r, out);
                if (cr == -2) { rc = TLS_ERR_ABORTED; goto done; }
                if (cr < 0) { snprintf(diag, dcap, "bad chunk"); goto done; }
                finished = (cr == 1);
            } else {
                if (!emit(out, buf, (size_t)r)) { rc = TLS_ERR_ABORTED; goto done; }
                finished = have_len && out->delivered >= content_len;
            }
        }
        rc = TLS_OK;
    }

done:
    if (t) {
        if (rc == TLS_OK) mbedtls_ssl_close_notify(&t->ssl);
        mbedtls_ssl_free(&t->ssl);
        mbedtls_ssl_config_free(&t->conf);
        mbedtls_ctr_drbg_free(&t->drbg);
        mbedtls_entropy_free(&t->ent);
        free(t);
    }
    if (conn.fd >= 0) close(conn.fd);
    free(buf);
    free(hdr);
    return rc;
}

int tls_http_get(const char *start_url, const char *ua, TlsSinkFn sink, void *user,
                 uint32_t *status_out, volatile bool *cancel, volatile uint32_t *bytes,
                 char *diag, size_t dcap)
{
    char url[512], next[512];
    Out out;

    if (!g_net_up) { snprintf(diag, dcap, "network not ready"); return TLS_ERR_UNAVAILABLE; }
    memset(&out, 0, sizeof(out));
    out.sink = sink;
    out.user = user;
    out.counter = bytes;
    out.cancel = cancel;
    *status_out = 0;
    diag[0] = 0;
    snprintf(url, sizeof(url), "%s", start_url);

    for (int hop = 0; hop <= MAX_REDIRECTS; hop++) {
        Url u;
        char loc[512];
        if (!parse_url(url, &u)) { snprintf(diag, dcap, "bad url"); return TLS_ERR_NET; }
        out.delivered = 0;
        int rc = do_request(&u, ua, &out, cancel, status_out, loc, sizeof(loc), diag, dcap);
        if (rc != TLS_OK) return out.aborted ? TLS_ERR_ABORTED : rc;
        if (!loc[0]) return TLS_OK;   /* final 200 delivered */
        resolve_location(url, loc, next, sizeof(next));
        snprintf(url, sizeof(url), "%s", next);
    }
    return TLS_ERR_TOO_MANY_REDIRECTS;
}
