/* The synthesised sounds: right length, audible, no clipping, silent at the ends (so the music loops cleanly). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../source/synth.h"

static int fails = 0;
#define CHECK(c, ...) do { if (!(c)) { printf("FAIL: "); printf(__VA_ARGS__); printf("\n"); fails++; } } while (0)

static void check(const char *name, const int16_t *s, size_t n, int tail)
{
    int peak = 0;
    size_t hot = 0;
    for (size_t i = 0; i < n; i++) {
        int a = abs(s[i]);
        if (a > peak) peak = a;
        if (a >= 31000) hot++;
    }
    CHECK(peak > 2500, "%s is too quiet (peak %d)", name, peak);
    CHECK(hot * 1000 < n + 1000, "%s clips (%zu hot samples of %zu)", name, hot, n);
    (void)tail;
    CHECK(abs(s[0]) < 700, "%s does not start silent (first sample %d)", name, s[0]);
    CHECK(abs(s[n - 1]) < 700, "%s does not end silent (last sample %d)", name, s[n - 1]);
    CHECK(abs(s[n - 1] - s[0]) < 1500, "%s: click when it loops", name);
}

int main(void)
{
    size_t n = synth_bgm(NULL, 0);
    CHECK(n > (size_t)SYNTH_RATE * 8 && n < (size_t)SYNTH_RATE * 40, "bgm length %zu", n);
    int16_t *bgm = malloc(n * sizeof(int16_t));
    CHECK(synth_bgm(bgm, n - 1) == 0, "too small a buffer must be refused");
    CHECK(synth_bgm(bgm, n) == n, "bgm render");
    check("bgm", bgm, n, 16);
    int16_t *again = malloc(n * sizeof(int16_t));
    synth_bgm(again, n);
    CHECK(!memcmp(bgm, again, n * sizeof(int16_t)), "bgm is deterministic");
    free(bgm); free(again);

    for (int id = 0; id < SFX_COUNT; id++) {
        size_t m = synth_sfx(id, NULL, 0);
        CHECK(m > 100 && m < (size_t)SYNTH_RATE * 2, "sfx %d length %zu", id, m);
        int16_t *s = malloc(m * sizeof(int16_t));
        CHECK(synth_sfx(id, s, m) == m, "sfx %d render", id);
        char name[16];
        snprintf(name, sizeof(name), "sfx %d", id);
        check(name, s, m, 4);
        free(s);
    }
    CHECK(synth_sfx(-1, NULL, 0) == 0 && synth_sfx(SFX_COUNT, NULL, 0) == 0, "bad ids");

    if (fails) { printf("%d failure(s)\n", fails); return 1; }
    printf("synth tests passed\n");
    return 0;
}
