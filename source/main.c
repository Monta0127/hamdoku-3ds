/* Hamdoku - hamster "Queens" puzzle for the Nintendo 3DS (CIA / 3DSX)
 *
 * Rules (same as Meowdoku / LinkedIn Queens): put exactly one hamster in every
 * row, every column and every coloured region; hamsters may not touch each
 * other, not even diagonally. */
#include <3ds.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "config.h"
#include "lang.h"
#include "queens.h"
#include "save.h"
#include "ui.h"
#include "updater.h"

/* ------------------------------------------------------------ globals */

typedef enum {
    ST_TITLE,
    ST_SIZE,
    ST_GAME,
    ST_PAUSE,
    ST_RESULT,
    ST_HELP,
    ST_SETTINGS
} State;

static const char *size_caption(int n)
{
    static const char *const ja[Q_MAX + 1] = {
        "", "", "", "", "", "はじめて", "かんたん", "ふつう", "ちょいむず", "むずかしい", "げきむず"
    };
    static const char *const en[Q_MAX + 1] = {
        "", "", "", "", "", "Beginner", "Easy", "Normal", "Tricky", "Hard", "Expert"
    };
    return L(ja[n], en[n]);
}

static State      g_state = ST_TITLE;
static bool       g_quit;
static int        g_frame;

static SaveData   g_save;
static QBoard     g_board;
static int        g_size = 6;
static int        g_sel = 0;
static uint16_t   g_hints;
static uint64_t   g_elapsed_ms, g_last_ms;
static bool       g_dirty;
static uint64_t   g_last_save_ms;
static bool       g_new_best;
static int        g_last_bank[Q_MAX + 1];

static int        g_mood, g_mood_timer;
static char       g_toast[96];
static int        g_toast_timer;

static int        g_menu_cursor;      /* title */
static int        g_size_cursor;      /* 0..5 = board sizes, 6 = back */
static int        g_pause_cursor;
static int        g_result_cursor;
static int        g_set_cursor;       /* settings */
static bool       g_update_prompted;
static UpdInfo    g_upd;

/* input of this frame */
static touchPosition g_tp;
static bool g_touch_down, g_touch_held, g_tap_used;
static u32  g_down, g_down_rep;

/* undo: snapshots of the cell states */
#define UNDO_MAX 64
static uint8_t g_undo[UNDO_MAX][Q_CELLS];
static int     g_undo_n;

/* ------------------------------------------------------------ helpers */

static void fmt_time(char *out, size_t cap, uint32_t sec)
{
    if (sec >= 3600) snprintf(out, cap, "%u:%02u:%02u", (unsigned)(sec / 3600), (unsigned)(sec / 60 % 60), (unsigned)(sec % 60));
    else             snprintf(out, cap, "%02u:%02u", (unsigned)(sec / 60), (unsigned)(sec % 60));
}

static void toast(const char *msg)
{
    snprintf(g_toast, sizeof(g_toast), "%s", msg);
    g_toast_timer = 150;
}

static void set_mood(int mood, int frames)
{
    g_mood = mood;
    g_mood_timer = frames;
}

static bool hit(float x, float y, float w, float h)
{
    return g_touch_held && g_tp.px >= x && g_tp.px < x + w && g_tp.py >= y && g_tp.py < y + h;
}

static bool tapped(float x, float y, float w, float h)
{
    if (g_tap_used || !g_touch_down) return false;
    if (g_tp.px >= x && g_tp.px < x + w && g_tp.py >= y && g_tp.py < y + h) {
        g_tap_used = true;
        return true;
    }
    return false;
}

/* draws a button, returns true on the frame it is tapped */
static bool button(float x, float y, float w, float h, const char *label, float scale,
                   Color bg, Color fg, bool enabled)
{
    bool pressed = enabled && hit(x, y, w, h);
    float off = pressed ? 3.0f : 0.0f;
    ui_round_rect(x, y + 3, w, h - 3, 8, enabled ? COL_BTN_SIDE : RGB(180, 170, 158));
    ui_round_rect(x, y + off, w, h - 3, 8, enabled ? bg : COL_BTN_OFF);
    ui_text(label, x + w / 2, y + off + (h - 3) / 2, scale, enabled ? fg : RGB(140, 130, 120), UI_CENTER);
    return enabled && tapped(x, y, w, h);
}

/* ---- button (key) navigation shared by the menus */

/* A is pressed while item i is the selected one (and enabled). */
static bool key_pick(int cur, int i, bool enabled)
{
    return enabled && cur == i && (g_down & KEY_A);
}

/* Up / Down move through a vertical list, skipping disabled items. */
static void menu_nav(int *cur, int count, const bool *enabled)
{
    int dir = 0;
    if (g_down_rep & KEY_DOWN) dir = 1;
    else if (g_down_rep & KEY_UP) dir = -1;
    if (!dir) return;
    for (int k = 1; k <= count; k++) {
        int i = ((*cur + dir * k) % count + count) % count;
        if (!enabled || enabled[i]) { *cur = i; return; }
    }
}

/* ------------------------------------------------------------ game logic */

static void undo_clear(void) { g_undo_n = 0; }

static void undo_push(void)
{
    if (g_undo_n == UNDO_MAX) {
        memmove(g_undo[0], g_undo[1], sizeof(g_undo[0]) * (UNDO_MAX - 1));
        g_undo_n--;
    }
    memcpy(g_undo[g_undo_n++], g_board.state, Q_CELLS);
}

static void undo_pop(void)
{
    if (g_undo_n == 0) { toast(L("これ以上もどせません", "Nothing to undo")); return; }
    memcpy(g_board.state, g_undo[--g_undo_n], Q_CELLS);
    g_dirty = true;
}

