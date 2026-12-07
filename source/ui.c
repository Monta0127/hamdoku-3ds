#include "ui.h"
#include <math.h>
#include <string.h>

#define Z 0.5f

static C3D_RenderTarget *s_top, *s_bottom;
static C2D_Font     s_font;
static C2D_TextBuf  s_buf;        /* cleared every frame */
static bool         s_cfgu;

bool ui_init(void)
{
    ui_set_theme(THEME_NORMAL);
    gfxInitDefault();
    if (!C3D_Init(C3D_DEFAULT_CMDBUF_SIZE)) return false;
    if (!C2D_Init(8192)) return false;
    C2D_Prepare();

    s_top = C2D_CreateScreenTarget(GFX_TOP, GFX_LEFT);
    s_bottom = C2D_CreateScreenTarget(GFX_BOTTOM, GFX_LEFT);
    if (!s_top || !s_bottom) return false;

    s_cfgu = R_SUCCEEDED(cfguInit());
    /* Japanese glyphs on every console region (NULL = the system's own font) */
    s_font = C2D_FontLoadSystem(CFG_REGION_JPN);

    s_buf = C2D_TextBufNew(4096);
    if (!s_buf) return false;

    return true;
}

void ui_exit(void)
{
    if (s_buf) C2D_TextBufDelete(s_buf);
    if (s_font) C2D_FontFree(s_font);
    s_buf = NULL;
    s_font = NULL;
    C2D_Fini();
    C3D_Fini();
    if (s_cfgu) cfguExit();
    gfxExit();
}

void ui_begin_frame(void)
{
    C3D_FrameBegin(C3D_FRAME_SYNCDRAW);
    C2D_TextBufClear(s_buf);
}

void ui_end_frame(void)
{
    C3D_FrameEnd(0);
}

void ui_target_top(Color clear)
{
    C2D_TargetClear(s_top, clear);
    C2D_SceneBegin(s_top);
}

void ui_target_bottom(Color clear)
{
    C2D_TargetClear(s_bottom, clear);
    C2D_SceneBegin(s_bottom);
}

/* ------------------------------------------------------------ primitives */

void ui_rect(float x, float y, float w, float h, Color c)
{
    C2D_DrawRectSolid(x, y, Z, w, h, c);
}

void ui_circle(float cx, float cy, float r, Color c)
{
    C2D_DrawCircleSolid(cx, cy, Z, r, c);
}

void ui_ellipse(float cx, float cy, float w, float h, Color c)
{
    C2D_DrawEllipseSolid(cx - w / 2, cy - h / 2, Z, w, h, c);
}

void ui_line(float x0, float y0, float x1, float y1, float thick, Color c)
{
    C2D_DrawLine(x0, y0, c, x1, y1, c, thick, Z);
}

/* ------------------------------------------------------------ text */

void ui_text(const char *s, float x, float y, float scale, Color c, int align)
{
    C2D_Text t;
    float w, h;
    if (!s || !*s) return;
    if (!C2D_TextFontParse(&t, s_font, s_buf, s)) return;
    C2D_TextOptimize(&t);
    C2D_TextGetDimensions(&t, scale, scale, &w, &h);
    float px = x;
    if (align == UI_CENTER) px = x - w / 2;
    else if (align == UI_RIGHT) px = x - w;
    C2D_DrawText(&t, C2D_WithColor, px, y - h / 2, Z, scale, scale, c);
}

float ui_text_width(const char *s, float scale)
{
    C2D_Text t;
    float w = 0, h = 0;
    if (!s || !*s) return 0;
    if (!C2D_TextFontParse(&t, s_font, s_buf, s)) return 0;
    C2D_TextGetDimensions(&t, scale, scale, &w, &h);
    return w;
}

