#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../source/manifest.h"
#include "../source/pubkey.h"

static int fails = 0;
#define CHECK(c, ...) do { if (!(c)) { printf("FAIL: "); printf(__VA_ARGS__); printf("\n"); fails++; } } while (0)

static char *slurp(const char *path, size_t *len)
{
    FILE *f = fopen(path, "rb");
    char *b;
    long n;
    if (!f) return NULL;
    fseek(f, 0, SEEK_END); n = ftell(f); fseek(f, 0, SEEK_SET);
    b = malloc((size_t)n + 1);
    if (fread(b, 1, (size_t)n, f) != (size_t)n) { fclose(f); free(b); return NULL; }
    b[n] = 0; fclose(f); *len = (size_t)n;
    return b;
}

int main(int argc, char **argv)
{
    size_t len;
    char *json;
    UpdateManifest m;
    int rc;

    /* version compare */
    CHECK(version_compare("1.0.1", "1.0.0") > 0, "1.0.1 > 1.0.0");
    CHECK(version_compare("1.0.0", "1.0.0") == 0, "equal");
    CHECK(version_compare("1.0", "1.0.0") == 0, "1.0 == 1.0.0");
    CHECK(version_compare("1.10.0", "1.9.9") > 0, "1.10.0 > 1.9.9");
    CHECK(version_compare("0.9.9", "1.0.0") < 0, "0.9.9 < 1.0.0");
    CHECK(version_compare("2", "1.9.9") > 0, "2 > 1.9.9");

    CHECK(!pubkey_is_unset(UPDATE_PUBKEY), "pubkey should be set");

    if (argc < 2) { printf("usage: test_manifest update.json\n"); return 2; }
    json = slurp(argv[1], &len);
    CHECK(json != NULL, "cannot read %s", argv[1]);
    if (!json) return 1;

    rc = manifest_parse(json, len, &m);
    CHECK(rc == 0, "parse rc=%d", rc);
    CHECK(!strcmp(m.version, "9.9.9"), "version '%s'", m.version);
    CHECK(m.size == 1234567, "size %u", (unsigned)m.size);
    CHECK(strstr(m.notes, "ハム") != NULL, "notes utf8 '%s'", m.notes);
    CHECK(strchr(m.notes, '\n') != NULL, "notes newline");
    CHECK(!strncmp(m.notes_en, "More hamsters", 13) && strchr(m.notes_en, '\n'), "notes_en '%s'", m.notes_en);
    CHECK(manifest_verify(&m, UPDATE_PUBKEY) == 1, "valid manifest rejected");

    /* tampering */
    {
        UpdateManifest t = m;
        strcpy(t.version, "9.9.8");
        CHECK(manifest_verify(&t, UPDATE_PUBKEY) == 0, "tampered version accepted");
        t = m; t.size++;
        CHECK(manifest_verify(&t, UPDATE_PUBKEY) == 0, "tampered size accepted");
        t = m; t.sha256[0] = (t.sha256[0] == 'a') ? 'b' : 'a';
        CHECK(manifest_verify(&t, UPDATE_PUBKEY) == 0, "tampered sha accepted");
        t = m; t.sig[10] = (t.sig[10] == 'a') ? 'b' : 'a';
        CHECK(manifest_verify(&t, UPDATE_PUBKEY) == 0, "tampered sig accepted");
        t = m;
        {
            uint8_t other[32];
            memcpy(other, UPDATE_PUBKEY, 32); other[0] ^= 1;
            CHECK(manifest_verify(&t, other) == 0, "other key accepted");
        }
    }

    /* malformed inputs must be rejected, not crash */
    CHECK(manifest_parse("", 0, &m) != 0, "empty");
    CHECK(manifest_parse("[]", 2, &m) != 0, "array");
    CHECK(manifest_parse("{\"version\":\"1.0.0\"}", 19, &m) != 0, "missing fields");
    CHECK(manifest_parse("{\"version\":\"1.0.0", 16, &m) != 0, "truncated");
    {
        const char *bad = "{\"version\":\"1.0.0\",\"cia_url\":\"http://x/y.cia\",\"sha256\":\"00\",\"size\":1,\"sig\":\"00\"}";
        CHECK(manifest_parse(bad, strlen(bad), &m) != 0, "bad hash/sig/url");
    }
    /* unknown keys with nested values are skipped */
    {
        char *dup = malloc(len + 100);
        const char *extra = "{\"extra\":{\"a\":[1,2,{\"b\":\"}\"}],\"version\":\"0.0.1\"},";
        memcpy(dup, extra, strlen(extra));
        memcpy(dup + strlen(extra), json + 1, len - 1);
        rc = manifest_parse(dup, strlen(extra) + len - 1, &m);
        CHECK(rc == 0 && !strcmp(m.version, "9.9.9"), "nested skip rc=%d version=%s", rc, m.version);
        free(dup);
    }

    free(json);
    if (fails) { printf("%d failure(s)\n", fails); return 1; }
    printf("manifest tests passed\n");
    return 0;
}
