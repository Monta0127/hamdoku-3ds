#ifndef HAMDOKU_AUDIO_H
#define HAMDOKU_AUDIO_H

#include <stdbool.h>

/* Background music and sound effects through the 3DS DSP (ndsp). The sounds are synthesised
 * at start-up (synth.c). The DSP needs its firmware dump at sdmc:/3ds/dspfirm.cdc; without it
 * audio_init() fails and everything below does nothing. */

bool audio_init(void);
void audio_exit(void);
bool audio_available(void);
const char *audio_status(void);      /* short reason when it is not available */

void audio_set_bgm(bool on);
void audio_set_sfx(bool on);
void audio_play(int sfx);            /* SfxId from synth.h */

#endif
