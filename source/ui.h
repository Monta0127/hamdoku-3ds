#ifndef HAMDOKU_UI_H
#define HAMDOKU_UI_H

#include <3ds.h>
#include <citro2d.h>
#include <stdbool.h>
#include <stdint.h>

#define SCREEN_H     240
#define TOP_W        400
#define BOTTOM_W     320

typedef uint32_t Color;
#define RGB(r, g, b)     C2D_Color32((r), (g), (b), 255)
#define RGBA(r, g, b, a) C2D_Color32((r), (g), (b), (a))

/* palette: warm hamster colours */
#define COL_BG        RGB(255, 244, 220)
#define COL_BG_DARK   RGB(244, 226, 190)
#define COL_CELL      RGB(255, 252, 245)
#define COL_PEER      RGB(255, 240, 196)
#define COL_SAME      RGB(255, 205, 140)
#define COL_SEL       RGB(255, 196, 70)
#define COL_FLASH     RGB(255, 170, 170)
#define COL_LINE      RGB(214, 190, 160)
#define COL_LINE_BOLD RGB(110, 70, 40)
#define COL_TEXT      RGB(92, 58, 33)
#define COL_TEXT_SOFT RGB(150, 112, 80)
#define COL_GIVEN     RGB(92, 58, 33)
#define COL_PLAYER    RGB(28, 112, 170)
#define COL_WRONG     RGB(214, 48, 49)
#define COL_NOTE      RGB(120, 120, 130)
#define COL_BTN       RGB(244, 169, 80)
#define COL_BTN_SIDE  RGB(196, 120, 40)
#define COL_BTN_ALT   RGB(255, 214, 140)
#define COL_BTN_OFF   RGB(210, 200, 188)
#define COL_GREEN     RGB(127, 176, 105)
#define COL_GREEN_DK  RGB(86, 130, 70)
#define COL_PINK      RGB(255, 154, 162)
#define COL_WHITE     RGB(255, 255, 255)

enum { UI_LEFT = 0, UI_CENTER = 1, UI_RIGHT = 2 };
enum { MOOD_NORMAL = 0, MOOD_HAPPY, MOOD_WORRY, MOOD_SLEEP };

bool ui_init(void);
void ui_exit(void);

void ui_begin_frame(void);
void ui_end_frame(void);
void ui_target_top(Color clear);
void ui_target_bottom(Color clear);

void ui_rect(float x, float y, float w, float h, Color c);
void ui_round_rect(float x, float y, float w, float h, float r, Color c);
void ui_circle(float cx, float cy, float r, Color c);
void ui_ellipse(float cx, float cy, float w, float h, Color c);
void ui_line(float x0, float y0, float x1, float y1, float thick, Color c);

/* y is the vertical centre of the text */
void  ui_text(const char *s, float x, float y, float scale, Color c, int align);
float ui_text_width(const char *s, float scale);
/* multi-line text with automatic wrapping inside width w; returns used height */
float ui_text_wrapped(const char *s, float x, float y_top, float w, float scale, Color c);

void ui_progress(float x, float y, float w, float h, float t, Color bg, Color fg);
void ui_hamster(float cx, float cy, float u, int mood, int frame);
void ui_sunflower_seed(float cx, float cy, float s);

/* Meowdoku-style board pieces */
Color ui_region_color(int g);                       /* pastel colour of region g (0..9) */
void  ui_hamster_icon(float cx, float cy, float cell, bool bad);
void  ui_cross(float cx, float cy, float s, float thick, Color c);

#endif
