#include "updater.h"
#include "config.h"
#include "lang.h"
#include "manifest.h"
#include "pubkey.h"
#include "sha.h"
#include "tlsget.h"

#include <3ds.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define HTTP_CHUNK      (32 * 1024)
#define MANIFEST_MAX    (16 * 1024)
#define MAX_REDIRECTS   8
#define WORKER_STACK    (128 * 1024)

/* ------------------------------------------------------------ shared state */

static LightLock   g_lock;
static UpdInfo     g_info;
static Thread      g_thread;
static volatile bool g_busy;
static volatile bool g_cancel;
static bool        g_inited;
static bool        g_http_up;
static UpdateManifest g_manifest;   /* valid while state >= UPD_AVAILABLE */
static volatile uint32_t g_http_bytes;
static bool        g_tls_up;
static char        g_tls_diag[96];   /* why the mbedtls path failed (shown in the error text) */
static Result      g_httpc_rc;       /* last httpc failure */

static void set_state(UpdState s)
{
    LightLock_Lock(&g_lock);
    g_info.state = s;
    LightLock_Unlock(&g_lock);
}

static void set_error(UpdErr err, Result rc, const char *detail)
{
    LightLock_Lock(&g_lock);
    g_info.err = err;
    g_info.err_code = (uint32_t)rc;
    snprintf(g_info.err_detail, sizeof(g_info.err_detail), "%s", detail ? detail : "");
    g_info.state = UPD_ERROR;
    LightLock_Unlock(&g_lock);
}

void updater_error_text(const UpdInfo *u, char *out, size_t cap)
{
    char tail[32] = "";
    const char *m = "";
    switch (u->err) {
    case UE_NO_MEMORY:  m = L("メモリ不足です", "Out of memory."); break;
    case UE_HTTP_STATUS:
        snprintf(out, cap, L("サーバーがエラーを返しました (HTTP %lu)", "The server returned an error (HTTP %lu)."),
                 (unsigned long)u->err_code);
        return;
    case UE_ABORTED:    m = L("中止しました", "Cancelled."); break;
    case UE_NETWORK:
        snprintf(out, cap, L("サーバーに接続できません。Wi-Fiを確認してください\n[%s]",
                             "Cannot reach the server. Please check your Wi-Fi.\n[%s]"), u->err_detail);
        return;
    case UE_BAD_MANIFEST:  m = L("更新情報の形式が正しくありません", "The update information is malformed."); break;
    case UE_BAD_SIGNATURE: m = L("更新情報の署名を確認できません。更新を中止しました",
                                 "The update signature could not be verified. Update cancelled."); break;
    case UE_AM_INIT:    m = L("インストーラー(am)を利用できません", "The system installer (AM) is unavailable."); break;
    case UE_AM_START:   m = L("インストーラーを開始できません", "Could not start the installer."); break;
    case UE_TOO_BIG:    m = L("ファイルが想定より大きいため中止しました", "The download is larger than expected. Cancelled."); break;
    case UE_WRITE:      m = L("インストールデータを書き込めません (SDカードの空き容量?)",
                              "Could not write the install data (is the SD card full?)."); break;
    case UE_ALREADY_INSTALLED:
                        m = L("同じ、またはより新しいバージョンがすでにインストールされています",
                              "The same or a newer version is already installed."); break;
    case UE_EMPTY:      m = L("ダウンロードしたデータが空です", "The downloaded data is empty."); break;
    case UE_SIZE_MISMATCH: m = L("ファイルサイズが更新情報と一致しません", "The file size does not match the update information."); break;
    case UE_HASH_MISMATCH: m = L("ダウンロードの検証(SHA-256)に失敗しました。何もインストールしていません",
                                 "Download verification (SHA-256) failed. Nothing was installed."); break;
    case UE_FINISH:     m = L("インストールに失敗しました", "Installation failed."); break;
    case UE_THREAD:     m = L("通信スレッドを作成できません", "Could not start the network thread."); break;
    case UE_NO_HTTP:    m = L("通信機能を初期化できません", "Could not initialise networking."); break;
    case UE_NONE:       break;
    }
    if (u->err_code) snprintf(tail, sizeof(tail), " (0x%08lX)", (unsigned long)u->err_code);
    snprintf(out, cap, "%s%s", m, tail);
}

