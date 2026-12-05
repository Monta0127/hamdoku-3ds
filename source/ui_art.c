/* Hamdoku art: hamster faces, board pieces and widgets built only from the
 * primitives in ui.c (so they can also be drawn by the PC preview). */
#include "ui.h"
#include <math.h>

void ui_round_rect(float x, float y, float w, float h, float r, Color c)
{
    if (r * 2 > w) r = w / 2;
    if (r * 2 > h) r = h / 2;
    ui_rect(x + r, y, w - 2 * r, h, c);
    ui_rect(x, y + r, r, h - 2 * r, c);
    ui_rect(x + w - r, y + r, r, h - 2 * r, c);
    ui_circle(x + r, y + r, r, c);
    ui_circle(x + w - r, y + r, r, c);
    ui_circle(x + r, y + h - r, r, c);
    ui_circle(x + w - r, y + h - r, r, c);
}


void ui_progress(float x, float y, float w, float h, float t, Color bg, Color fg)
{
    if (t < 0) t = 0;
    if (t > 1) t = 1;
    ui_round_rect(x, y, w, h, h / 2, bg);
    if (t > 0.001f) {
        float fw = w * t;
        if (fw < h) fw = h;
        ui_round_rect(x, y, fw, h, h / 2, fg);
    }
}


/* UTF-8 aware wrapping with an approximate advance (CJK = 1 em, ASCII = 0.6 em). */
float ui_text_wrapped(const char *s, float x, float y_top, float w, float scale, Color c)
{
    const float em = 30.0f * scale;
    const float line_h = em * 1.15f;
    char line[160];
    size_t n = 0;
    float used = 0, y = y_top;
    const unsigned char *p = (const unsigned char *)s;

    while (*p) {
        size_t len = 1;
        float adv;
        if (*p == '\n') {
            line[n] = 0;
            ui_text(line, x, y + line_h / 2, scale, c, UI_LEFT);
            y += line_h; n = 0; used = 0; p++;
            continue;
        }
        if (*p >= 0xF0) len = 4;
        else if (*p >= 0xE0) len = 3;
        else if (*p >= 0xC0) len = 2;
        adv = (len == 1) ? em * 0.6f : em;
        if (used + adv > w || n + len >= sizeof(line)) {
            line[n] = 0;
            ui_text(line, x, y + line_h / 2, scale, c, UI_LEFT);
            y += line_h; n = 0; used = 0;
        }
        for (size_t i = 0; i < len && p[i]; i++) line[n++] = (char)p[i];
        used += adv;
        p += len;
    }
    if (n) {
        line[n] = 0;
        ui_text(line, x, y + line_h / 2, scale, c, UI_LEFT);
        y += line_h;
    }
    return y - y_top;
}


/* ------------------------------------------------------------ hamster */

void ui_sunflower_seed(float cx, float cy, float s)
{
    ui_ellipse(cx, cy, s * 1.0f, s * 1.7f, RGB(70, 60, 55));
    ui_ellipse(cx, cy, s * 0.62f, s * 1.45f, RGB(238, 232, 220));
    ui_line(cx, cy - s * 0.65f, cx, cy + s * 0.65f, 1.0f, RGB(70, 60, 55));
}

