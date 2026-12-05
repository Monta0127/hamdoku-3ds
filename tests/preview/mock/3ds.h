/* Minimal stand-in for libctru so the real UI code (source/main.c) can be
 * compiled on the PC and drawn to SVG by tests/preview. */
#ifndef MOCK_3DS_H
#define MOCK_3DS_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef uint8_t u8; typedef uint16_t u16; typedef uint32_t u32; typedef uint64_t u64;
typedef int32_t s32; typedef int32_t Result;
#define BIT(n) (1U << (n))
enum {
    KEY_A = BIT(0), KEY_B = BIT(1), KEY_SELECT = BIT(2), KEY_START = BIT(3),
    KEY_DRIGHT = BIT(4), KEY_DLEFT = BIT(5), KEY_DUP = BIT(6), KEY_DDOWN = BIT(7),
    KEY_R = BIT(8), KEY_L = BIT(9), KEY_X = BIT(10), KEY_Y = BIT(11), KEY_TOUCH = BIT(20),
    KEY_UP = KEY_DUP, KEY_DOWN = KEY_DDOWN, KEY_LEFT = KEY_DLEFT, KEY_RIGHT = KEY_DRIGHT
};
typedef struct { u16 px, py; } touchPosition;
typedef enum { MEDIATYPE_SD = 1 } FS_MediaType;

u64  osGetTime(void);
u64  svcGetSystemTick(void);
void osSetSpeedupEnable(bool e);
void hidScanInput(void);
u32  hidKeysDown(void);
u32  hidKeysHeld(void);
u32  hidKeysDownRepeat(void);
void hidTouchRead(touchPosition *p);
void hidSetRepeatParameters(u32 d, u32 i);
bool aptMainLoop(void);
void aptSetHomeAllowed(bool a);
void aptSetSleepAllowed(bool a);
void aptSetChainloader(u64 id, u8 media);
static inline bool envIsHomebrew(void) { return false; }
void gfxExit(void);
#endif
