#include "manifest.h"
#include "ed25519.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ------------------------------------------------------------ tiny JSON */

static const char *skip_ws(const char *p, const char *end)
{
    while (p < end && (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n')) p++;
    return p;
}

static int hexval(int c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

static size_t put_utf8(char *dst, size_t cap, size_t pos, uint32_t cp)
{
    char tmp[4];
    size_t n, i;
    if (cp < 0x80) { tmp[0] = (char)cp; n = 1; }
    else if (cp < 0x800) { tmp[0] = (char)(0xC0 | (cp >> 6)); tmp[1] = (char)(0x80 | (cp & 0x3F)); n = 2; }
    else if (cp < 0x10000) {
        tmp[0] = (char)(0xE0 | (cp >> 12)); tmp[1] = (char)(0x80 | ((cp >> 6) & 0x3F));
        tmp[2] = (char)(0x80 | (cp & 0x3F)); n = 3;
    } else {
        tmp[0] = (char)(0xF0 | (cp >> 18)); tmp[1] = (char)(0x80 | ((cp >> 12) & 0x3F));
        tmp[2] = (char)(0x80 | ((cp >> 6) & 0x3F)); tmp[3] = (char)(0x80 | (cp & 0x3F)); n = 4;
    }
    if (pos + n >= cap) return pos; /* drop silently when full */
    for (i = 0; i < n; i++) dst[pos + i] = tmp[i];
    return pos + n;
}

/* Parses a JSON string starting at the opening quote. Writes the decoded value
 * (truncated to cap-1) to dst (may be NULL). Returns pointer past the closing
 * quote, or NULL on malformed input. */
static const char *parse_string(const char *p, const char *end, char *dst, size_t cap)
{
    size_t pos = 0;
    if (p >= end || *p != '"') return NULL;
    p++;
    while (p < end && *p != '"') {
        uint32_t cp;
        unsigned char c = (unsigned char)*p;
        if (c == '\\') {
            p++;
            if (p >= end) return NULL;
            switch (*p) {
            case 'n': cp = '\n'; break;
            case 't': cp = '\t'; break;
            case 'r': cp = '\r'; break;
            case 'b': cp = '\b'; break;
            case 'f': cp = '\f'; break;
            case 'u': {
                int i; uint32_t v = 0;
                if (end - p < 5) return NULL;
                for (i = 1; i <= 4; i++) {
                    int h = hexval(p[i]);
                    if (h < 0) return NULL;
                    v = (v << 4) | (uint32_t)h;
                }
                p += 4;
                if (v >= 0xD800 && v <= 0xDBFF && end - p >= 7 && p[1] == '\\' && p[2] == 'u') {
                    uint32_t lo = 0;
                    for (i = 3; i <= 6; i++) {
                        int h = hexval(p[i]);
                        if (h < 0) return NULL;
                        lo = (lo << 4) | (uint32_t)h;
                    }
                    if (lo >= 0xDC00 && lo <= 0xDFFF) {
                        v = 0x10000 + ((v - 0xD800) << 10) + (lo - 0xDC00);
                        p += 6;
                    }
                }
                cp = v;
                break;
            }
            default: cp = (unsigned char)*p; break; /* \" \\ \/ */
            }
            if (dst) pos = put_utf8(dst, cap, pos, cp);
            p++;
        } else {
            if (dst && pos + 1 < cap) dst[pos++] = (char)c;
            p++;
        }
    }
    if (p >= end) return NULL;
    if (dst && cap) dst[pos < cap ? pos : cap - 1] = 0;
    return p + 1;
}

/* Skips any JSON value (used for keys we do not care about). */
static const char *skip_value(const char *p, const char *end)
{
    int depth = 0;
    p = skip_ws(p, end);
    if (p >= end) return NULL;
    if (*p == '"') return parse_string(p, end, NULL, 0);
    while (p < end) {
        if (*p == '"') { p = parse_string(p, end, NULL, 0); if (!p) return NULL; continue; }
        if (*p == '{' || *p == '[') depth++;
        else if (*p == '}' || *p == ']') { if (depth == 0) return p; depth--; if (depth == 0) return p + 1; }
        else if (*p == ',' && depth == 0) return p;
        p++;
    }
    return depth == 0 ? p : NULL;
}

int manifest_parse(const char *json, size_t len, UpdateManifest *out)
{
    const char *p = json, *end = json + len;
    char key[32];
    int have = 0;
    enum { H_VER = 1, H_URL = 2, H_SHA = 4, H_SIZE = 8, H_SIG = 16 };

    memset(out, 0, sizeof(*out));
    p = skip_ws(p, end);
    if (p >= end || *p != '{') return -1;
    p++;

    for (;;) {
        p = skip_ws(p, end);
        if (p >= end) return -1;
        if (*p == '}') break;
        if (*p == ',') { p++; continue; }

        p = parse_string(p, end, key, sizeof(key));
        if (!p) return -1;
        p = skip_ws(p, end);
        if (p >= end || *p != ':') return -1;
        p = skip_ws(p + 1, end);
        if (p >= end) return -1;

        if (!strcmp(key, "version") || !strcmp(key, "cia_url") || !strcmp(key, "sha256") ||
            !strcmp(key, "notes") || !strcmp(key, "notes_en") || !strcmp(key, "sig")) {
            char *dst; size_t cap; int flag = 0;
            if (!strcmp(key, "version"))      { dst = out->version; cap = sizeof(out->version); flag = H_VER; }
            else if (!strcmp(key, "cia_url")) { dst = out->url;     cap = sizeof(out->url);     flag = H_URL; }
            else if (!strcmp(key, "sha256"))  { dst = out->sha256;  cap = sizeof(out->sha256);  flag = H_SHA; }
            else if (!strcmp(key, "sig"))     { dst = out->sig;     cap = sizeof(out->sig);     flag = H_SIG; }
            else if (!strcmp(key, "notes_en")) { dst = out->notes_en; cap = sizeof(out->notes_en); }
            else                              { dst = out->notes;   cap = sizeof(out->notes); }
            p = parse_string(p, end, dst, cap);
            if (!p) return -1;
            have |= flag;
        } else if (!strcmp(key, "size")) {
            char num[16]; size_t n = 0;
            while (p < end && isdigit((unsigned char)*p) && n < sizeof(num) - 1) num[n++] = *p++;
            num[n] = 0;
            if (n == 0) return -1;
            {
                unsigned long long v = strtoull(num, NULL, 10);
                if (v == 0 || v > 0x7FFFFFFFULL) return -1;
                out->size = (uint32_t)v;
            }
            have |= H_SIZE;
        } else {
            p = skip_value(p, end);
            if (!p) return -1;
        }
    }

    if (have != (H_VER | H_URL | H_SHA | H_SIZE | H_SIG)) return -2;

    /* field sanity */
    {
        size_t i;
        if (strlen(out->sha256) != 64) return -3;
        for (i = 0; i < 64; i++) {
            if (hexval(out->sha256[i]) < 0) return -3;
            out->sha256[i] = (char)tolower((unsigned char)out->sha256[i]);
        }
        if (strlen(out->sig) != 128) return -4;
        for (i = 0; i < 128; i++) if (hexval(out->sig[i]) < 0) return -4;
        if (strncmp(out->url, "https://", 8) != 0) return -5;
        if (out->version[0] == 0) return -6;
        for (i = 0; out->version[i]; i++)
            if (!isdigit((unsigned char)out->version[i]) && out->version[i] != '.') return -6;
    }
    return 0;
}

int manifest_verify(const UpdateManifest *m, const uint8_t pubkey[32])
{
    char msg[160];
    uint8_t sig[64];
    int i, n;

    for (i = 0; i < 64; i++) {
        int hi = hexval(m->sig[i * 2]), lo = hexval(m->sig[i * 2 + 1]);
        if (hi < 0 || lo < 0) return 0;
        sig[i] = (uint8_t)((hi << 4) | lo);
    }
    n = snprintf(msg, sizeof(msg), "hamdoku|%s|%s|%u", m->version, m->sha256, (unsigned)m->size);
    if (n <= 0 || (size_t)n >= sizeof(msg)) return 0;
    return ed25519_verify(sig, (const uint8_t *)msg, (size_t)n, pubkey);
}

int version_compare(const char *a, const char *b)
{
    int i;
    for (i = 0; i < 3; i++) {
        long x = 0, y = 0;
        if (*a) { x = strtol(a, (char **)&a, 10); if (*a == '.') a++; }
        if (*b) { y = strtol(b, (char **)&b, 10); if (*b == '.') b++; }
        if (x != y) return x > y ? 1 : -1;
    }
    return 0;
}

int pubkey_is_unset(const uint8_t pubkey[32])
{
    int i;
    for (i = 0; i < 32; i++) if (pubkey[i]) return 0;
    return 1;
}
