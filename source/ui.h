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

/* Colour themes (Settings): normal, cocoa, midnight. The COL_* names read the active theme. */
enum { THEME_NORMAL = 0, THEME_COCOA, THEME_MIDNIGHT, THEME_COUNT };

typedef struct {
    Color bg, bg_dark, cell, line_bold, text, text_soft, text_off, wrong, toast;
    Color btn, btn_side, btn_alt, btn_off, btn_off_side, green, green_dk, pink, red_btn;
    uint8_t board_r, board_g, board_b;      /* frame and lines of the board */
} Theme;

extern const Theme *g_theme;
void ui_set_theme(int theme);                /* 0 .. THEME_COUNT - 1 */
const Theme *ui_theme(int theme);            /* a theme's colours (for the preview swatches) */

#define COL_BG          (g_theme->bg)
#define COL_BG_DARK     (g_theme->bg_dark)
#define COL_CELL        (g_theme->cell)
#define COL_LINE_BOLD   (g_theme->line_bold)
#define COL_TEXT        (g_theme->text)
#define COL_TEXT_SOFT   (g_theme->text_soft)
#define COL_TEXT_OFF    (g_theme->text_off)
#define COL_WRONG       (g_theme->wrong)
#define COL_TOAST       (g_theme->toast)    /* message bar: always dark, white text on it */
#define COL_BTN         (g_theme->btn)
#define COL_BTN_SIDE    (g_theme->btn_side)
#define COL_BTN_ALT     (g_theme->btn_alt)
#define COL_BTN_OFF     (g_theme->btn_off)
#define COL_BTN_OFF_SIDE (g_theme->btn_off_side)
#define COL_GREEN       (g_theme->green)
#define COL_GREEN_DK    (g_theme->green_dk)
#define COL_PINK        (g_theme->pink)
#define COL_RED_BTN     (g_theme->red_btn)
#define COL_BOARD       RGB(g_theme->board_r, g_theme->board_g, g_theme->board_b)
#define BOARD_A(a)      RGBA(g_theme->board_r, g_theme->board_g, g_theme->board_b, (a))
#define COL_WHITE       RGB(255, 255, 255)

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