static void save_game(void)
{
    g_save.has_game = 1;
    g_save.elapsed = (uint32_t)(g_elapsed_ms / 1000);
    g_save.hints = g_hints;
    g_save.board = g_board;
    save_write(&g_save);
    g_dirty = false;
    g_last_save_ms = osGetTime();
}

static void new_game(int n)
{
    queens_seed((uint32_t)(osGetTime() ^ svcGetSystemTick()));
    if (!queens_new_game(&g_board, n, &g_last_bank[n])) return;
    g_size = n;
    g_sel = (n / 2) * n + n / 2;
    g_hints = 0;
    g_elapsed_ms = 0;
    g_last_ms = osGetTime();
    g_new_best = false;
    set_mood(MOOD_NORMAL, 0);
    undo_clear();
    g_state = ST_GAME;
    save_game();
}

static void restart_board(void)
{
    undo_push();
    memset(g_board.state, 0, Q_CELLS);
    g_dirty = true;
}

static void finish_game(void)
{
    uint32_t sec = (uint32_t)(g_elapsed_ms / 1000);
    g_new_best = false;
    g_save.wins[g_size]++;
    if (g_hints == 0 && (g_save.best_time[g_size] == 0 || sec < g_save.best_time[g_size])) {
        g_save.best_time[g_size] = sec ? sec : 1;
        g_new_best = true;
    }
    g_save.has_game = 0;
    save_write(&g_save);
    g_dirty = false;
    set_mood(MOOD_HAPPY, 100000);
    g_result_cursor = 0;
    g_state = ST_RESULT;
}

/* called after the board changed */
static void after_change(int idx)
{
    g_dirty = true;
    if (idx >= 0 && g_board.state[idx] == CELL_HAMSTER) {
        uint8_t conflict[Q_CELLS];
        queens_find_conflicts(&g_board, conflict);
        if (conflict[idx]) set_mood(MOOD_WORRY, 90);
        else set_mood(MOOD_HAPPY, 40);
    }
    if (queens_is_solved(&g_board)) finish_game();
}

/* empty -> x -> hamster -> empty */
static void cycle_cell(int idx)
{
    undo_push();
    g_board.state[idx] = (uint8_t)((g_board.state[idx] + 1) % 3);
    after_change(idx);
}

static void set_cell(int idx, int st)
{
    if (g_board.state[idx] == st) return;
    undo_push();
    g_board.state[idx] = (uint8_t)st;
    after_change(idx);
}

static void do_hint(void)
{
    undo_push();
    int idx = queens_hint(&g_board);
    if (idx < 0) { g_undo_n--; return; }
    g_sel = idx;
    g_hints++;
    toast(L("ヒント: ハムスターを1匹おいたよ (ベスト記録の対象外)", "Hint: placed a hamster (no best-time record)"));
    after_change(idx);
}

static void move_sel(int dx, int dy)
{
    const int n = g_board.n;
    int r = g_sel / n + dy, c = g_sel % n + dx;
    if (r < 0) r = 0;
    if (r > n - 1) r = n - 1;
    if (c < 0) c = 0;
    if (c > n - 1) c = n - 1;
    g_sel = r * n + c;
}

static void go_pause(void)
{
    save_game();
    g_pause_cursor = 0;
    g_state = ST_PAUSE;
}

static void enter_size(void)
{
    g_size_cursor = (g_size >= Q_MIN && g_size <= Q_MAX) ? g_size - Q_MIN : 0;
    g_state = ST_SIZE;
}

/* the useful item first: Install when an update is waiting, otherwise "check" */
static void enter_settings(void)
{
    g_set_cursor = (g_upd.state == UPD_AVAILABLE && g_upd.can_install) ? 1 : 0;
    g_state = ST_SETTINGS;
    if (g_upd.state == UPD_IDLE) updater_check();
}

/* ------------------------------------------------------------ board drawing */

typedef struct { int n, cs; float x, y; } Layout;

static Layout board_layout(const QBoard *b, float area_x, float area_y, float area)
{
    Layout l;
    l.n = b->n;
    l.cs = (int)(area / (float)b->n);
    l.x = area_x + (area - (float)(l.cs * b->n)) / 2;
    l.y = area_y + (area - (float)(l.cs * b->n)) / 2;
    return l;
}

