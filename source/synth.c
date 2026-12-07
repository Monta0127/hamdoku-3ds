#include "synth.h"
#include <math.h>
#include <string.h>

/* ------------------------------------------------------------------ helpers */

static uint32_t g_rng = 0x1234567u;

static float noise(void)
{
    g_rng ^= g_rng << 13;
    g_rng ^= g_rng >> 17;
    g_rng ^= g_rng << 5;
    return (float)(g_rng & 0xFFFF) / 32768.0f - 1.0f;
}

static float mtof(int midi) { return 440.0f * powf(2.0f, (float)(midi - 69) / 12.0f); }

static float tri(float ph) { return 4.0f * fabsf(ph - 0.5f) - 1.0f; }

static int16_t to16(float v)
{
    if (v > 1.0f) v = 1.0f;
    if (v < -1.0f) v = -1.0f;
    return (int16_t)(v * 32000.0f);
}

/* ------------------------------------------------------------------ background music */

/* 8 bars of 4/4 in eighth notes, C major: C - Am - F - G - C - Am - F - G */
#define BGM_EIGHTHS   64
#define BGM_EIGHTH_N  5000          /* samples per eighth note: about 132 BPM */

static const uint8_t LEAD[BGM_EIGHTHS] = {
    76, 79, 76, 72, 76, 79, 84, 79,
    81, 79, 76, 72, 69, 72, 76, 0,
    77, 81, 77, 72, 77, 81, 84, 81,
    79, 77, 74, 71, 74, 77, 79, 0,
    76, 79, 76, 72, 76, 79, 84, 79,
    81, 84, 81, 76, 72, 76, 81, 0,
    77, 81, 84, 81, 77, 72, 77, 0,
    79, 74, 71, 74, 79, 83, 79, 0,
};
static const uint8_t BASS_ROOT[8] = { 48, 45, 41, 43, 48, 45, 41, 43 };
static const uint8_t BASS_FIFTH[8] = { 55, 52, 48, 50, 55, 52, 48, 50 };

size_t synth_bgm(int16_t *out, size_t cap)
{
    const size_t total = (size_t)BGM_EIGHTHS * BGM_EIGHTH_N;
    if (!out) return total;
    if (cap < total) return 0;

    g_rng = 0x2468ACEu;
    float lphase = 0, bphase = 0, benv = 1.0f;
    int bass = 0;
    for (int e = 0; e < BGM_EIGHTHS; e++) {
        const int bar = e / 8, pos = e % 8;
        const int lead = LEAD[e];
        if (pos % 2 == 0) {                       /* a new bass note every quarter, root then fifth */
            bass = (pos % 4 == 0) ? BASS_ROOT[bar] : BASS_FIFTH[bar];
            bphase = 0;
            benv = 1.0f;
        }
        const float lf = lead ? mtof(lead) / SYNTH_RATE : 0, bf = mtof(bass) / SYNTH_RATE;
        float lenv = 1.0f;
        if (lead) lphase = 0;
        for (int t = 0; t < BGM_EIGHTH_N; t++) {
            float mix = 0;
            if (lead) {
                float a = t < 90 ? (float)t / 90.0f : 1.0f;                                      /* attack */
                float r = t > BGM_EIGHTH_N - 500 ? (float)(BGM_EIGHTH_N - t) / 500.0f : 1.0f;    /* release */
                float soft = (lphase < 0.25f ? 1.0f : -1.0f) * 0.45f + tri(lphase) * 0.55f;
                mix += soft * (0.30f + 0.70f * lenv) * a * r * 0.20f;
                lenv *= 0.99985f;
                lphase += lf;
                if (lphase >= 1.0f) lphase -= 1.0f;
            }
            {
                float a = (pos % 2 == 0 && t < 60) ? (float)t / 60.0f : 1.0f;
                float r = (pos % 2 == 1 && t > BGM_EIGHTH_N - 500) ? (float)(BGM_EIGHTH_N - t) / 500.0f : 1.0f;
                mix += tri(bphase) * (0.35f + 0.65f * benv) * a * r * 0.30f;
                benv *= 0.9998f;
                bphase += bf;
                if (bphase >= 1.0f) bphase -= 1.0f;
            }
            if (pos % 2 == 1 && t < 700)                              /* hi-hat on the off-beats */
                mix += noise() * 0.07f * (1.0f - (float)t / 700.0f);
            if ((pos == 0 || pos == 4) && t < 2200) {                 /* soft kick on beats 1 and 3 */
                float k = (float)t / SYNTH_RATE;
                mix += sinf(6.2831853f * (50.0f * k + 4.0f * (1.0f - expf(-k * 30.0f)))) *
                       0.26f * (1.0f - (float)t / 2200.0f);
            }
            out[(size_t)e * BGM_EIGHTH_N + (size_t)t] = to16(mix * 0.85f);
        }
    }
    return total;
}

/* ------------------------------------------------------------------ sound effects */

typedef enum { W_SINE, W_SQUARE, W_TRI } Wave;

