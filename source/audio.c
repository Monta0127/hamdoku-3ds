#include "audio.h"
#include "synth.h"

#include <3ds.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SFX_CHANNELS 4          /* channel 0 is the music, 1..SFX_CHANNELS the effects */
#define BGM_VOLUME   0.30f
#define SFX_VOLUME   0.80f

static bool        g_ok;
static char        g_status[48] = "not started";
static bool        g_bgm_on, g_sfx_on;
static int16_t    *g_bgm;
static size_t      g_bgm_n;
static int16_t    *g_sfx[SFX_COUNT];
static size_t      g_sfx_n[SFX_COUNT];
static ndspWaveBuf g_bgm_wb;
static ndspWaveBuf g_sfx_wb[SFX_CHANNELS];
static int         g_next;

static void setup_channel(int ch, float volume)
{
    float mix[12];
    memset(mix, 0, sizeof(mix));
    mix[0] = mix[1] = volume;
    ndspChnReset(ch);
    ndspChnSetInterp(ch, NDSP_INTERP_LINEAR);
    ndspChnSetRate(ch, (float)SYNTH_RATE);
    ndspChnSetFormat(ch, NDSP_FORMAT_MONO_PCM16);
    ndspChnSetMix(ch, mix);
}

static void bgm_start(void)
{
    if (!g_ok || !g_bgm || ndspChnIsPlaying(0)) return;
    memset(&g_bgm_wb, 0, sizeof(g_bgm_wb));
    g_bgm_wb.data_vaddr = g_bgm;
    g_bgm_wb.nsamples = (u32)g_bgm_n;
    g_bgm_wb.looping = true;
    ndspChnWaveBufAdd(0, &g_bgm_wb);
}

bool audio_init(void)
{
    Result rc = ndspInit();
    if (R_FAILED(rc)) {
        snprintf(g_status, sizeof(g_status), "ndspInit 0x%08lX", (unsigned long)rc);
        return false;
    }
    ndspSetOutputMode(NDSP_OUTPUT_STEREO);

    g_bgm_n = synth_bgm(NULL, 0);
    g_bgm = linearAlloc(g_bgm_n * sizeof(int16_t));
    if (!g_bgm) {
        ndspExit();
        snprintf(g_status, sizeof(g_status), "out of memory");
        return false;
    }
    synth_bgm(g_bgm, g_bgm_n);
    DSP_FlushDataCache(g_bgm, g_bgm_n * sizeof(int16_t));

    for (int i = 0; i < SFX_COUNT; i++) {
        g_sfx_n[i] = synth_sfx(i, NULL, 0);
        g_sfx[i] = linearAlloc(g_sfx_n[i] * sizeof(int16_t));
        if (!g_sfx[i]) { g_sfx_n[i] = 0; continue; }
        synth_sfx(i, g_sfx[i], g_sfx_n[i]);
        DSP_FlushDataCache(g_sfx[i], g_sfx_n[i] * sizeof(int16_t));
    }

    setup_channel(0, BGM_VOLUME);
    for (int c = 1; c <= SFX_CHANNELS; c++) setup_channel(c, SFX_VOLUME);
    g_ok = true;
    snprintf(g_status, sizeof(g_status), "ok");
    if (g_bgm_on) bgm_start();
    return true;
}

void audio_exit(void)
{
    if (!g_ok) return;
    for (int c = 0; c <= SFX_CHANNELS; c++) ndspChnWaveBufClear(c);
    ndspExit();
    g_ok = false;
    linearFree(g_bgm);
    g_bgm = NULL;
    for (int i = 0; i < SFX_COUNT; i++) { linearFree(g_sfx[i]); g_sfx[i] = NULL; }
}

bool audio_available(void) { return g_ok; }
const char *audio_status(void) { return g_status; }

void audio_set_bgm(bool on)
{
    g_bgm_on = on;
    if (!g_ok) return;
    if (on) bgm_start();
    else ndspChnWaveBufClear(0);
}

void audio_set_sfx(bool on) { g_sfx_on = on; }

void audio_play(int id)
{
    if (!g_ok || !g_sfx_on || id < 0 || id >= SFX_COUNT || !g_sfx[id]) return;
    int slot = -1;
    for (int i = 0; i < SFX_CHANNELS; i++)
        if (!ndspChnIsPlaying(1 + i)) { slot = i; break; }
    if (slot < 0) slot = g_next++ % SFX_CHANNELS;     /* all busy: take over the oldest */
    ndspChnWaveBufClear(1 + slot);
    memset(&g_sfx_wb[slot], 0, sizeof(g_sfx_wb[slot]));
    g_sfx_wb[slot].data_vaddr = g_sfx[id];
    g_sfx_wb[slot].nsamples = (u32)g_sfx_n[id];
    ndspChnWaveBufAdd(1 + slot, &g_sfx_wb[slot]);
}