/* Meowdoku-style board: pastel regions, bold region borders, x marks and hamsters. */
static void draw_board(const QBoard *b, const Layout *l, bool show_cursor, bool auto_x, bool show_conflicts)
{
    const int n = b->n;
    const float cs = (float)l->cs;
    const Color dark = RGB(70, 46, 32);
    uint8_t conflict[Q_CELLS];

    if (show_conflicts) queens_find_conflicts(b, conflict);
    else memset(conflict, 0, sizeof(conflict));

    /* frame */
    ui_round_rect(l->x - 5, l->y - 5, cs * n + 10, cs * n + 10, 6, dark);

    for (int i = 0; i < n * n; i++) {
        float x = l->x + (float)(i % n) * cs, y = l->y + (float)(i / n) * cs;
        ui_rect(x, y, cs, cs, ui_region_color(b->region[i]));
    }

    /* thin cell lines */
    for (int k = 1; k < n; k++) {
        ui_rect(l->x + (float)k * cs - 0.5f, l->y, 1.0f, cs * n, RGBA(70, 46, 32, 70));
        ui_rect(l->x, l->y + (float)k * cs - 0.5f, cs * n, 1.0f, RGBA(70, 46, 32, 70));
    }
    /* bold borders between regions */
    for (int r = 0; r < n; r++)
        for (int c = 0; c < n; c++) {
            int i = r * n + c;
            float x = l->x + (float)c * cs, y = l->y + (float)r * cs;
            if (c < n - 1 && b->region[i] != b->region[i + 1]) ui_rect(x + cs - 1.5f, y, 3.0f, cs, dark);
            if (r < n - 1 && b->region[i] != b->region[i + n]) ui_rect(x, y + cs - 1.5f, cs, 3.0f, dark);
        }

    /* contents */
    for (int i = 0; i < n * n; i++) {
        float cx = l->x + (float)(i % n) * cs + cs / 2, cy = l->y + (float)(i / n) * cs + cs / 2;
        if (b->state[i] == CELL_HAMSTER) {
            ui_hamster_icon(cx, cy, cs, conflict[i] != 0);
        } else if (b->state[i] == CELL_MARK) {
            ui_cross(cx, cy, cs * 0.2f, cs * 0.07f + 1.0f, RGBA(70, 46, 32, 215));
        } else if (auto_x && queens_is_attacked(b, i)) {
            ui_cross(cx, cy, cs * 0.14f, 1.5f, RGBA(70, 46, 32, 90));
        }
    }

    if (show_cursor && g_sel >= 0 && g_sel < n * n) {
        float x = l->x + (float)(g_sel % n) * cs, y = l->y + (float)(g_sel / n) * cs;
        ui_rect(x, y, cs, 2, COL_WHITE); ui_rect(x, y + cs - 2, cs, 2, COL_WHITE);
        ui_rect(x, y, 2, cs, COL_WHITE); ui_rect(x + cs - 2, y, 2, cs, COL_WHITE);
        ui_rect(x + 2, y + 2, cs - 4, 1, dark); ui_rect(x + 2, y + cs - 3, cs - 4, 1, dark);
        ui_rect(x + 2, y + 2, 1, cs - 4, dark); ui_rect(x + cs - 3, y + 2, 1, cs - 4, dark);
    }
}

/* ------------------------------------------------------------ top screens */

static void banner(float y, const char *msg, Color bg)
{
    ui_round_rect(20, y, 360, 24, 12, bg);
    ui_text(msg, 200, y + 12, 0.42f, COL_WHITE, UI_CENTER);
}

static void top_update_notice(float y)
{
    if (g_upd.state == UPD_AVAILABLE || g_upd.state == UPD_DONE) {
        char msg[128];
        if (g_upd.state == UPD_DONE)
            snprintf(msg, sizeof(msg), "%s", L("アップデート完了! アプリを再起動してください", "Update complete! Please restart the app."));
        else
            snprintf(msg, sizeof(msg), L("★ 新しいバージョン v%s があります (タイトル > 設定)",
                                         "★ New version v%s available (Title > Settings)"), g_upd.latest);
        banner(y, msg, COL_GREEN_DK);
    }
}

static void top_title(void)
{
    char ver[32];
    ui_target_top(COL_BG);
    for (int i = 0; i < 9; i++)
        ui_circle(30 + i * 45 + (i % 2) * 10, 20 + (i % 3) * 6, 4, COL_BG_DARK);
    ui_hamster(110, 128, 56, MOOD_NORMAL, g_frame);

    /* decorative mini board */
    for (int r = 0; r < 3; r++)
        for (int c = 0; c < 3; c++)
            ui_rect(28 + c * 14, 196 + r * 14 - 4, 13, 13, ui_region_color(r * 3 + c));
    ui_hamster_icon(28 + 21, 196 + 14 + 3, 14, false);

    ui_text("Hamdoku", 292, 84, 1.2f, COL_LINE_BOLD, UI_CENTER);
    ui_text("Hamdoku", 290, 82, 1.2f, COL_BTN, UI_CENTER);
    ui_text(L("ハムスター ならべパズル", "Hamster Queens Puzzle"), 290, 128, 0.42f, COL_TEXT, UI_CENTER);
    snprintf(ver, sizeof(ver), "Ver %s", APP_VERSION);
    ui_text(ver, 384, 160, 0.4f, COL_TEXT_SOFT, UI_RIGHT);
    top_update_notice(206);
}

static void top_game(void)
{
    char buf[64], tm[16];
    const int n = g_board.n;
    const int placed = queens_count_hamsters(&g_board);

    ui_target_top(COL_BG);
    ui_rect(0, 0, TOP_W, 28, COL_BTN);
    ui_text("Hamdoku", 14, 14, 0.55f, COL_WHITE, UI_LEFT);
    snprintf(buf, sizeof(buf), "%d × %d", n, n);
    ui_text(buf, 386, 14, 0.5f, COL_WHITE, UI_RIGHT);

    int mood = g_mood_timer > 0 ? g_mood : MOOD_NORMAL;
    if (g_state == ST_PAUSE) mood = MOOD_SLEEP;
    ui_hamster(92, 100, 40, mood, g_frame);

    ui_round_rect(190, 40, 194, 112, 12, COL_CELL);
    fmt_time(tm, sizeof(tm), (uint32_t)(g_elapsed_ms / 1000));
    ui_text(L("タイム", "Time"), 206, 58, 0.42f, COL_TEXT_SOFT, UI_LEFT);
    ui_text(tm, 370, 70, 1.0f, COL_TEXT, UI_RIGHT);

    /* one slot per hamster */
    ui_text(L("ハムスター", "Hamsters"), 206, 102, 0.42f, COL_TEXT_SOFT, UI_LEFT);
    {
        float step = 164.0f / (float)n;
        if (step > 22) step = 22;
        float x0 = 206 + step / 2;
        for (int i = 0; i < n; i++) {
            float cx = x0 + (float)i * step;
            if (i < placed) ui_hamster_icon(cx, 124, step * 0.95f, false);
            else ui_circle(cx, 124, step * 0.3f, COL_BG_DARK);
        }
    }
    snprintf(buf, sizeof(buf), L("ヒント %u", "Hints %u"), (unsigned)g_hints);
    ui_text(buf, 370, 143, 0.4f, COL_TEXT_SOFT, UI_RIGHT);

    /* rules reminder */
    ui_round_rect(14, 160, 372, 38, 10, COL_BG_DARK);
    ui_text(L("たて・よこ・いろ ごとに ハムスターは 1ぴき!", "One hamster per row, column and colour!"),
            200, 172, 0.4f, COL_TEXT, UI_CENTER);
    ui_text(L("ハムスター同士は ななめでも となりあっちゃダメ", "Hamsters can't touch, not even diagonally"),
            200, 188, 0.4f, COL_TEXT, UI_CENTER);

    if (g_toast_timer > 0) banner(206, g_toast, COL_TEXT);
    else top_update_notice(206);
}

