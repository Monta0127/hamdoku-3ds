/* PC backend for ui.h: draws into SVG instead of the 3DS GPU (approximate text metrics). */
#include "../../source/ui.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static char  *buf;
static size_t len, cap;
static int    W, H;
static float  em_scale = 28.0f;   /* px per text scale 1.0 (approximation of the 3DS system font) */

static void put(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
#include <stdarg.h>
static void put(const char *fmt, ...)
{
    char tmp[2048];
    va_list ap; va_start(ap, fmt);
    int n = vsnprintf(tmp, sizeof(tmp), fmt, ap);
    va_end(ap);
    if (len + (size_t)n + 1 > cap) { cap = (len + (size_t)n + 1) * 2; buf = realloc(buf, cap); }
    memcpy(buf + len, tmp, (size_t)n + 1);
    len += (size_t)n;
}

static void begin(int w, int h, Color c)
{
    W = w; H = h; len = 0;
    put("<svg xmlns='http://www.w3.org/2000/svg' width='%d' height='%d' viewBox='0 0 %d %d'>\n", w * 2, h * 2, w, h);
    put("<rect width='%d' height='%d' fill='rgb(%u,%u,%u)'/>\n", w, h, c & 255, (c >> 8) & 255, (c >> 16) & 255);
}

void mock_save(const char *path)
{
    put("</svg>\n");
    FILE *f = fopen(path, "w");
    if (f) { fwrite(buf, 1, len, f); fclose(f); }
    len = 0;
}

#define RGBA_FMT "fill='rgb(%u,%u,%u)' fill-opacity='%.3f'"
#define RGBA_ARGS(c) (c) & 255, ((c) >> 8) & 255, ((c) >> 16) & 255, (((c) >> 24) & 255) / 255.0

bool ui_init(void) { return true; }
void ui_exit(void) {}
void ui_begin_frame(void) {}
void ui_end_frame(void) {}
void ui_target_top(Color c) { begin(400, 240, c); }
void ui_target_bottom(Color c) { begin(320, 240, c); }

void ui_rect(float x, float y, float w, float h, Color c)
{ put("<rect x='%.2f' y='%.2f' width='%.2f' height='%.2f' " RGBA_FMT "/>\n", x, y, w, h, RGBA_ARGS(c)); }

void ui_circle(float cx, float cy, float r, Color c)
{ put("<circle cx='%.2f' cy='%.2f' r='%.2f' " RGBA_FMT "/>\n", cx, cy, r, RGBA_ARGS(c)); }

void ui_ellipse(float cx, float cy, float w, float h, Color c)
{ put("<ellipse cx='%.2f' cy='%.2f' rx='%.2f' ry='%.2f' " RGBA_FMT "/>\n", cx, cy, w / 2, h / 2, RGBA_ARGS(c)); }

void ui_line(float x0, float y0, float x1, float y1, float t, Color c)
{
    put("<line x1='%.2f' y1='%.2f' x2='%.2f' y2='%.2f' stroke-width='%.2f' stroke-linecap='round' "
        "stroke='rgb(%u,%u,%u)' stroke-opacity='%.3f'/>\n", x0, y0, x1, y1, t,
        c & 255, (c >> 8) & 255, (c >> 16) & 255, ((c >> 24) & 255) / 255.0);
}

float ui_text_width(const char *s, float scale)
{
    float w = 0;
    for (const unsigned char *p = (const unsigned char *)s; *p;) {
        int n = *p >= 0xF0 ? 4 : *p >= 0xE0 ? 3 : *p >= 0xC0 ? 2 : 1;
        w += n == 1 ? 0.55f : 1.0f;
        p += n;
    }
    return w * em_scale * scale;
}

void ui_text(const char *s, float x, float y, float scale, Color c, int align)
{
    if (!s || !*s) return;
    const char *anchor = align == UI_CENTER ? "middle" : (align == UI_RIGHT ? "end" : "start");
    put("<text x='%.2f' y='%.2f' font-size='%.2f' text-anchor='%s' dominant-baseline='central' "
        "font-family='Hiragino Sans, Hiragino Kaku Gothic ProN, sans-serif' font-weight='600' "
        "fill='rgb(%u,%u,%u)' fill-opacity='%.3f'>", x, y, em_scale * scale, anchor,
        c & 255, (c >> 8) & 255, (c >> 16) & 255, ((c >> 24) & 255) / 255.0);
    for (const char *p = s; *p; p++) {
        if (*p == '<') put("&lt;"); else if (*p == '&') put("&amp;"); else put("%c", *p);
    }
    put("</text>\n");
}