static void set_progress(uint32_t done, uint32_t total)
{
    LightLock_Lock(&g_lock);
    g_info.downloaded = done;
    g_info.total = total;
    LightLock_Unlock(&g_lock);
}

void updater_get(UpdInfo *out)
{
    LightLock_Lock(&g_lock);
    *out = g_info;
    LightLock_Unlock(&g_lock);
}

/* ------------------------------------------------------------ URL config */

static void manifest_url(char *out, size_t cap)
{
    char line[400] = {0};
    FILE *f = fopen(URL_OVERRIDE_PATH, "r");
    if (f) {
        if (fgets(line, sizeof(line), f)) {
            size_t n = strlen(line);
            while (n && (line[n - 1] == '\n' || line[n - 1] == '\r' || line[n - 1] == ' ' ||
                         line[n - 1] == '\t'))
                line[--n] = 0;
        }
        fclose(f);
        if (!strncmp(line, "https://", 8)) {
            snprintf(out, cap, "%s", line);
            return;
        }
    }
    snprintf(out, cap, "%s", UPDATE_MANIFEST_URL);
}

bool updater_configured(void)
{
    char url[400];
    manifest_url(url, sizeof(url));
    if (strstr(url, UPDATE_URL_PLACEHOLDER)) return false;
    if (strncmp(url, "https://", 8) != 0) return false;
    return !pubkey_is_unset(UPDATE_PUBKEY);
}

/* ------------------------------------------------------------ HTTP */

typedef bool (*SinkFn)(const uint8_t *data, uint32_t len, void *user);

#define ERR_BAD_STATUS  ((Result)0xE0000001)
#define ERR_NO_LOCATION ((Result)0xE0000002)
#define ERR_ABORTED     ((Result)0xE0000003)
#define ERR_NOMEM       ((Result)0xE0000004)
#define ERR_TLS         ((Result)0xE0000005)

/* Builds an absolute URL from a Location header (absolute or host-relative). */
static void resolve_location(const char *base, const char *loc, char *out, size_t cap)
{
    if (!strncmp(loc, "http://", 7) || !strncmp(loc, "https://", 8)) {
        snprintf(out, cap, "%s", loc);
    } else if (loc[0] == '/') {
        const char *host = strstr(base, "://");
        size_t n = host ? (size_t)(strchr(host + 3, '/') ? strchr(host + 3, '/') - base : (long)strlen(base))
                        : 0;
        snprintf(out, cap, "%.*s%s", (int)n, base, loc);
    } else {
        snprintf(out, cap, "%s", loc);
    }
}