static void top_result(void)
{
    char buf[96], tm[16];
    ui_target_top(COL_BG);
    for (int i = 0; i < 14; i++)
        ui_sunflower_seed(20 + i * 28, 24 + (i * 37) % 30 + (g_frame / 3 + i * 13) % 60, 7);
    ui_hamster(100, 130, 52, MOOD_HAPPY, g_frame);
    ui_text(L("クリア!", "Cleared!"), 292, 56, 1.3f, COL_BTN, UI_CENTER);
    fmt_time(tm, sizeof(tm), (uint32_t)(g_elapsed_ms / 1000));
    snprintf(buf, sizeof(buf), L("%d × %d    タイム %s", "%d × %d    Time %s"), g_size, g_size, tm);
    ui_text(buf, 292, 104, 0.5f, COL_TEXT, UI_CENTER);
    snprintf(buf, sizeof(buf), L("ヒント %u 回", "Hints used: %u"), (unsigned)g_hints);
    ui_text(buf, 292, 130, 0.45f, COL_TEXT, UI_CENTER);
    if (g_new_best) {
        ui_text(L("★ ベストタイム こうしん! ★", "★ New best time! ★"), 292, 164, 0.5f, COL_WRONG, UI_CENTER);
    } else if (g_hints) {
        ui_text(L("(ヒントを使ったのでベスト記録なし)", "(No best record: hints were used)"), 292, 164, 0.4f, COL_TEXT_SOFT, UI_CENTER);
    } else if (g_save.best_time[g_size]) {
        fmt_time(tm, sizeof(tm), g_save.best_time[g_size]);
        snprintf(buf, sizeof(buf), L("ベスト %s", "Best %s"), tm);
        ui_text(buf, 292, 164, 0.45f, COL_TEXT_SOFT, UI_CENTER);
    }
}

static void top_simple(const char *title, int mood, const char *line1, const char *line2)
{
    ui_target_top(COL_BG);
    ui_rect(0, 0, TOP_W, 28, COL_BTN);
    ui_text(title, 14, 14, 0.55f, COL_WHITE, UI_LEFT);
    ui_hamster(100, 132, 46, mood, g_frame);
    if (line1) ui_text(line1, 290, 110, 0.55f, COL_TEXT, UI_CENTER);
    if (line2) ui_text(line2, 290, 140, 0.42f, COL_TEXT_SOFT, UI_CENTER);
}

static void top_help(void)
{
    QBoard ex;
    ui_target_top(COL_BG);
    ui_rect(0, 0, TOP_W, 28, COL_BTN);
    ui_text(L("あそびかた", "How to Play"), 14, 14, 0.55f, COL_WHITE, UI_LEFT);

    /* worked example: the solved 5x5 board */
    if (queens_bank_get(&ex, 5, 0)) {
        Layout l = board_layout(&ex, 8, 44, 170);
        for (int r = 0; r < 5; r++) ex.state[r * 5 + ex.solution[r]] = CELL_HAMSTER;
        draw_board(&ex, &l, false, false, false);
        ui_text(L("こたえ の れい", "Example solution"), 8 + 85, 226, 0.38f, COL_TEXT_SOFT, UI_CENTER);
    }
    ui_round_rect(192, 38, 196, 190, 12, COL_CELL);
    ui_text_wrapped(L("たて・よこ・いろ(ブロック)\n"
                      "ごとに、ハムスターを\n"
                      "ちょうど 1ぴき おこう。\n\n"
                      "ハムスター同士は、\n"
                      "ななめでも くっついて\n"
                      "はいけません。\n\n"
                      "こたえは かならず 1つ。\n"
                      "あてずっぽうは いらないよ!",
                      "Place exactly one hamster\n"
                      "in every row, every column\n"
                      "and every colour region.\n\n"
                      "Hamsters may not touch\n"
                      "each other, not even\n"
                      "diagonally.\n\n"
                      "Every puzzle has exactly\n"
                      "one solution - no guessing!"),
                    204, 46, 176, 0.4f, COL_TEXT);
}