/* adds a tone starting at sample `at`; the frequency glides from f0 to f1 */
static void tone(int16_t *out, size_t cap, size_t at, Wave w, float f0, float f1, float dur,
                 float amp, float decay)
{
    const size_t n = (size_t)(dur * SYNTH_RATE);
    float ph = 0, env = 1.0f;
    const float dec = expf(-decay / SYNTH_RATE);
    for (size_t i = 0; i < n && at + i < cap; i++) {
        float x = (float)i / (float)n;
        float f = f0 + (f1 - f0) * x;
        float a = i < 60 ? (float)i / 60.0f : 1.0f;
        float tail = n - i < 200 ? (float)(n - i) / 200.0f : 1.0f;
        float s = w == W_SINE ? sinf(6.2831853f * ph) : (w == W_SQUARE ? (ph < 0.5f ? 1.0f : -1.0f) : tri(ph));
        float v = (float)out[at + i] / 32000.0f + s * amp * env * a * tail;
        out[at + i] = to16(v);
        env *= dec;
        ph += f / SYNTH_RATE;
        if (ph >= 1.0f) ph -= 1.0f;
    }
}

static void burst(int16_t *out, size_t cap, size_t at, float dur, float amp)
{
    const size_t n = (size_t)(dur * SYNTH_RATE);
    float lp = 0;
    for (size_t i = 0; i < n && at + i < cap; i++) {
        lp += (noise() - lp) * 0.35f;
        float fade = i < 40 ? (float)i / 40.0f : 1.0f;
        float v = (float)out[at + i] / 32000.0f + lp * amp * fade * (1.0f - (float)i / (float)n);
        out[at + i] = to16(v);
    }
}

static size_t sfx_len(int id)
{
    static const float secs[SFX_COUNT] = {
        0.03f, 0.14f, 0.14f, 0.06f, 0.18f, 0.08f, 0.28f, 0.80f, 0.95f, 0.40f
    };
    return (size_t)(secs[id] * SYNTH_RATE);
}

size_t synth_sfx(int id, int16_t *out, size_t cap)
{
    if (id < 0 || id >= SFX_COUNT) return 0;
    const size_t n = sfx_len(id);
    if (!out) return n;
    if (cap < n) return 0;
    memset(out, 0, n * sizeof(int16_t));
    g_rng = 0x13579BDu + (uint32_t)id;
    const size_t ms = SYNTH_RATE / 1000;

    switch (id) {
    case SFX_MOVE:    tone(out, n, 0, W_SQUARE, 1100, 1100, 0.025f, 0.22f, 40); break;
    case SFX_SELECT:  tone(out, n, 0, W_SQUARE, 660, 660, 0.055f, 0.22f, 12);
                      tone(out, n, 55 * ms, W_SQUARE, 990, 990, 0.085f, 0.22f, 16); break;
    case SFX_BACK:    tone(out, n, 0, W_SQUARE, 660, 660, 0.055f, 0.2f, 12);
                      tone(out, n, 55 * ms, W_SQUARE, 440, 440, 0.085f, 0.2f, 16); break;
    case SFX_MARK:    tone(out, n, 0, W_TRI, 520, 380, 0.05f, 0.5f, 25); break;
    case SFX_PLACE:   tone(out, n, 0, W_SINE, 320, 900, 0.13f, 0.55f, 14);
                      tone(out, n, 70 * ms, W_SINE, 1500, 1800, 0.10f, 0.20f, 25); break;
    case SFX_ERASE:   tone(out, n, 0, W_TRI, 300, 140, 0.07f, 0.45f, 30);
                      burst(out, n, 0, 0.03f, 0.25f); break;
    case SFX_MISTAKE: tone(out, n, 0, W_SQUARE, 150, 120, 0.26f, 0.32f, 7);
                      tone(out, n, 0, W_SQUARE, 112, 90, 0.26f, 0.22f, 7); break;
    case SFX_FAIL:    tone(out, n, 0, W_TRI, 392, 380, 0.24f, 0.5f, 5);
                      tone(out, n, 230 * ms, W_TRI, 330, 320, 0.24f, 0.5f, 5);
                      tone(out, n, 460 * ms, W_TRI, 262, 200, 0.34f, 0.5f, 4);
                      tone(out, n, 460 * ms, W_SQUARE, 131, 100, 0.34f, 0.18f, 4); break;
    case SFX_CLEAR: {
        static const int arp[5] = { 72, 76, 79, 84, 88 };
        for (int i = 0; i < 5; i++) tone(out, n, (size_t)i * 90 * ms, W_SQUARE, mtof(arp[i]), mtof(arp[i]), 0.16f, 0.16f, 9);
        tone(out, n, 450 * ms, W_TRI, mtof(72), mtof(72), 0.5f, 0.30f, 4);
        tone(out, n, 450 * ms, W_TRI, mtof(76), mtof(76), 0.5f, 0.28f, 4);
        tone(out, n, 450 * ms, W_TRI, mtof(79), mtof(79), 0.5f, 0.26f, 4);
        break;
    }
    case SFX_HINT:    tone(out, n, 0, W_SINE, 1320, 1320, 0.40f, 0.42f, 8);
                      tone(out, n, 0, W_SINE, 1980, 1980, 0.30f, 0.20f, 11); break;
    }
    return n;
}