static Result http_fetch(const char *start_url, bool insecure, SinkFn sink, void *user,
                         u32 *status_out)
{
    char url[512], loc[512];
    uint8_t *buf = malloc(HTTP_CHUNK);
    Result result = 0;

    if (!buf) return ERR_NOMEM;
    snprintf(url, sizeof(url), "%s", start_url);

    for (int hop = 0; hop <= MAX_REDIRECTS; hop++) {
        httpcContext ctx;
        u32 status = 0;
        Result rc = httpcOpenContext(&ctx, HTTPC_METHOD_GET, url, 1);
        if (R_FAILED(rc)) { result = rc; break; }

        if (insecure) httpcSetSSLOpt(&ctx, SSLCOPT_DisableVerify);
        httpcSetKeepAlive(&ctx, HTTPC_KEEPALIVE_DISABLED);
        httpcAddRequestHeaderField(&ctx, "User-Agent", "Hamdoku-3DS/" APP_VERSION);

        rc = httpcBeginRequest(&ctx);
        if (R_SUCCEEDED(rc)) rc = httpcGetResponseStatusCode(&ctx, &status);
        if (R_FAILED(rc)) {
            httpcCancelConnection(&ctx);
            httpcCloseContext(&ctx);
            result = rc;
            break;
        }
        *status_out = status;

        if (status == 301 || status == 302 || status == 303 || status == 307 || status == 308) {
            memset(loc, 0, sizeof(loc));
            rc = httpcGetResponseHeader(&ctx, "Location", loc, sizeof(loc) - 1);
            httpcCloseContext(&ctx);
            if (R_FAILED(rc) || !loc[0]) { result = ERR_NO_LOCATION; break; }
            {
                char next[512];
                resolve_location(url, loc, next, sizeof(next));
                snprintf(url, sizeof(url), "%s", next);
            }
            if (hop == MAX_REDIRECTS) result = ERR_BAD_STATUS;
            continue;
        }

        if (status != 200) {
            httpcCancelConnection(&ctx);
            httpcCloseContext(&ctx);
            result = ERR_BAD_STATUS;
            break;
        }

        /* body */
        for (;;) {
            u32 got = 0;
            rc = httpcDownloadData(&ctx, buf, HTTP_CHUNK, &got);
            if (got) {
                g_http_bytes += got;
                if (!sink(buf, got, user)) {
                    httpcCancelConnection(&ctx);
                    httpcCloseContext(&ctx);
                    result = ERR_ABORTED;
                    goto out;
                }
            }
            if (g_cancel) {
                httpcCancelConnection(&ctx);
                httpcCloseContext(&ctx);
                result = ERR_ABORTED;
                goto out;
            }
            if (rc == (Result)HTTPC_RESULTCODE_DOWNLOADPENDING) continue;
            break;
        }
        httpcCloseContext(&ctx);
        result = R_FAILED(rc) ? rc : 0;
        break;
    }
out:
    free(buf);
    return result;
}

/* Transport order:
 *   1. mbedtls over BSD sockets (tlsget.c): GitHub only accepts modern AEAD cipher
 *      suites, which the system SSL service (httpc) does not offer.
 *   2. httpc with certificate verification, 3. httpc without (only if 1 failed
 *      before any data arrived). Verification is not needed for safety: the
 *      content is authenticated by the Ed25519-signed manifest + SHA-256. */
static Result http_get(const char *url, SinkFn sink, void *user, u32 *status_out)
{
    Result rc;
    g_http_bytes = 0;
    *status_out = 0;
    g_tls_diag[0] = 0;
    g_httpc_rc = 0;

    if (g_tls_up) {
        int t = tls_http_get(url, "Hamdoku-3DS/" APP_VERSION, sink, user, status_out, &g_cancel,
                             &g_http_bytes, g_tls_diag, sizeof(g_tls_diag));
        if (t == TLS_OK) return 0;
        if (t == TLS_ERR_BAD_STATUS) return ERR_BAD_STATUS;
        if (t == TLS_ERR_ABORTED) return ERR_ABORTED;
        if (t == TLS_ERR_NOMEM) return ERR_NOMEM;
        if (g_http_bytes != 0 || g_cancel) return ERR_TLS;   /* data already consumed: no retry */
        if (!g_tls_diag[0]) snprintf(g_tls_diag, sizeof(g_tls_diag), "tls error %d", t);
        *status_out = 0;
    } else if (!g_tls_diag[0]) {
        snprintf(g_tls_diag, sizeof(g_tls_diag), "net layer off");
    }

    if (!g_http_up) return ERR_TLS;
    rc = http_fetch(url, false, sink, user, status_out);
    if (R_FAILED(rc) && rc != ERR_BAD_STATUS && rc != ERR_ABORTED && g_http_bytes == 0 && !g_cancel) {
        *status_out = 0;
        rc = http_fetch(url, true, sink, user, status_out);
    }
    if (R_FAILED(rc)) g_httpc_rc = rc;
    return rc;
}

/* ------------------------------------------------------------ check */

typedef struct {
    char  *data;
    size_t len;
} MemSink;