static const char *update_status_text(const UpdInfo *u, char *buf, size_t cap)
{
    switch (u->state) {
    case UPD_IDLE:           return L("「アップデートをさがす」を押してね", "Press \"Check for updates\".");
    case UPD_NOT_CONFIGURED:
        return L("更新サーバーが未設定です。\nSDカードの 3ds/hamdoku/update_url.txt に\nupdate.json のURL(https)を1行で書くか、\nビルド時に UPDATE_URL を指定してください。",
                 "No update server is set.\nWrite the https URL of update.json on one\nline in 3ds/hamdoku/update_url.txt on the\nSD card, or set UPDATE_URL when building.");
    case UPD_CHECKING:       return L("新しいバージョンをさがしています…", "Checking for a new version...");
    case UPD_UP_TO_DATE:
        snprintf(buf, cap, L("最新バージョンです (v%s)", "You're up to date (v%s)"), APP_VERSION);
        return buf;
    case UPD_AVAILABLE: {
        const char *notes = (g_lang == LANG_EN && u->notes_en[0]) ? u->notes_en : u->notes;
        snprintf(buf, cap, L("新しいバージョン v%s があります!\n%s", "A new version v%s is available!\n%s"), u->latest, notes);
        return buf;
    }
    case UPD_DOWNLOADING:    return L("ダウンロード中…", "Downloading...");
    case UPD_VERIFYING:      return L("データを確認しています…", "Verifying the download...");
    case UPD_INSTALLING:     return L("インストール中… 電源を切らないでね", "Installing... Do not turn off the power.");
    case UPD_DONE:           return L("アップデート完了!\n再起動すると新しいバージョンになります。", "Update complete!\nRestart to use the new version.");
    case UPD_ERROR:          updater_error_text(u, buf, cap); return buf;
    }
    return "";
}

static void top_settings(void)
{
    char buf[400], ver[48];
    ui_target_top(COL_BG);
    ui_rect(0, 0, TOP_W, 28, COL_BTN);
    ui_text(L("設定", "Settings"), 14, 14, 0.55f, COL_WHITE, UI_LEFT);
    snprintf(ver, sizeof(ver), L("いまのバージョン v%s", "Current version v%s"), APP_VERSION);
    ui_text(ver, 386, 14, 0.42f, COL_WHITE, UI_RIGHT);

    int mood = g_upd.state == UPD_ERROR ? MOOD_WORRY : (g_upd.state == UPD_DONE ? MOOD_HAPPY : MOOD_NORMAL);
    ui_hamster(70, 140, 36, mood, g_frame);
    ui_round_rect(126, 40, 262, 176, 12, COL_CELL);

    ui_text_wrapped(update_status_text(&g_upd, buf, sizeof(buf)), 138, 50, 240, 0.42f,
                    g_upd.state == UPD_ERROR ? COL_WRONG : COL_TEXT);

    if (g_upd.state == UPD_DOWNLOADING || g_upd.state == UPD_VERIFYING || g_upd.state == UPD_INSTALLING) {
        float t = g_upd.total ? (float)g_upd.downloaded / (float)g_upd.total : 0.0f;
        snprintf(buf, sizeof(buf), "%.0f%%   %.2f / %.2f MB", t * 100.0f,
                 g_upd.downloaded / 1048576.0, g_upd.total / 1048576.0);
        ui_progress(138, 168, 238, 12, t, COL_BG_DARK, COL_GREEN);
        ui_text(buf, 257, 194, 0.4f, COL_TEXT_SOFT, UI_CENTER);
    }
    if (!g_upd.can_install && g_upd.state == UPD_AVAILABLE)
        ui_text(L("※ 3DSX起動中はインストールできません(CIA版のみ)", "* Cannot install while running as .3dsx (CIA only)"), 257, 200, 0.36f, COL_WRONG, UI_CENTER);
}

static void draw_top(void)
{
    switch (g_state) {
    case ST_TITLE:  top_title(); break;
    case ST_SIZE:   top_simple(L("おおきさ", "Size"), MOOD_NORMAL, L("どの大きさにする?", "Pick a board size"),
                               L("大きいほど むずかしいよ", "Bigger boards are harder")); break;
    case ST_GAME:
    case ST_PAUSE:  top_game(); break;
    case ST_RESULT: top_result(); break;
    case ST_HELP:   top_help(); break;
    case ST_SETTINGS: top_settings(); break;
    }
}

/* ------------------------------------------------------------ bottom screens */

static void bottom_title(void)
{
    const char *labels[5] = { L("はじめる", "Start"), L("つづきから", "Continue"), L("あそびかた", "How to Play"),
                              L("設定", "Settings"), L("おわる", "Quit") };
    bool enabled[5] = { true, g_save.has_game != 0, true, true, true };
    ui_target_bottom(COL_BG);

    for (int i = 0; i < 5; i++) {
        float y = 14 + i * 44;
        bool act = button(70, y, 190, 36, labels[i], 0.55f, i == 0 ? COL_BTN : COL_BTN_ALT,
                          i == 0 ? COL_WHITE : COL_TEXT, enabled[i]);
        if (g_menu_cursor == i) ui_sunflower_seed(48, y + 18, 9);
        if (i == 3 && (g_upd.state == UPD_AVAILABLE || g_upd.state == UPD_DONE))
            ui_text("NEW", 250, y + 5, 0.36f, COL_WRONG, UI_RIGHT);
        if (act || ((g_down & KEY_A) && g_menu_cursor == i && enabled[i])) {
            g_menu_cursor = i;
            g_tap_used = true;
            switch (i) {
            case 0: enter_size(); break;
            case 1:
                g_board = g_save.board;
                g_size = g_board.n;
                g_sel = (g_size / 2) * g_size + g_size / 2;
                g_hints = g_save.hints;
                g_elapsed_ms = (uint64_t)g_save.elapsed * 1000;
                g_last_ms = osGetTime();
                g_new_best = false;
                set_mood(MOOD_NORMAL, 0);
                undo_clear();
                g_state = ST_GAME;
                break;
            case 2: g_state = ST_HELP; break;
            case 3: enter_settings(); break;
            case 4: g_quit = true; break;
            }
            return;
        }
    }
    menu_nav(&g_menu_cursor, 5, enabled);
}