void ui_hamster(float cx, float cy, float u, int mood, int frame)
{
    const Color fur = RGB(244, 169, 80);
    const Color furDark = RGB(214, 133, 52);
    const Color cream = RGB(255, 244, 226);
    const Color ink = RGB(60, 40, 30);
    const bool blink = (frame % 200) > 192;
    const float bob = sinf((float)frame * 0.05f) * u * 0.03f;
    cy += bob;

    /* ears */
    ui_circle(cx - u * 0.72f, cy - u * 0.66f, u * 0.32f, furDark);
    ui_circle(cx + u * 0.72f, cy - u * 0.66f, u * 0.32f, furDark);
    ui_circle(cx - u * 0.72f, cy - u * 0.66f, u * 0.19f, COL_PINK);
    ui_circle(cx + u * 0.72f, cy - u * 0.66f, u * 0.19f, COL_PINK);

    /* head */
    ui_ellipse(cx, cy, u * 2.5f, u * 2.15f, fur);
    /* forehead stripe */
    ui_ellipse(cx, cy - u * 0.62f, u * 0.5f, u * 0.5f, furDark);
    /* muzzle */
    ui_ellipse(cx, cy + u * 0.38f, u * 1.75f, u * 1.15f, cream);

    /* cheeks */
    ui_circle(cx - u * 0.92f, cy + u * 0.3f, u * 0.26f, RGBA(255, 130, 140, 190));
    ui_circle(cx + u * 0.92f, cy + u * 0.3f, u * 0.26f, RGBA(255, 130, 140, 190));

    /* eyes */
    const float ex = u * 0.55f, ey = cy - u * 0.1f;
    if (mood == MOOD_HAPPY) {
        for (int s = -1; s <= 1; s += 2) {
            float x = cx + s * ex;
            ui_line(x - u * 0.17f, ey + u * 0.08f, x, ey - u * 0.1f, 2.5f, ink);
            ui_line(x, ey - u * 0.1f, x + u * 0.17f, ey + u * 0.08f, 2.5f, ink);
        }
    } else if (mood == MOOD_SLEEP || blink) {
        for (int s = -1; s <= 1; s += 2) {
            float x = cx + s * ex;
            ui_line(x - u * 0.16f, ey, x + u * 0.16f, ey, 2.5f, ink);
        }
    } else {
        for (int s = -1; s <= 1; s += 2) {
            float x = cx + s * ex;
            ui_circle(x, ey, u * 0.15f, ink);
            ui_circle(x - u * 0.05f, ey - u * 0.05f, u * 0.055f, COL_WHITE);
        }
        if (mood == MOOD_WORRY) {
            /* worried brows + sweat drop */
            ui_line(cx - ex - u * 0.2f, ey - u * 0.3f, cx - ex + u * 0.15f, ey - u * 0.38f, 2.0f, ink);
            ui_line(cx + ex + u * 0.2f, ey - u * 0.3f, cx + ex - u * 0.15f, ey - u * 0.38f, 2.0f, ink);
            ui_ellipse(cx + u * 1.05f, cy - u * 0.5f, u * 0.2f, u * 0.3f, RGB(120, 190, 235));
        }
    }

    /* nose + mouth */
    ui_ellipse(cx, cy + u * 0.18f, u * 0.2f, u * 0.14f, RGB(255, 110, 130));
    if (mood == MOOD_HAPPY) {
        ui_ellipse(cx, cy + u * 0.5f, u * 0.34f, u * 0.28f, RGB(190, 70, 80));
        ui_ellipse(cx, cy + u * 0.43f, u * 0.34f, u * 0.17f, cream);
    } else if (mood == MOOD_WORRY) {
        ui_line(cx - u * 0.14f, cy + u * 0.42f, cx + u * 0.14f, cy + u * 0.42f, 2.0f, ink);
    } else {
        ui_line(cx, cy + u * 0.27f, cx - u * 0.13f, cy + u * 0.4f, 2.0f, ink);
        ui_line(cx, cy + u * 0.27f, cx + u * 0.13f, cy + u * 0.4f, 2.0f, ink);
    }

    /* whiskers */
    for (int s = -1; s <= 1; s += 2) {
        ui_line(cx + s * u * 0.95f, cy + u * 0.14f, cx + s * u * 1.5f, cy + u * 0.02f, 1.5f, furDark);
        ui_line(cx + s * u * 0.95f, cy + u * 0.3f, cx + s * u * 1.5f, cy + u * 0.34f, 1.5f, furDark);
    }
}


/* ------------------------------------------------------------ board pieces */

Color ui_region_color(int g)
{
    /* C2D_Color32() is a function in C, so spell the packed value out for the table */
#define PAL(r, g, b) ((Color)(r) | ((Color)(g) << 8) | ((Color)(b) << 16) | 0xFF000000u)
    static const Color pal[10] = {
        PAL(255, 173, 173), PAL(255, 214, 165), PAL(253, 255, 182), PAL(202, 255, 191),
        PAL(155, 246, 255), PAL(160, 196, 255), PAL(189, 178, 255), PAL(255, 198, 255),
        PAL(222, 203, 170), PAL(205, 205, 205),
    };
#undef PAL
    return pal[(g < 0 ? 0 : g) % 10];
}

void ui_cross(float cx, float cy, float s, float thick, Color c)
{
    ui_line(cx - s, cy - s, cx + s, cy + s, thick, c);
    ui_line(cx - s, cy + s, cx + s, cy - s, thick, c);
}

/* the hamster that takes the place of the "queen" */
void ui_hamster_icon(float cx, float cy, float cell, bool bad)
{
    const float u = cell * 0.30f;
    const Color fur = RGB(244, 169, 80);
    const Color furDark = RGB(214, 133, 52);
    const Color cream = RGB(255, 244, 226);
    const Color ink = RGB(60, 40, 30);

    if (bad) ui_circle(cx, cy + u * 0.05f, cell * 0.5f, RGBA(255, 60, 60, 235));

    ui_circle(cx - u * 0.72f, cy - u * 0.66f, u * 0.32f, furDark);
    ui_circle(cx + u * 0.72f, cy - u * 0.66f, u * 0.32f, furDark);
    ui_ellipse(cx, cy + u * 0.05f, u * 2.5f, u * 2.15f, fur);
    ui_ellipse(cx, cy + u * 0.42f, u * 1.75f, u * 1.1f, cream);
    ui_circle(cx - u * 0.9f, cy + u * 0.32f, u * 0.25f, RGBA(255, 120, 135, 200));
    ui_circle(cx + u * 0.9f, cy + u * 0.32f, u * 0.25f, RGBA(255, 120, 135, 200));
    ui_circle(cx - u * 0.52f, cy - u * 0.02f, u * 0.17f, ink);
    ui_circle(cx + u * 0.52f, cy - u * 0.02f, u * 0.17f, ink);
    ui_ellipse(cx, cy + u * 0.26f, u * 0.22f, u * 0.15f, RGB(255, 110, 130));
}