static bool mem_sink(const uint8_t *d, uint32_t n, void *user)
{
    MemSink *m = (MemSink *)user;
    if (m->len + n > MANIFEST_MAX) return false;
    memcpy(m->data + m->len, d, n);
    m->len += n;
    return !g_cancel;
}

static void explain_http_error(Result rc, u32 status)
{
    if (rc == ERR_BAD_STATUS) {
        set_error(UE_HTTP_STATUS, (Result)status, NULL);
    } else if (rc == ERR_ABORTED) {
        set_error(UE_ABORTED, 0, NULL);
    } else {
        char detail[120];
        const char *tls = g_tls_diag[0] ? g_tls_diag : "-";
        if (g_httpc_rc)
            snprintf(detail, sizeof(detail), "%s / httpc 0x%08lX", tls, (unsigned long)g_httpc_rc);
        else
            snprintf(detail, sizeof(detail), "%s", tls);
        set_error(UE_NETWORK, 0, detail);
    }
}

static void check_worker(void *arg)
{
    (void)arg;
    char url[400];
    MemSink ms = { malloc(MANIFEST_MAX + 1), 0 };
    u32 status = 0;

    if (!ms.data) { set_error(UE_NO_MEMORY, 0, NULL); goto done; }
    manifest_url(url, sizeof(url));
    if (!updater_configured()) { set_state(UPD_NOT_CONFIGURED); goto done; }

    set_state(UPD_CHECKING);
    Result rc = http_get(url, mem_sink, &ms, &status);
    if (R_FAILED(rc)) { explain_http_error(rc, status); goto done; }
    ms.data[ms.len] = 0;

    UpdateManifest m;
    if (manifest_parse(ms.data, ms.len, &m) != 0) {
        set_error(UE_BAD_MANIFEST, 0, NULL);
        goto done;
    }
    if (!manifest_verify(&m, UPDATE_PUBKEY)) {
        set_error(UE_BAD_SIGNATURE, 0, NULL);
        goto done;
    }

    if (version_compare(m.version, APP_VERSION) > 0) {
        g_manifest = m;
        LightLock_Lock(&g_lock);
        snprintf(g_info.latest, sizeof(g_info.latest), "%s", m.version);
        snprintf(g_info.notes, sizeof(g_info.notes), "%s", m.notes);
        snprintf(g_info.notes_en, sizeof(g_info.notes_en), "%s", m.notes_en);
        g_info.total = m.size;
        g_info.downloaded = 0;
        g_info.state = UPD_AVAILABLE;
        LightLock_Unlock(&g_lock);
    } else {
        LightLock_Lock(&g_lock);
        snprintf(g_info.latest, sizeof(g_info.latest), "%s", m.version);
        g_info.state = UPD_UP_TO_DATE;
        LightLock_Unlock(&g_lock);
    }
done:
    free(ms.data);
    g_busy = false;
}

/* ------------------------------------------------------------ install */

typedef struct {
    Handle   cia;
    bool     started;
    uint64_t offset;
    Sha256   sha;
    Result   fail_rc;
    UpdErr   fail_err;
} InstallCtx;

static bool install_sink(const uint8_t *d, uint32_t n, void *user)
{
    InstallCtx *ic = (InstallCtx *)user;
    u32 written = 0;
    Result rc;

    if (!ic->started) {
        rc = AM_StartCiaInstall(MEDIATYPE_SD, &ic->cia);
        if (R_FAILED(rc)) {
            ic->fail_rc = rc;
            ic->fail_err = UE_AM_START;
            return false;
        }
        ic->started = true;
        sha256_init(&ic->sha);
        set_state(UPD_DOWNLOADING);
    }
    if (ic->offset + n > g_manifest.size) {
        ic->fail_err = UE_TOO_BIG;
        return false;
    }
    sha256_update(&ic->sha, d, n);
    rc = FSFILE_Write(ic->cia, &written, ic->offset, d, n, 0);
    if (R_FAILED(rc) || written != n) {
        ic->fail_rc = rc;
        ic->fail_err = (rc == (Result)0xC8E083FC) ? UE_ALREADY_INSTALLED : UE_WRITE;
        return false;
    }
    ic->offset += n;
    set_progress((uint32_t)ic->offset, g_manifest.size);
    return !g_cancel;
}