static void bottom_size(void)
{
    char buf[48], tm[16];
    int c = g_size_cursor;
    ui_target_bottom(COL_BG);

    /* keys: the six sizes form a 2 x 3 grid, "back" is below it */
    if (g_down_rep & KEY_RIGHT) { if (c < 6 && c % 2 == 0) c++; }
    if (g_down_rep & KEY_LEFT)  { if (c < 6 && c % 2 == 1) c--; }
    if (g_down_rep & KEY_DOWN)  { if (c < 4) c += 2; else if (c < 6) c = 6; }
    if (g_down_rep & KEY_UP)    { if (c == 6) c = 4; else if (c >= 2) c -= 2; }
    g_size_cursor = c;

    for (int i = 0; i < 6; i++) {
        const int n = Q_MIN + i;
        float x = 12 + (float)(i % 2) * 156, y = 10 + (float)(i / 2) * 62;
        Color bg = i < 2 ? COL_GREEN : (i < 4 ? COL_BTN : RGB(226, 120, 90));
        if (g_size_cursor == i) ui_round_rect(x - 3, y - 3, 154, 60, 11, COL_TEXT);
        snprintf(buf, sizeof(buf), "%d × %d", n, n);
        if (button(x, y, 148, 54, "", 0.5f, bg, COL_WHITE, true) || key_pick(g_size_cursor, i, true)) {
            new_game(n);
            return;
        }
        ui_text(buf, x + 74, y + 18, 0.62f, COL_WHITE, UI_CENTER);
        if (g_save.best_time[n]) {
            fmt_time(tm, sizeof(tm), g_save.best_time[n]);
            snprintf(buf, sizeof(buf), L("%s   ベスト %s", "%s   Best %s"), size_caption(n), tm);
        } else {
            snprintf(buf, sizeof(buf), "%s", size_caption(n));
        }
        ui_text(buf, x + 74, y + 40, 0.32f, COL_WHITE, UI_CENTER);
    }
    if (g_size_cursor == 6) ui_sunflower_seed(82, 216, 9);
    if (button(100, 200, 120, 32, L("もどる", "Back"), 0.5f, COL_BTN_ALT, COL_TEXT, true) ||
        key_pick(g_size_cursor, 6, true) || (g_down & KEY_B))
        g_state = ST_TITLE;
}

#define BOARD_AREA 224.0f

static void bottom_game(void)
{
    const int n = g_board.n;
    char buf[24];
    Layout l = board_layout(&g_board, 4, 8, BOARD_AREA);

    ui_target_bottom(COL_BG);
    draw_board(&g_board, &l, true, g_save.auto_x != 0, true);

    /* tap on a cell: empty -> x -> hamster -> empty */
    if (g_touch_down && !g_tap_used && g_tp.px >= l.x && g_tp.px < l.x + (float)(l.cs * n) &&
        g_tp.py >= l.y && g_tp.py < l.y + (float)(l.cs * n)) {
        int c = (int)((g_tp.px - l.x) / (float)l.cs), r = (int)((g_tp.py - l.y) / (float)l.cs);
        g_sel = r * n + c;
        g_tap_used = true;
        cycle_cell(g_sel);
        if (g_state != ST_GAME) return;
    }

    /* side panel */
    ui_hamster_icon(246, 22, 22, false);
    snprintf(buf, sizeof(buf), "%d / %d", queens_count_hamsters(&g_board), n);
    ui_text(buf, 314, 22, 0.45f, COL_TEXT, UI_RIGHT);

    if (button(236, 42, 80, 36, L("ヒント", "Hint"), 0.45f, COL_BTN_ALT, COL_TEXT, true)) { do_hint(); if (g_state != ST_GAME) return; }
    if (button(236, 84, 80, 36, L("もどす", "Undo"), 0.45f, COL_BTN_ALT, COL_TEXT, g_undo_n > 0)) undo_pop();
    if (button(236, 126, 80, 36, g_save.auto_x ? L("じどう×:ON", "Auto ×:ON") : L("じどう×:OFF", "Auto ×:OFF"), 0.36f,
               g_save.auto_x ? COL_GREEN : COL_BTN_ALT, g_save.auto_x ? COL_WHITE : COL_TEXT, true)) {
        g_save.auto_x ^= 1;
        save_write(&g_save);
    }
    if (button(236, 168, 80, 36, L("メニュー", "Menu"), 0.45f, COL_BTN, COL_WHITE, true)) go_pause();
    ui_text_wrapped(L("タップ: ×→ハム→消す", "Tap: × → hamster → clear"), 236, 208, 82, 0.3f, COL_TEXT_SOFT);

    /* buttons */
    if (g_down_rep & KEY_UP) move_sel(0, -1);
    if (g_down_rep & KEY_DOWN) move_sel(0, 1);
    if (g_down_rep & KEY_LEFT) move_sel(-1, 0);
    if (g_down_rep & KEY_RIGHT) move_sel(1, 0);
    if (g_down & KEY_A) { cycle_cell(g_sel); if (g_state != ST_GAME) return; }
    if (g_down & KEY_B) set_cell(g_sel, CELL_EMPTY);
    if (g_down & KEY_X) set_cell(g_sel, g_board.state[g_sel] == CELL_MARK ? CELL_EMPTY : CELL_MARK);
    if (g_down & KEY_Y) { do_hint(); if (g_state != ST_GAME) return; }
    if (g_down & KEY_L) undo_pop();
    if (g_down & KEY_R) { g_save.auto_x ^= 1; save_write(&g_save); }
    if (g_down & KEY_START) go_pause();
}

