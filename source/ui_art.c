/* Hamdoku art: hamster faces, board pieces and widgets built only from the
 * primitives in ui.c. */
#include "ui.h"
#include <string.h>
#include <math.h>

/* ------------------------------------------------------------ themes */

static Theme g_themes[THEME_COUNT];
const Theme *g_theme = &g_themes[THEME_NORMAL];
static bool g_themes_ready;

static void themes_build(void)
{
    Theme *t;

    t = &g_themes[THEME_NORMAL];                 /* warm hamster colours */
    t->bg = RGB(255, 244, 220);   t->bg_dark = RGB(244, 226, 190);  t->cell = RGB(255, 252, 245);
    t->line_bold = RGB(110, 70, 40);
    t->text = RGB(92, 58, 33);    t->text_soft = RGB(150, 112, 80); t->text_off = RGB(140, 130, 120);
    t->wrong = RGB(214, 48, 49);  t->toast = RGB(92, 58, 33);
    t->btn = RGB(244, 169, 80);   t->btn_side = RGB(196, 120, 40);  t->btn_alt = RGB(255, 214, 140);
    t->btn_off = RGB(210, 200, 188); t->btn_off_side = RGB(180, 170, 158);
    t->green = RGB(127, 176, 105); t->green_dk = RGB(86, 130, 70);
    t->pink = RGB(255, 154, 162); t->red_btn = RGB(226, 120, 90);
    t->board_r = 70; t->board_g = 46; t->board_b = 32;

    t = &g_themes[THEME_COCOA];                  /* milk chocolate */
    t->bg = RGB(222, 196, 172);   t->bg_dark = RGB(203, 172, 146);  t->cell = RGB(243, 231, 219);
    t->line_bold = RGB(84, 50, 36);
    t->text = RGB(66, 38, 28);    t->text_soft = RGB(122, 84, 66);  t->text_off = RGB(128, 108, 96);
    t->wrong = RGB(190, 45, 45);  t->toast = RGB(66, 38, 28);
    t->btn = RGB(140, 84, 60);    t->btn_side = RGB(96, 54, 38);    t->btn_alt = RGB(236, 214, 194);
    t->btn_off = RGB(196, 176, 160); t->btn_off_side = RGB(160, 140, 126);
    t->green = RGB(112, 148, 98); t->green_dk = RGB(78, 112, 70);
    t->pink = RGB(222, 150, 150); t->red_btn = RGB(178, 76, 60);
    t->board_r = 58; t->board_g = 34; t->board_b = 26;

    t = &g_themes[THEME_MIDNIGHT];               /* dark blue night */
    t->bg = RGB(22, 26, 46);      t->bg_dark = RGB(34, 40, 68);     t->cell = RGB(40, 46, 78);
    t->line_bold = RGB(150, 162, 225);
    t->text = RGB(232, 234, 248); t->text_soft = RGB(150, 160, 196); t->text_off = RGB(110, 116, 142);
    t->wrong = RGB(255, 110, 110); t->toast = RGB(70, 80, 140);
    t->btn = RGB(86, 104, 214);   t->btn_side = RGB(52, 64, 150);   t->btn_alt = RGB(58, 66, 108);
    t->btn_off = RGB(52, 56, 78); t->btn_off_side = RGB(38, 42, 60);
    t->green = RGB(62, 150, 120); t->green_dk = RGB(40, 110, 90);
    t->pink = RGB(240, 140, 170); t->red_btn = RGB(214, 84, 104);
    t->board_r = 12; t->board_g = 14; t->board_b = 30;
}

const Theme *ui_theme(int theme)
{
    if (!g_themes_ready) { themes_build(); g_themes_ready = true; }
    return &g_themes[theme < 0 || theme >= THEME_COUNT ? THEME_NORMAL : theme];
}

void ui_set_theme(int theme)
{
    if (!g_themes_ready) { themes_build(); g_themes_ready = true; }
    if (theme < 0 || theme >= THEME_COUNT) theme = THEME_NORMAL;
    g_theme = &g_themes[theme];
}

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
/* Advance of one character at scale 1.0. ASCII widths are measured once from the real
 * font; everything else (kana / kanji) is treated as a full-width em. */
static float char_adv(const unsigned char *p, size_t len, float scale)
{
    static float tab[128];
    static bool ready;
    if (len > 1) return 30.0f * scale;
    if (!ready) {
        for (int i = 32; i < 127; i++) {
            char t[2] = { (char)i, 0 };
            tab[i] = ui_text_width(t, 1.0f);
            if (tab[i] < 1.0f) tab[i] = 30.0f * 0.3f;   /* some backends report 0 for a lone space */
        }
        ready = true;
    }
    return (*p >= 32 && *p < 127) ? tab[*p] * scale : 30.0f * 0.5f * scale;
}

static size_t utf8_len(unsigned char c)
{
    return c >= 0xF0 ? 4 : c >= 0xE0 ? 3 : c >= 0xC0 ? 2 : 1;
}

/* Wraps at spaces when it can (English), otherwise between characters (Japanese). */
float ui_text_wrapped(const char *s, float x, float y_top, float w, float scale, Color c)
{
    const float line_h = 30.0f * scale * 1.15f;
    char line[160];
    size_t n = 0;
    int brk = -1;               /* line[0..brk) can end a line: it was followed by a space */
    float used = 0, y = y_top;
    const unsigned char *p = (const unsigned char *)s;

    while (*p) {
        if (*p == '\n') {
            line[n] = 0;
            ui_text(line, x, y + line_h / 2, scale, c, UI_LEFT);
            y += line_h; n = 0; used = 0; brk = -1; p++;
            continue;
        }
        size_t len = utf8_len(*p);
        float adv = char_adv(p, len, scale);
        if (*p == ' ' && n == 0) { p++; continue; }              /* no leading space after a wrap */
        if (used + adv > w && n > 0 && *p != ' ') {
            size_t keep = n;                                      /* chars that stay on this line */
            if (len == 1 && brk > 0) keep = (size_t)brk;
            size_t cut = keep;
            while (cut > 0 && line[cut - 1] == ' ') cut--;
            char saved = line[cut];
            line[cut] = 0;
            ui_text(line, x, y + line_h / 2, scale, c, UI_LEFT);
            line[cut] = saved;
            y += line_h;
            /* carry the rest of the word to the new line */
            size_t rest = n - keep;
            memmove(line, line + keep, rest);
            n = rest;
            used = 0;
            for (size_t i = 0; i < n;) {
                size_t l = utf8_len((unsigned char)line[i]);
                used += char_adv((const unsigned char *)line + i, l, scale);
                i += l;
            }
            brk = -1;
        }
        if (n + len >= sizeof(line)) { line[n] = 0; ui_text(line, x, y + line_h / 2, scale, c, UI_LEFT); y += line_h; n = 0; used = 0; brk = -1; }
        for (size_t i = 0; i < len && p[i]; i++) line[n++] = (char)p[i];
        used += adv;
        if (*p == ' ') brk = (int)n;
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