static void install_worker(void *arg)
{
    (void)arg;
    InstallCtx ic;
    u32 status = 0;
    Result rc;
    bool am_up = false;

    memset(&ic, 0, sizeof(ic));
    set_progress(0, g_manifest.size);

    rc = amInit();
    if (R_FAILED(rc)) {
        set_error(UE_AM_INIT, rc, NULL);
        goto done;
    }
    am_up = true;

    rc = http_get(g_manifest.url, install_sink, &ic, &status);
    if (R_FAILED(rc)) {
        if (ic.started) AM_CancelCIAInstall(ic.cia);
        if (ic.fail_err) set_error(ic.fail_err, ic.fail_rc, NULL);
        else explain_http_error(rc, status);
        goto done;
    }
    if (!ic.started) { set_error(UE_EMPTY, 0, NULL); goto done; }

    set_state(UPD_VERIFYING);
    if (ic.offset != g_manifest.size) {
        AM_CancelCIAInstall(ic.cia);
        set_error(UE_SIZE_MISMATCH, 0, NULL);
        goto done;
    }
    {
        uint8_t digest[32];
        char hex[65];
        sha256_final(&ic.sha, digest);
        sha256_to_hex(digest, hex);
        if (strcmp(hex, g_manifest.sha256) != 0) {
            AM_CancelCIAInstall(ic.cia);
            set_error(UE_HASH_MISMATCH, 0, NULL);
            goto done;
        }
    }

    set_state(UPD_INSTALLING);
    rc = AM_FinishCiaInstall(ic.cia);
    if (R_FAILED(rc)) {
        set_error(UE_FINISH, rc, NULL);
        goto done;
    }
    set_state(UPD_DONE);

done:
    if (am_up) amExit();
    g_busy = false;
}

/* ------------------------------------------------------------ control */

static void start_worker(ThreadFunc fn)
{
    if (!g_inited || g_busy) return;
    if (g_thread) {
        threadJoin(g_thread, U64_MAX);
        threadFree(g_thread);
        g_thread = NULL;
    }
    g_cancel = false;
    g_busy = true;
    {
        s32 prio = 0x30;
        svcGetThreadPriority(&prio, CUR_THREAD_HANDLE);
        g_thread = threadCreate(fn, NULL, WORKER_STACK, prio + 1, -2, false);
    }
    if (!g_thread) {
        g_busy = false;
        set_error(UE_THREAD, 0, NULL);
    }
}

void updater_check(void)
{
    if (g_busy) return;
    if (!g_http_up) { set_error(UE_NO_HTTP, 0, NULL); return; }
    if (!updater_configured()) { set_state(UPD_NOT_CONFIGURED); return; }
    set_state(UPD_CHECKING);
    start_worker(check_worker);
}

void updater_install(void)
{
    UpdInfo cur;
    updater_get(&cur);
    if (g_busy || cur.state != UPD_AVAILABLE || !cur.can_install) return;
    set_state(UPD_DOWNLOADING);
    start_worker(install_worker);
}

void updater_cancel(void)
{
    g_cancel = true;
}

void updater_init(void)
{
    LightLock_Init(&g_lock);
    memset(&g_info, 0, sizeof(g_info));
    g_info.state = UPD_IDLE;
    g_info.can_install = !envIsHomebrew();
    g_http_up = R_SUCCEEDED(httpcInit(0));
    g_tls_up = tls_global_init(g_tls_diag, sizeof(g_tls_diag));
    g_inited = true;
}

void updater_exit(void)
{
    if (!g_inited) return;
    g_cancel = true;
    if (g_thread) {
        threadJoin(g_thread, 8ULL * 1000 * 1000 * 1000); /* 8 s */
        if (!g_busy) threadFree(g_thread);
        g_thread = NULL;
    }
    if (g_http_up) httpcExit();
    g_http_up = false;
    tls_global_exit();
    g_tls_up = false;
    g_inited = false;
}