static void bottom_pause(void)
{
    const char *labels[4] = { L("つづける", "Resume"), L("さいしょから やりなおす", "Restart this puzzle"),
                              L("あたらしいゲーム", "New game"), L("タイトルへ", "Title") };
    static const float scales[4] = { 0.6f, 0.45f, 0.5f, 0.5f };
    int chosen = -1;

    ui_target_bottom(COL_BG);
    ui_text(L("ポーズ", "Paused"), 160, 30, 0.8f, COL_TEXT, UI_CENTER);
    menu_nav(&g_pause_cursor, 4, NULL);
    for (int i = 0; i < 4; i++) {
        float y = 52 + (float)i * 44;
        bool act = button(50, y, 220, 36, labels[i], scales[i], i == 0 ? COL_BTN : COL_BTN_ALT,
                          i == 0 ? COL_WHITE : COL_TEXT, true);
        if (g_pause_cursor == i) ui_sunflower_seed(30, y + 18, 9);
        if (act) { g_pause_cursor = i; g_tap_used = true; }
        if (act || key_pick(g_pause_cursor, i, true)) chosen = i;
    }
    if (g_down & (KEY_START | KEY_B)) chosen = 0;     /* START / B: back to the game */

    switch (chosen) {
    case 0:
        g_last_ms = osGetTime();
        g_state = ST_GAME;
        break;
    case 1:
        restart_board();
        g_last_ms = osGetTime();
        g_state = ST_GAME;
        break;
    case 2: enter_size(); break;
    case 3: g_state = ST_TITLE; break;
    }
}

static void bottom_result(void)
{
    QBoard shown = g_board;
    Layout l = board_layout(&shown, 8, 8, 150);
    const char *labels[3] = { L("もういちど", "Play again"), L("おおきさをえらぶ", "Change size"), L("タイトルへ", "Title") };
    static const float scales[3] = { 0.5f, 0.4f, 0.45f };
    int chosen = -1;

    ui_target_bottom(COL_BG);
    draw_board(&shown, &l, false, false, false);
    ui_text(L("おめでとう!", "Well done!"), 242, 30, 0.45f, COL_BTN, UI_CENTER);

    menu_nav(&g_result_cursor, 3, NULL);
    for (int i = 0; i < 3; i++) {
        float y = 50 + (float)i * 48;
        bool act = button(176, y, 140, 40, labels[i], scales[i], i == 0 ? COL_BTN : COL_BTN_ALT,
                          i == 0 ? COL_WHITE : COL_TEXT, true);
        if (g_result_cursor == i) ui_sunflower_seed(166, y + 20, 8);
        if (act) { g_result_cursor = i; g_tap_used = true; }
        if (act || key_pick(g_result_cursor, i, true)) chosen = i;
    }
    if (g_down & KEY_B) chosen = 2;

    switch (chosen) {
    case 0: new_game(g_size); break;
    case 1: enter_size(); break;
    case 2: g_state = ST_TITLE; break;
    }
}

static void bottom_help(void)
{
    ui_target_bottom(COL_BG);
    ui_text(L("そうさ", "Controls"), 160, 20, 0.55f, COL_TEXT, UI_CENTER);
    ui_text_wrapped(L("タッチ: ますをタップ\n"
                      "   1回で ×、2回でハムスター、3回で消す\n"
                      "十字キー: ますを移動     A: ×→ハム→消す\n"
                      "B: 消す     X: ×をつける/はずす\n"
                      "Y: ヒント     L: もどす     R: じどう×\n"
                      "START: メニュー\n\n"
                      "「じどう×」をONにすると、ハムスターの\n"
                      "いるタテ・ヨコ・いろ・となりに薄い×が出ます。\n"
                      "自動保存: 中断しても「つづきから」で再開できます。",
                      "Touch: tap a cell\n"
                      "   1 tap = ×, 2 = hamster, 3 = clear\n"
                      "D-pad: move     A: × → hamster → clear\n"
                      "B: clear     X: toggle ×\n"
                      "Y: hint     L: undo     R: auto ×\n"
                      "START: menu\n\n"
                      "Auto × shows faint × marks in the row, column,\n"
                      "region and neighbours of every hamster.\n"
                      "Progress is saved automatically: use \"Continue\"\n"
                      "to resume a game."),
                    14, 36, 296, 0.36f, COL_TEXT);
    if (button(100, 200, 120, 32, L("もどる", "Back"), 0.5f, COL_BTN_ALT, COL_TEXT, true) || (g_down & KEY_B))
        g_state = ST_TITLE;
}

static void relaunch_after_update(void)
{
    if (envIsHomebrew()) {
        toast(L("HOMEメニューから起動してください", "Please launch from the HOME Menu"));
        return;
    }
    aptSetChainloader(APP_TITLE_ID, MEDIATYPE_SD);
    g_quit = true;
}

