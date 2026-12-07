#ifndef HAMDOKU_SYNTH_H
#define HAMDOKU_SYNTH_H

/* Procedural sound: the background music and the sound effects are synthesised at start-up
 * (mono, 16-bit, SYNTH_RATE Hz), so the app carries no audio files. Plain C, no 3DS calls. */

#include <stddef.h>
#include <stdint.h>

#define SYNTH_RATE 22050

typedef enum {
    SFX_MOVE = 0,   /* cursor moves in a menu */
    SFX_SELECT,     /* button pressed */
    SFX_BACK,
    SFX_MARK,       /* a x is placed */
    SFX_PLACE,      /* a hamster is placed */
    SFX_ERASE,      /* a cell is cleared */
    SFX_MISTAKE,
    SFX_FAIL,       /* disqualified */
    SFX_CLEAR,      /* puzzle solved */
    SFX_HINT,
    SFX_COUNT
} SfxId;

/* Both return the length in samples. With out == NULL they only report the length;
 * otherwise they write at most cap samples (and return 0 if cap is too small). */
size_t synth_bgm(int16_t *out, size_t cap);
size_t synth_sfx(int id, int16_t *out, size_t cap);

#endif