static void bottom_settings(void)
{
    char label[64];
    UpdState st = g_upd.state;
    bool busy_check = (st == UPD_CHECKING);
    bool busy_install = (st == UPD_DOWNLOADING || st == UPD_VERIFYING || st == UPD_INSTALLING);
    const bool can_check = !busy_check && !busy_install && st != UPD_DONE;
    const bool can_install = st == UPD_DOWNLOADING || st == UPD_DONE || (st == UPD_AVAILABLE && g_upd.can_install);
    const bool en[6] = { can_check, can_install, !busy_install, !busy_install, true, !busy_install };
    bool act[6] = { false, false, false, false, false, false };

    ui_target_bottom(COL_BG);
    menu_nav(&g_set_cursor, 6, en);

    act[0] = button(30, 12, 260, 34, L("アップデートをさがす", "Check for updates"), 0.48f, COL_BTN, COL_WHITE, can_check);
    if (st == UPD_DOWNLOADING)
        act[1] = button(30, 50, 260, 34, L("ちゅうし", "Cancel"), 0.48f, COL_BTN_ALT, COL_TEXT, true);
    else if (st == UPD_DONE)
        act[1] = button(30, 50, 260, 34, L("再起動する", "Restart"), 0.48f, COL_GREEN, COL_WHITE, true);
    else
        act[1] = button(30, 50, 260, 34, L("インストールする", "Install"), 0.48f, COL_GREEN, COL_WHITE, can_install);

    snprintf(label, sizeof(label), L("起動時に自動チェック: %s", "Check at startup: %s"), g_save.auto_update ? "ON" : "OFF");
    act[2] = button(30, 92, 260, 30, label, 0.4f, COL_BTN_ALT, COL_TEXT, en[2]);
    snprintf(label, sizeof(label), L("じどう×(ひかえめな目印): %s", "Auto × (faint marks): %s"), g_save.auto_x ? "ON" : "OFF");
    act[3] = button(30, 126, 260, 30, label, 0.4f, COL_BTN_ALT, COL_TEXT, en[3]);
    /* always shown in both languages so it can be found whichever one is active */
    snprintf(label, sizeof(label), "言語 / Language: %s", g_lang == LANG_EN ? "English" : "日本語");
    act[4] = button(30, 160, 260, 30, label, 0.4f, COL_BTN_ALT, COL_TEXT, en[4]);
    act[5] = button(100, 198, 120, 32, L("もどる", "Back"), 0.5f, COL_BTN_ALT, COL_TEXT, en[5]);

    {   /* selection marker */
        static const float cy[6] = { 29, 67, 107, 141, 175, 214 };
        ui_sunflower_seed(g_set_cursor == 5 ? 82 : 16, cy[g_set_cursor], 8);
    }

    for (int i = 0; i < 6; i++) {
        if (act[i]) { g_set_cursor = i; g_tap_used = true; }
        if (key_pick(g_set_cursor, i, en[i])) act[i] = true;
    }
    if (act[0]) updater_check();
    if (act[1]) {
        if (st == UPD_DOWNLOADING) updater_cancel();
        else if (st == UPD_DONE) relaunch_after_update();
        else updater_install();
    }
    if (act[2]) { g_save.auto_update ^= 1; save_write(&g_save); }
    if (act[3]) { g_save.auto_x ^= 1; save_write(&g_save); }
    if (act[4]) {
        g_save.lang = (uint8_t)(g_lang == LANG_EN ? LANG_PREF_JA : LANG_PREF_EN);
        g_lang = lang_from_pref(g_save.lang);
        save_write(&g_save);
    }
    if (act[5] || (!busy_install && (g_down & KEY_B)))
        g_state = ST_TITLE;
}

static void draw_bottom(void)
{
    switch (g_state) {
    case ST_TITLE:  bottom_title(); break;
    case ST_SIZE:   bottom_size(); break;
    case ST_GAME:   bottom_game(); break;
    case ST_PAUSE:  bottom_pause(); break;
    case ST_RESULT: bottom_result(); break;
    case ST_HELP:   bottom_help(); break;
    case ST_SETTINGS: bottom_settings(); break;
    }
}

/* ------------------------------------------------------------ main loop */

static void update_timers(void)
{
    uint64_t now = osGetTime();
    uint64_t d = now - g_last_ms;
    g_last_ms = now;
    if (g_state == ST_GAME && d < 1000) g_elapsed_ms += d;

    if (g_toast_timer > 0) g_toast_timer--;
    if (g_mood_timer > 0 && --g_mood_timer == 0) g_mood = MOOD_NORMAL;

    /* throttled autosave while playing */
    if (g_state == ST_GAME && g_dirty && now - g_last_save_ms > 10000) save_game();
}

static void sync_power_policy(void)
{
    static bool locked = false;
    bool want = (g_upd.state == UPD_DOWNLOADING || g_upd.state == UPD_VERIFYING || g_upd.state == UPD_INSTALLING);
    if (want != locked) {
        aptSetHomeAllowed(!want);
        aptSetSleepAllowed(!want);
        locked = want;
    }
}

int main(void)
{
    osSetSpeedupEnable(true);
    save_ensure_dir();
    if (!ui_init()) {
        gfxExit();
        return 1;
    }
    updater_init();
    save_load(&g_save);
    g_lang = lang_from_pref(g_save.lang);
    for (int i = 0; i <= Q_MAX; i++) g_last_bank[i] = -1;
    hidSetRepeatParameters(18, 4);
    g_last_ms = osGetTime();
    g_last_save_ms = g_last_ms;

    if (g_save.auto_update && updater_configured()) updater_check();

    while (aptMainLoop() && !g_quit) {
        hidScanInput();
        g_down = hidKeysDown();
        g_down_rep = hidKeysDownRepeat();
        g_touch_down = (g_down & KEY_TOUCH) != 0;
        g_touch_held = (hidKeysHeld() & KEY_TOUCH) != 0;
        g_tap_used = false;
        if (g_touch_held) hidTouchRead(&g_tp);

        updater_get(&g_upd);
        sync_power_policy();
        if (g_state == ST_TITLE && !g_update_prompted && g_upd.state == UPD_AVAILABLE && g_upd.can_install) {
            g_update_prompted = true;
            enter_settings();
        }

        update_timers();

        ui_begin_frame();
        draw_bottom();   /* handles input; drawn first so the top screen sees the new state */
        draw_top();
        ui_end_frame();
        g_frame++;
    }

    if ((g_state == ST_GAME || g_state == ST_PAUSE) && !queens_is_solved(&g_board)) save_game();
    updater_exit();
    ui_exit();
    return 0;
}
