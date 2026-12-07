/* Hamdoku - hamster "Queens" puzzle for the Nintendo 3DS (CIA / 3DSX)
 *
 * Rules (same as Meowdoku / LinkedIn Queens): put exactly one hamster in every
 * row, every column and every coloured region; hamsters may not touch each
 * other, not even diagonally. */
#include <3ds.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "audio.h"
#include "config.h"
#include "lang.h"
#include "queens.h"
#include "save.h"
#include "synth.h"
#include "ui.h"
#include "updater.h"

/* ------------------------------------------------------------ globals */

typedef enum {
    ST_TITLE,
    ST_MODE,
    ST_SIZE,
    ST_GAME,
    ST_PAUSE,
    ST_RESULT,
    ST_FAILED,
    ST_HELP,
    ST_SETTINGS,
    ST_UPDATE,
    ST_TUTORIAL
} State;

#define MISTAKE_LIMIT 3     /* wrong hamsters before the player is disqualified */

static const char *size_caption(int mode, int n)
{
    static const char *const ja[Q_MAX + 1] = {
        "", "", "", "", "", "はじめて", "かんたん", "ふつう", "ちょいむず", "むずかしい", "げきむず"
    };
    static const char *const en[Q_MAX + 1] = {
        "", "", "", "", "", "Beginner", "Easy", "Normal", "Tricky", "Hard", "Expert"
    };
    (void)mode;
    return L(ja[n], en[n]);
}

static const char *mode_name(int mode)
{
    return mode == MODE_DUO ? L("デュオモード", "Duo Mode") : L("ノーマルモード", "Normal Mode");
}

static const char *mode_short(int mode)
{
    return mode == MODE_DUO ? L("デュオ", "Duo") : L("ノーマル", "Normal");
}

static State      g_state = ST_TITLE;
static bool       g_quit;
static int        g_frame;

static SaveData   g_save;
static QBoard     g_board;
static int        g_size = 6;
static int        g_mode = MODE_NORMAL;   /* mode chosen in the menu / being played */
static int        g_mistakes;             /* wrong hamsters placed in this game */
static bool       g_norecord;             /* carried on after being disqualified */
static bool       g_failed;               /* disqualified; waiting for the player to choose */
static bool       g_new_streak;
static int        g_sel = 0;
static uint16_t   g_hints;
static uint64_t   g_elapsed_ms, g_last_ms;
static bool       g_dirty;
static uint64_t   g_last_save_ms;
static bool       g_new_best;
static int        g_last_bank[MODE_COUNT][Q_MAX + 1];

static int        g_mood, g_mood_timer;
static char       g_toast[96];
static bool       g_toast_bad;
static int        g_toast_timer;

static int        g_menu_cursor;      /* title */
static int        g_mode_cursor;      /* 0 = normal, 1 = duo, 2 = back */
static int        g_size_cursor;      /* 0.. = board sizes, last = back */
static int        g_failed_cursor;
static int        g_help_page;
static int        g_pause_cursor;
static int        g_result_cursor;
static int        g_set_cursor;       /* settings: 0-5 toggles (2 per row), 6 = updates, 7 = back */
static int        g_set_col;
static int        g_upd_cursor;       /* update screen */
static State      g_update_back = ST_SETTINGS;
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
    g_toast_bad = false;
    g_toast_timer = 150;
}

static void toast_bad(const char *msg)
{
    toast(msg);
    g_toast_bad = true;
}

/* mode of the game on the board */
static int cur_mode(void) { return g_board.k == 2 ? MODE_DUO : MODE_NORMAL; }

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

static void sfx(int id) { audio_play(id); }

static void top_tutorial(void);
static void tutorial_start(void);

/* draws a button, returns true on the frame it is tapped */
static bool button(float x, float y, float w, float h, const char *label, float scale,
                   Color bg, Color fg, bool enabled)
{
    bool pressed = enabled && hit(x, y, w, h);
    float off = pressed ? 3.0f : 0.0f;
    ui_round_rect(x, y + 3, w, h - 3, 8, enabled ? COL_BTN_SIDE : COL_BTN_OFF_SIDE);
    ui_round_rect(x, y + off, w, h - 3, 8, enabled ? bg : COL_BTN_OFF);
    ui_text(label, x + w / 2, y + off + (h - 3) / 2, scale, enabled ? fg : COL_TEXT_OFF, UI_CENTER);
    bool t = enabled && tapped(x, y, w, h);
    if (t) sfx(SFX_SELECT);
    return t;
}

/* ---- button (key) navigation shared by the menus */

/* A is pressed while item i is the selected one (and enabled). */
static bool key_pick(int cur, int i, bool enabled)
{
    bool pick = enabled && cur == i && (g_down & KEY_A);
    if (pick) sfx(SFX_SELECT);
    return pick;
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
        if (!enabled || enabled[i]) { *cur = i; sfx(SFX_MOVE); return; }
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
    g_save.mistakes = (uint8_t)g_mistakes;
    g_save.no_record = g_norecord;
    g_save.failed = g_failed;
    g_save.board = g_board;
    save_write(&g_save);
    g_dirty = false;
    g_last_save_ms = osGetTime();
}

static void new_game(int mode, int n)
{
    queens_seed((uint32_t)(osGetTime() ^ svcGetSystemTick()));
    if (!queens_new_game_mode(&g_board, mode, n, &g_last_bank[mode][n])) return;
    g_mode = mode;
    g_size = n;
    g_sel = (n / 2) * n + n / 2;
    g_hints = 0;
    g_mistakes = 0;
    g_norecord = false;
    g_failed = false;
    g_elapsed_ms = 0;
    g_last_ms = osGetTime();
    g_new_best = false;
    g_new_streak = false;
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
    const int m = cur_mode();
    uint32_t sec = (uint32_t)(g_elapsed_ms / 1000);
    g_new_best = false;
    g_new_streak = false;
    if (!g_norecord) {     /* after a disqualification nothing is recorded */
        g_save.wins[m][g_size]++;
        if (g_hints == 0 && (g_save.best_time[m][g_size] == 0 || sec < g_save.best_time[m][g_size])) {
            g_save.best_time[m][g_size] = sec ? sec : 1;
            g_new_best = true;
        }
        if (g_save.streak[m] < 65535) g_save.streak[m]++;
        if (g_save.streak[m] > g_save.streak_best[m]) {
            g_save.streak_best[m] = g_save.streak[m];
            g_new_streak = g_save.streak[m] > 1;
        }
    }
    g_save.has_game = 0;
    g_save.failed = 0;
    save_write(&g_save);
    g_dirty = false;
    sfx(SFX_CLEAR);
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

/* the third wrong hamster ends the run: the streak is lost, the player picks what to do next */
static void disqualify(void)
{
    g_failed = true;
    g_save.streak[cur_mode()] = 0;
    g_failed_cursor = 0;
    set_mood(MOOD_WORRY, 100000);
    save_game();
    sfx(SFX_FAIL);
    g_state = ST_FAILED;
}

/* a hamster was put where the solution has none */
static void wrong_move(void)
{
    set_mood(MOOD_WORRY, 90);
    if (g_norecord) {
        toast_bad(L("そこは ちがうよ", "Not there!"));
        sfx(SFX_MISTAKE);
        return;
    }
    g_mistakes++;
    char msg[48];
    snprintf(msg, sizeof(msg), L("ミス! %d / %d", "Mistake! %d / %d"), g_mistakes, MISTAKE_LIMIT);
    toast_bad(msg);
    if (g_mistakes >= MISTAKE_LIMIT) disqualify();
    else sfx(SFX_MISTAKE);
}

/* Sets a cell. A hamster on a wrong cell counts as a mistake and turns into a x instead. */
static void apply_cell(int idx, int st)
{
    undo_push();
    if (st == CELL_HAMSTER && !queens_is_solution(&g_board, idx)) {
        g_board.state[idx] = CELL_MARK;
        g_dirty = true;
        wrong_move();
        return;
    }
    g_board.state[idx] = (uint8_t)st;
    after_change(idx);
    if (g_state == ST_GAME) sfx(st == CELL_HAMSTER ? SFX_PLACE : (st == CELL_MARK ? SFX_MARK : SFX_ERASE));
}

/* empty -> x -> hamster -> empty */
static void cycle_cell(int idx)
{
    apply_cell(idx, (g_board.state[idx] + 1) % 3);
}

static void set_cell(int idx, int st)
{
    if (g_board.state[idx] == st) return;
    apply_cell(idx, st);
}

static void do_hint(void)
{
    undo_push();
    int idx = queens_hint(&g_board);
    if (idx < 0) { g_undo_n--; return; }
    g_sel = idx;
    g_hints++;
    sfx(SFX_HINT);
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

static void enter_mode(void)
{
    g_mode_cursor = g_mode;
    g_state = ST_MODE;
}

static void enter_size(void)
{
    const int nsz = queens_max_size(g_mode) - queens_min_size(g_mode) + 1;
    g_size_cursor = g_size - queens_min_size(g_mode);
    if (g_size_cursor < 0 || g_size_cursor >= nsz) g_size_cursor = 0;
    g_state = ST_SIZE;
}

/* the useful item first: Install when an update is waiting, otherwise "check" */
static void enter_settings(void)
{
    g_set_cursor = 0;
    g_set_col = 0;
    g_state = ST_SETTINGS;
}

/* the update screen; `back` is where its Back button returns to */
static void enter_update(State back)
{
    g_update_back = back;
    g_upd_cursor = (g_upd.state == UPD_AVAILABLE && g_upd.can_install) ? 1 : 0;
    g_state = ST_UPDATE;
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
    const Color dark = COL_BOARD;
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
        ui_rect(l->x + (float)k * cs - 0.5f, l->y, 1.0f, cs * n, BOARD_A(70));
        ui_rect(l->x, l->y + (float)k * cs - 0.5f, cs * n, 1.0f, BOARD_A(70));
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
            ui_cross(cx, cy, cs * 0.2f, cs * 0.07f + 1.0f, BOARD_A(215));
        } else if (auto_x && queens_is_attacked(b, i)) {
            ui_cross(cx, cy, cs * 0.14f, 1.5f, BOARD_A(90));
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
    {   /* never played yet: point at the tutorial */
        unsigned total = 0;
        for (int m = 0; m < MODE_COUNT; m++) for (int n = 0; n <= Q_MAX; n++) total += g_save.wins[m][n];
        if (total == 0 && !g_save.has_game) {
            ui_text(L("はじめてなら「あそびかた」の", "New here? Try the tutorial"), 290, 180, 0.36f, COL_TEXT_SOFT, UI_CENTER);
            ui_text(L("チュートリアルへ!", "under How to Play!"), 290, 194, 0.36f, COL_TEXT_SOFT, UI_CENTER);
        }
    }
    top_update_notice(206);
}

static void top_game(void)
{
    char buf[64], tm[16];
    const int n = g_board.n, k = g_board.k == 2 ? 2 : 1;
    const int placed = queens_count_hamsters(&g_board);

    ui_target_top(COL_BG);
    ui_rect(0, 0, TOP_W, 28, COL_BTN);
    ui_text("Hamdoku", 14, 14, 0.55f, COL_WHITE, UI_LEFT);
    snprintf(buf, sizeof(buf), "%s  %d × %d", mode_short(cur_mode()), n, n);
    ui_text(buf, 386, 14, 0.5f, COL_WHITE, UI_RIGHT);

    int mood = g_mood_timer > 0 ? g_mood : MOOD_NORMAL;
    if (g_state == ST_PAUSE) mood = MOOD_SLEEP;
    ui_hamster(92, 100, 40, mood, g_frame);

    ui_round_rect(190, 40, 194, 112, 12, COL_CELL);
    fmt_time(tm, sizeof(tm), (uint32_t)(g_elapsed_ms / 1000));
    ui_text(L("タイム", "Time"), 206, 56, 0.42f, COL_TEXT_SOFT, UI_LEFT);
    ui_text(tm, 370, 67, 1.0f, COL_TEXT, UI_RIGHT);

    /* one slot per hamster (two rows in Duo Mode) */
    ui_text(L("ハムスター", "Hamsters"), 206, 91, 0.42f, COL_TEXT_SOFT, UI_LEFT);
    {
        float step = 164.0f / (float)n;
        if (step > 22) step = 22;
        float icon = step * 0.95f;
        if (k == 2 && icon > 15) icon = 15;
        float x0 = 206 + step / 2;
        for (int i = 0; i < k * n; i++) {
            float cx = x0 + (float)(i % n) * step;
            float cy = k == 1 ? 116.0f : 109.0f + (float)(i / n) * 16.0f;
            if (i < placed) ui_hamster_icon(cx, cy, icon, false);
            else ui_circle(cx, cy, icon * 0.32f, COL_BG_DARK);
        }
    }

    /* mistakes (3 and you are out) and hints */
    if (g_norecord) {
        ui_text(L("記録なし", "No record"), 206, 143, 0.4f, COL_WRONG, UI_LEFT);
    } else {
        const char *lbl = L("ミス", "Misses");
        ui_text(lbl, 206, 143, 0.4f, COL_TEXT_SOFT, UI_LEFT);
        float x = 206 + ui_text_width(lbl, 0.4f) + 12;
        for (int i = 0; i < MISTAKE_LIMIT; i++)
            ui_circle(x + (float)i * 14, 143, 5, i < g_mistakes ? COL_WRONG : COL_BG_DARK);
    }
    snprintf(buf, sizeof(buf), L("ヒント %u", "Hints %u"), (unsigned)g_hints);
    ui_text(buf, 370, 143, 0.4f, COL_TEXT_SOFT, UI_RIGHT);

    /* rules reminder */
    ui_round_rect(14, 160, 372, 38, 10, COL_BG_DARK);
    if (k == 2)
        ui_text(L("たて・よこ・いろ ごとに ハムスターは 2ひき!", "Two hamsters per row, column and colour!"),
                200, 172, 0.4f, COL_TEXT, UI_CENTER);
    else
        ui_text(L("たて・よこ・いろ ごとに ハムスターは 1ぴき!", "One hamster per row, column and colour!"),
                200, 172, 0.4f, COL_TEXT, UI_CENTER);
    ui_text(L("ハムスター同士は ななめでも となりあっちゃダメ", "Hamsters can't touch, not even diagonally"),
            200, 188, 0.4f, COL_TEXT, UI_CENTER);

    if (g_toast_timer > 0) banner(206, g_toast, g_toast_bad ? COL_WRONG : COL_TOAST);
    else top_update_notice(206);
}

static void top_result(void)
{
    char buf[96], tm[16];
    const int m = cur_mode();
    ui_target_top(COL_BG);
    for (int i = 0; i < 14; i++)
        ui_sunflower_seed(20 + i * 28, 24 + (i * 37) % 30 + (g_frame / 3 + i * 13) % 60, 7);
    ui_hamster(100, 130, 52, MOOD_HAPPY, g_frame);
    ui_text(L("クリア!", "Cleared!"), 292, 50, 1.3f, COL_BTN, UI_CENTER);
    ui_text(mode_name(m), 292, 78, 0.42f, COL_TEXT_SOFT, UI_CENTER);
    fmt_time(tm, sizeof(tm), (uint32_t)(g_elapsed_ms / 1000));
    snprintf(buf, sizeof(buf), L("%d × %d    タイム %s", "%d × %d    Time %s"), g_size, g_size, tm);
    ui_text(buf, 292, 104, 0.5f, COL_TEXT, UI_CENTER);
    snprintf(buf, sizeof(buf), L("ヒント %u 回", "Hints used: %u"), (unsigned)g_hints);
    ui_text(buf, 292, 128, 0.45f, COL_TEXT, UI_CENTER);
    if (g_norecord) {
        ui_text(L("(失格したので記録なし)", "(Disqualified: no record)"), 292, 160, 0.42f, COL_WRONG, UI_CENTER);
        return;
    }
    if (g_new_best) {
        ui_text(L("★ ベストタイム こうしん! ★", "★ New best time! ★"), 292, 156, 0.5f, COL_WRONG, UI_CENTER);
    } else if (g_hints) {
        ui_text(L("(ヒントを使ったのでベスト記録なし)", "(No best record: hints were used)"), 292, 156, 0.4f, COL_TEXT_SOFT, UI_CENTER);
    } else if (g_save.best_time[m][g_size]) {
        fmt_time(tm, sizeof(tm), g_save.best_time[m][g_size]);
        snprintf(buf, sizeof(buf), L("ベスト %s", "Best %s"), tm);
        ui_text(buf, 292, 156, 0.45f, COL_TEXT_SOFT, UI_CENTER);
    }
    snprintf(buf, sizeof(buf), L("れんぞくクリア %u回 (ベスト %u回)", "Streak: %u (best %u)"),
             (unsigned)g_save.streak[m], (unsigned)g_save.streak_best[m]);
    ui_text(buf, 292, 184, 0.45f, COL_TEXT, UI_CENTER);
    if (g_new_streak)
        ui_text(L("★ れんぞくクリア しんきろく! ★", "★ New best streak! ★"), 292, 208, 0.42f, COL_WRONG, UI_CENTER);
}

/* "Streak 3 (best 7)" for a mode */
static void streak_text(char *out, size_t cap, int mode)
{
    snprintf(out, cap, L("れんぞくクリア %u回 (ベスト %u回)", "Streak: %u (best %u)"),
             (unsigned)g_save.streak[mode], (unsigned)g_save.streak_best[mode]);
}

static void top_mode(void)
{
    char buf[64];
    ui_target_top(COL_BG);
    ui_rect(0, 0, TOP_W, 28, COL_BTN);
    ui_text(L("モード", "Mode"), 14, 14, 0.55f, COL_WHITE, UI_LEFT);
    ui_hamster(56, 132, 38, MOOD_NORMAL, g_frame);
    ui_round_rect(120, 38, 272, 184, 12, COL_CELL);
    for (int m = 0; m < MODE_COUNT; m++) {
        float y = 46 + (float)m * 52;
        if (g_mode_cursor == m) ui_round_rect(126, y - 2, 260, 48, 8, COL_BG_DARK);
        ui_text(mode_name(m), 138, y + 12, 0.5f, COL_TEXT, UI_LEFT);
        streak_text(buf, sizeof(buf), m);
        ui_text(buf, 138, y + 34, 0.42f, COL_TEXT_SOFT, UI_LEFT);
    }
    ui_text_wrapped(L("まちがえて ハムスターをおくと ミス。\n3回で失格! やり直すか、記録なしで\n続けるか えらべるよ。",
                      "A hamster on a wrong cell is a mistake.\n3 mistakes and you're out: retry, or\ncarry on without a record."),
                    134, 154, 250, 0.38f, COL_TEXT_SOFT);
}

static void top_size(void)
{
    char buf[64];
    ui_target_top(COL_BG);
    ui_rect(0, 0, TOP_W, 28, COL_BTN);
    ui_text(L("おおきさ", "Size"), 14, 14, 0.55f, COL_WHITE, UI_LEFT);
    ui_text(mode_name(g_mode), 386, 14, 0.5f, COL_WHITE, UI_RIGHT);
    ui_hamster(100, 132, 46, MOOD_NORMAL, g_frame);
    ui_text(L("どの大きさにする?", "Pick a board size"), 290, 100, 0.55f, COL_TEXT, UI_CENTER);
    ui_text(g_mode == MODE_DUO ? L("デュオモードは 9×9 と 10×10 だけ", "Duo Mode: 9×9 and 10×10 only")
                               : L("大きいほど むずかしいよ", "Bigger boards are harder"),
            290, 128, 0.42f, COL_TEXT_SOFT, UI_CENTER);
    streak_text(buf, sizeof(buf), g_mode);
    ui_text(buf, 290, 160, 0.45f, COL_TEXT, UI_CENTER);
}

static void top_failed(void)
{
    ui_target_top(COL_BG);
    ui_rect(0, 0, TOP_W, 28, COL_WRONG);
    ui_text(L("しっぱい…", "Disqualified"), 14, 14, 0.55f, COL_WHITE, UI_LEFT);
    ui_hamster(100, 132, 46, MOOD_WORRY, g_frame);
    ui_text(L("3回まちがえたので 失格です", "3 mistakes: you're out!"), 290, 92, 0.5f, COL_TEXT, UI_CENTER);
    ui_text(L("れんぞくクリアは 0 になりました", "Your streak was reset to 0."), 290, 124, 0.42f, COL_TEXT_SOFT, UI_CENTER);
    ui_text_wrapped(L("下の画面で えらんでね。\n・新しい問題で やり直す\n・この問題を 記録なしで続ける",
                      "Choose on the lower screen:\n- retry with a new puzzle\n- carry on without a record"),
                    190, 150, 200, 0.38f, COL_TEXT_SOFT);
}

static void top_help(void)
{
    QBoard ex;
    char buf[16];
    ui_target_top(COL_BG);
    ui_rect(0, 0, TOP_W, 28, COL_BTN);
    ui_text(L("あそびかた", "How to Play"), 14, 14, 0.55f, COL_WHITE, UI_LEFT);
    snprintf(buf, sizeof(buf), "%d / 2", g_help_page + 1);
    ui_text(buf, 386, 14, 0.45f, COL_WHITE, UI_RIGHT);

    if (g_help_page == 1) {
        ui_round_rect(14, 38, 372, 190, 12, COL_CELL);
        ui_text_wrapped(L("【デュオモード】\n"
                          "たて・よこ・いろ ごとに ハムスターを 2ひき ずつ。\n"
                          "くっつかないルールは ノーマルと同じ。9×9 と 10×10。\n\n"
                          "【ミスと失格】\n"
                          "まちがった場所に ハムスターをおくと ミス(×になります)。\n"
                          "3回で失格! 新しい問題で やり直すか、記録なしで続けるか えらべます。\n\n"
                          "【れんぞくクリア】\n"
                          "失格せずにクリアした回数を、モードごとに記録します。",
                          "[Duo Mode]\n"
                          "TWO hamsters in every row, column and colour region.\n"
                          "They still may not touch. Boards: 9×9 and 10×10.\n\n"
                          "[Mistakes]\n"
                          "A hamster on a wrong cell is a mistake (it becomes a ×).\n"
                          "3 mistakes and you're out: retry with a new puzzle, or carry on without a record.\n\n"
                          "[Streak]\n"
                          "Clears in a row without being disqualified are recorded per mode."),
                        28, 46, 344, 0.37f, COL_TEXT);
        return;
    }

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

static const char *theme_name(int t)
{
    switch (t) {
    case THEME_COCOA:    return L("ココア", "Cocoa");
    case THEME_MIDNIGHT: return L("ミッドナイト", "Midnight");
    default:             return L("通常", "Normal");
    }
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

static void top_update(void)
{
    char buf[400], ver[48];
    ui_target_top(COL_BG);
    ui_rect(0, 0, TOP_W, 28, COL_BTN);
    ui_text(L("アップデート", "Update"), 14, 14, 0.55f, COL_WHITE, UI_LEFT);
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

static void top_settings(void)
{
    char buf[48];
    ui_target_top(COL_BG);
    ui_rect(0, 0, TOP_W, 28, COL_BTN);
    ui_text(L("設定", "Settings"), 14, 14, 0.55f, COL_WHITE, UI_LEFT);
    snprintf(buf, sizeof(buf), "Ver %s", APP_VERSION);
    ui_text(buf, 386, 14, 0.45f, COL_WHITE, UI_RIGHT);

    ui_hamster(66, 132, 38, MOOD_NORMAL, g_frame);
    ui_round_rect(120, 38, 272, 184, 12, COL_CELL);
    ui_text(L("テーマ", "Theme"), 134, 54, 0.45f, COL_TEXT, UI_LEFT);
    for (int t = 0; t < THEME_COUNT; t++) {          /* swatches, the active one is outlined */
        const Theme *th = ui_theme(t);
        float x = 134 + (float)t * 84;
        if (g_save.theme == t) ui_round_rect(x - 3, 66, 78, 54, 9, COL_TEXT);
        ui_round_rect(x, 69, 72, 48, 7, th->bg);
        ui_round_rect(x + 6, 75, 60, 14, 5, th->btn);
        ui_round_rect(x + 6, 94, 38, 8, 3, th->text);
        ui_circle(x + 56, 106, 5, th->green);
    }
    snprintf(buf, sizeof(buf), "%s", theme_name(g_save.theme));
    ui_text(buf, 256, 134, 0.45f, COL_TEXT_SOFT, UI_CENTER);
    if (audio_available())
        ui_text(L("BGM・効果音を切り替えられます", "BGM and sound effects can be switched"), 256, 160, 0.38f, COL_TEXT_SOFT, UI_CENTER);
    else
        ui_text_wrapped(L("サウンドが使えません\n(SDカードの 3ds/dspfirm.cdc が必要です)",
                          "Sound is unavailable\n(needs 3ds/dspfirm.cdc on the SD card)"),
                        134, 152, 244, 0.38f, COL_WRONG);
    if (g_upd.state == UPD_AVAILABLE || g_upd.state == UPD_DONE)
        ui_text(L("★ アップデートがあります", "★ An update is available"), 256, 200, 0.4f, COL_GREEN_DK, UI_CENTER);
}

static void draw_top(void)
{
    switch (g_state) {
    case ST_TITLE:  top_title(); break;
    case ST_MODE:   top_mode(); break;
    case ST_SIZE:   top_size(); break;
    case ST_GAME:
    case ST_PAUSE:  top_game(); break;
    case ST_RESULT: top_result(); break;
    case ST_FAILED: top_failed(); break;
    case ST_HELP:   top_help(); break;
    case ST_SETTINGS: top_settings(); break;
    case ST_UPDATE: top_update(); break;
    case ST_TUTORIAL: top_tutorial(); break;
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
            case 0: enter_mode(); break;
            case 1:
                g_board = g_save.board;
                g_size = g_board.n;
                g_mode = cur_mode();
                g_sel = (g_size / 2) * g_size + g_size / 2;
                g_hints = g_save.hints;
                g_mistakes = g_save.mistakes;
                g_norecord = g_save.no_record != 0;
                g_failed = g_save.failed != 0;
                g_failed_cursor = 0;
                g_elapsed_ms = (uint64_t)g_save.elapsed * 1000;
                g_last_ms = osGetTime();
                g_new_best = false;
                g_new_streak = false;
                set_mood(g_failed ? MOOD_WORRY : MOOD_NORMAL, g_failed ? 100000 : 0);
                undo_clear();
                g_state = g_failed ? ST_FAILED : ST_GAME;
                break;
            case 2: g_help_page = 0; g_state = ST_HELP; break;
            case 3: enter_settings(); break;
            case 4: g_quit = true; break;
            }
            return;
        }
    }
    menu_nav(&g_menu_cursor, 5, enabled);
}

static void bottom_mode(void)
{
    ui_target_bottom(COL_BG);
    menu_nav(&g_mode_cursor, 3, NULL);
    for (int m = 0; m < MODE_COUNT; m++) {
        float y = 14 + (float)m * 84;
        if (g_mode_cursor == m) ui_round_rect(21, y - 3, 278, 76, 12, COL_TEXT);
        if (button(24, y, 272, 70, "", 0.5f, m == MODE_DUO ? COL_RED_BTN : COL_BTN, COL_WHITE, true) ||
            key_pick(g_mode_cursor, m, true)) {
            g_mode = m;
            enter_size();
            return;
        }
        ui_text(mode_name(m), 160, y + 26, 0.6f, COL_WHITE, UI_CENTER);
        ui_text(m == MODE_DUO ? L("たて・よこ・いろに 2ひきずつ (9×9 / 10×10)", "2 per row, column, colour (9×9 / 10×10)")
                              : L("たて・よこ・いろに 1ぴきずつ (5×5〜10×10)", "1 per row, column, colour (5×5 - 10×10)"),
                160, y + 53, 0.32f, COL_WHITE, UI_CENTER);
    }
    if (g_mode_cursor == 2) ui_sunflower_seed(82, 212, 9);
    if (button(100, 196, 120, 32, L("もどる", "Back"), 0.5f, COL_BTN_ALT, COL_TEXT, true) ||
        key_pick(g_mode_cursor, 2, true) || (g_down & KEY_B))
        g_state = ST_TITLE;
}

static void bottom_size(void)
{
    char buf[48], tm[16];
    const int lo = queens_min_size(g_mode), nsz = queens_max_size(g_mode) - lo + 1;
    const int cols = nsz > 4 ? 2 : 1, back = nsz;
    int c = g_size_cursor;
    ui_target_bottom(COL_BG);

    /* keys: the sizes form a grid (2 columns, or one when there are few), "back" is below it */
    if (g_down_rep & KEY_RIGHT) { if (cols == 2 && c < back && c % 2 == 0 && c + 1 < nsz) c++; }
    if (g_down_rep & KEY_LEFT)  { if (cols == 2 && c < back && c % 2 == 1) c--; }
    if (g_down_rep & KEY_DOWN)  { if (c < back) c = (c + cols < nsz) ? c + cols : back; }
    if (g_down_rep & KEY_UP)    { if (c == back) c = ((nsz - 1) / cols) * cols; else if (c >= cols) c -= cols; }
    g_size_cursor = c;

    for (int i = 0; i < nsz; i++) {
        const int n = lo + i;
        const float w = cols == 2 ? 148.0f : 296.0f;
        float x = cols == 2 ? 12 + (float)(i % 2) * 156 : 12, y = 10 + (float)(i / cols) * 62;
        Color bg = g_mode == MODE_DUO ? (i == 0 ? COL_BTN : COL_RED_BTN)
                                      : (i < 2 ? COL_GREEN : (i < 4 ? COL_BTN : COL_RED_BTN));
        if (g_size_cursor == i) ui_round_rect(x - 3, y - 3, w + 6, 60, 11, COL_TEXT);
        snprintf(buf, sizeof(buf), "%d × %d", n, n);
        if (button(x, y, w, 54, "", 0.5f, bg, COL_WHITE, true) || key_pick(g_size_cursor, i, true)) {
            new_game(g_mode, n);
            return;
        }
        ui_text(buf, x + w / 2, y + 18, 0.62f, COL_WHITE, UI_CENTER);
        if (g_save.best_time[g_mode][n]) {
            fmt_time(tm, sizeof(tm), g_save.best_time[g_mode][n]);
            snprintf(buf, sizeof(buf), L("%s   ベスト %s", "%s   Best %s"), size_caption(g_mode, n), tm);
        } else {
            snprintf(buf, sizeof(buf), "%s", size_caption(g_mode, n));
        }
        ui_text(buf, x + w / 2, y + 40, 0.32f, COL_WHITE, UI_CENTER);
    }
    if (g_size_cursor == back) ui_sunflower_seed(82, 216, 9);
    if (button(100, 200, 120, 32, L("もどる", "Back"), 0.5f, COL_BTN_ALT, COL_TEXT, true) ||
        key_pick(g_size_cursor, back, true) || (g_down & KEY_B))
        enter_mode();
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
    snprintf(buf, sizeof(buf), "%d / %d", queens_count_hamsters(&g_board), (g_board.k == 2 ? 2 : 1) * n);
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
    case 2: enter_mode(); break;
    case 3: g_state = ST_TITLE; break;
    }
}

static void bottom_result(void)
{
    QBoard shown = g_board;
    Layout l = board_layout(&shown, 8, 8, 150);
    const char *labels[3] = { L("もういちど", "Play again"), L("モード・おおきさ", "Mode / size"), L("タイトルへ", "Title") };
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
    case 0: new_game(cur_mode(), g_size); break;
    case 1: enter_mode(); break;
    case 2: g_state = ST_TITLE; break;
    }
}

/* disqualified: retry with a new puzzle, or carry on with this one without a record */
static void bottom_failed(void)
{
    const char *labels[2] = { L("やり直す(新しい問題)", "Retry (new puzzle)"), L("記録なしで続ける", "Continue without record") };
    int chosen = -1;

    ui_target_bottom(COL_BG);
    menu_nav(&g_failed_cursor, 2, NULL);
    for (int i = 0; i < 2; i++) {
        float y = 24 + (float)i * 62;
        bool act = button(34, y, 260, 48, labels[i], 0.46f, i == 0 ? COL_BTN : COL_BTN_ALT,
                          i == 0 ? COL_WHITE : COL_TEXT, true);
        if (g_failed_cursor == i) ui_sunflower_seed(18, y + 24, 9);
        if (act) { g_failed_cursor = i; g_tap_used = true; }
        if (act || key_pick(g_failed_cursor, i, true)) chosen = i;
    }
    ui_text_wrapped(L("「記録なし」だと、タイム・クリア数・\nれんぞくクリアは記録されません。",
                      "With no record, the time, win count and\nstreak are not saved."),
                    20, 162, 290, 0.36f, COL_TEXT_SOFT);

    if (chosen == 0) {
        new_game(cur_mode(), g_size);
    } else if (chosen == 1) {
        g_norecord = true;
        g_failed = false;
        g_last_ms = osGetTime();
        set_mood(MOOD_NORMAL, 0);
        g_state = ST_GAME;
        save_game();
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
    if (g_down_rep & KEY_RIGHT) g_help_page = 1;
    if (g_down_rep & KEY_LEFT) g_help_page = 0;
    if (button(30, 164, 260, 30, L("チュートリアル (4×4)", "Tutorial (4×4)"), 0.45f, COL_GREEN, COL_WHITE, true) ||
        (g_down & KEY_X)) {
        tutorial_start();
        return;
    }
    if (button(170, 202, 120, 30, g_help_page == 0 ? L("つぎへ >", "Next >") : L("< まえへ", "< Prev"),
               0.45f, COL_BTN, COL_WHITE, true))
        g_help_page ^= 1;
    if (button(30, 202, 120, 30, L("もどる", "Back"), 0.5f, COL_BTN_ALT, COL_TEXT, true) || (g_down & KEY_B))
        g_state = ST_TITLE;
}

/* ------------------------------------------------------------ tutorial */

/* Part 1: a small 4x4 board with 3 colours (one hamster per colour, none sharing a row or column,
 * none touching): every step has exactly one possible cell. Part 2: a real 4x4 board with 4 colours. */
typedef enum { TUT_INFO, TUT_TAP, TUT_FREE } TutKind;

typedef struct {
    TutKind kind;
    int target;               /* TUT_TAP: the cell to put a hamster on */
    const char *ja, *en;
} TutStep;

static const uint8_t TUT_REGION_A[16] = { 0, 0, 0, 0,   0, 0, 2, 0,   2, 2, 2, 0,   2, 1, 2, 2 };
static const uint8_t TUT_REGION_B[16] = { 2, 1, 0, 0,   2, 2, 3, 0,   2, 2, 3, 0,   2, 3, 3, 0 };
static const uint8_t TUT_SOLUTION_B[4] = { 1, 3, 0, 2 };

static const TutStep TUT_STEPS[] = {
    { TUT_INFO, -1,
      "チュートリアル 1/2\nまずは かんたんな 4×4・3色 で れんしゅう!\n\nルール\n・同じ色の中に ハムスターは 1ぴき\n・同じ たて・よこ には おけない\n・ななめでも となりあってはダメ",
      "Tutorial 1/2\nFirst, a small 4×4 board with 3 colours.\n\nRules\n- One hamster in each colour\n- Never two in the same row or column\n- Hamsters can't touch, even diagonally" },
    { TUT_TAP, 13,
      "この色は 1マスだけ。ハムスターは ここにしか おけないね。\n\nひかっているマスを タップすると ×、もう1回タップすると ハムスターが おけるよ。",
      "This colour has only one cell, so the hamster has to go there.\n\nTap the glowing cell once for a ×, and once more for a hamster." },
    { TUT_TAP, 6,
      "ハムスターの たて・よこ・となりには もう おけないので、うすい × が出たよ。\n\nつぎの色は おける場所が ここだけ! ひかっているマスに ハムスターを おこう。",
      "The faint × marks cells that hamster rules out: its row, its column and its neighbours.\n\nNext colour: only this cell is left. Put a hamster on the glowing cell." },
    { TUT_TAP, 0,
      "のこりの色も おけるのは ここだけ! ひかっているマスに さいごのハムスターを おいてね。",
      "The last colour fits in one cell too. Put the last hamster on the glowing cell." },
    { TUT_INFO, -1,
      "3色すべてに 1ぴきずつ おけたね!\n\nつぎは 本物のルールだよ。",
      "One hamster in every colour - well done!\n\nNow for the real rules." },
    { TUT_INFO, -1,
      "チュートリアル 2/2\n本物のルール:\nたて・よこ・色 ごとに ハムスターは 1ぴき。4×4 なら ぜんぶで 4ひき!\n\n(ななめに となりあえないのは おなじ)",
      "Tutorial 2/2\nThe real rules:\nONE hamster in every row, every column and every colour. On 4×4 that is 4 hamsters.\n\n(Hamsters still can't touch.)" },
    { TUT_FREE, -1,
      "じぶんで といてみよう!\nこまったら「ヒント」ボタン。\n\nまちがった場所に おくと『ミス』(×になるよ)。ほんばんでは 3回で失格!",
      "Solve it yourself!\nStuck? Press Hint.\n\nA hamster on a wrong cell is a mistake (it becomes a ×). In a real game 3 mistakes disqualify you!" },
    { TUT_INFO, -1,
      "クリア! チュートリアル かんりょう!\n\nメニューの「はじめる」で あそぼう。\nデュオモードは 1列に 2ひき ずつだよ。",
      "Cleared! Tutorial complete.\n\nPress Start in the menu to play.\nDuo Mode puts TWO hamsters on every line." },
};
#define TUT_STEP_COUNT ((int)(sizeof(TUT_STEPS) / sizeof(TUT_STEPS[0])))

static QBoard g_tut_board;
static int    g_tut_step;

static void tut_load_board(int part)
{
    memset(&g_tut_board, 0, sizeof(g_tut_board));
    g_tut_board.n = 4;
    g_tut_board.k = 1;
    memcpy(g_tut_board.region, part == 0 ? TUT_REGION_A : TUT_REGION_B, 16);
    if (part == 1) memcpy(g_tut_board.solution, TUT_SOLUTION_B, 4);
}

static void tut_goto(int step)
{
    g_tut_step = step;
    if (step == 0) tut_load_board(0);
    if (step == 5) tut_load_board(1);
    g_toast_timer = 0;
    set_mood(step == TUT_STEP_COUNT - 1 ? MOOD_HAPPY : MOOD_NORMAL, step == TUT_STEP_COUNT - 1 ? 100000 : 0);
}

static void tutorial_start(void)
{
    g_sel = 5;
    tut_goto(0);
    g_state = ST_TUTORIAL;
}

/* a tap (or A) on a board cell */
static void tut_tap(int idx)
{
    const TutStep *st = &TUT_STEPS[g_tut_step];
    uint8_t *cell = &g_tut_board.state[idx];

    if (st->kind == TUT_INFO) return;
    if (st->kind == TUT_TAP) {
        if (idx != st->target) {
            toast(L("ひかっているマスを タップしてね", "Tap the glowing cell"));
            return;
        }
        *cell = (uint8_t)(*cell == CELL_EMPTY ? CELL_MARK : CELL_HAMSTER);
        sfx(*cell == CELL_HAMSTER ? SFX_PLACE : SFX_MARK);
        if (*cell == CELL_HAMSTER) { set_mood(MOOD_HAPPY, 60); tut_goto(g_tut_step + 1); }
        return;
    }
    /* free play on the real board */
    const uint8_t next = (uint8_t)((*cell + 1) % 3);
    if (next == CELL_HAMSTER && !queens_is_solution(&g_tut_board, idx)) {
        *cell = CELL_MARK;
        set_mood(MOOD_WORRY, 90);
        toast_bad(L("ミス! (ほんばんでは 3回で失格)", "Mistake! (3 of these end a real game)"));
        sfx(SFX_MISTAKE);
        return;
    }
    *cell = next;
    sfx(next == CELL_HAMSTER ? SFX_PLACE : (next == CELL_MARK ? SFX_MARK : SFX_ERASE));
    if (queens_is_solved(&g_tut_board)) { sfx(SFX_CLEAR); tut_goto(g_tut_step + 1); }
}

static void top_tutorial(void)
{
    char buf[24];
    const TutStep *st = &TUT_STEPS[g_tut_step];
    ui_target_top(COL_BG);
    ui_rect(0, 0, TOP_W, 28, COL_BTN);
    ui_text(L("チュートリアル", "Tutorial"), 14, 14, 0.55f, COL_WHITE, UI_LEFT);
    snprintf(buf, sizeof(buf), "%d / %d", g_tut_step + 1, TUT_STEP_COUNT);
    ui_text(buf, 386, 14, 0.45f, COL_WHITE, UI_RIGHT);

    int mood = g_mood_timer > 0 ? g_mood : MOOD_NORMAL;
    ui_hamster(62, 132, 36, mood, g_frame);
    ui_round_rect(112, 38, 280, 160, 12, COL_CELL);
    ui_text_wrapped(L(st->ja, st->en), 124, 46, 258, 0.4f, COL_TEXT);
    if (g_toast_timer > 0) banner(206, g_toast, g_toast_bad ? COL_WRONG : COL_TOAST);
    else ui_text(L("B: やめる", "B: quit"), 386, 214, 0.34f, COL_TEXT_SOFT, UI_RIGHT);
}

static void bottom_tutorial(void)
{
    const TutStep *st = &TUT_STEPS[g_tut_step];
    Layout l = board_layout(&g_tut_board, 4, 8, BOARD_AREA);
    const bool last = g_tut_step == TUT_STEP_COUNT - 1;
    const bool auto_x = (g_tut_step >= 2 && g_tut_step <= 4) || (g_tut_step >= 5 && g_save.auto_x);

    ui_target_bottom(COL_BG);
    draw_board(&g_tut_board, &l, st->kind != TUT_INFO, auto_x, true);
    if (st->kind == TUT_TAP) {                      /* the cell to use pulses */
        float x = l.x + (float)(st->target % 4) * (float)l.cs, y = l.y + (float)(st->target / 4) * (float)l.cs;
        float t = 3.0f + 2.0f * sinf((float)g_frame * 0.18f);
        ui_rect(x, y, (float)l.cs, t, COL_WRONG);
        ui_rect(x, y + (float)l.cs - t, (float)l.cs, t, COL_WRONG);
        ui_rect(x, y, t, (float)l.cs, COL_WRONG);
        ui_rect(x + (float)l.cs - t, y, t, (float)l.cs, COL_WRONG);
    }

    /* board input */
    if (st->kind != TUT_INFO) {
        if (g_touch_down && !g_tap_used && g_tp.px >= l.x && g_tp.px < l.x + (float)(l.cs * 4) &&
            g_tp.py >= l.y && g_tp.py < l.y + (float)(l.cs * 4)) {
            g_sel = (int)((g_tp.py - l.y) / (float)l.cs) * 4 + (int)((g_tp.px - l.x) / (float)l.cs);
            g_tap_used = true;
            tut_tap(g_sel);
        }
        {
            int r = g_sel / 4, c = g_sel % 4;
            if ((g_down_rep & KEY_UP) && r > 0) r--;
            if ((g_down_rep & KEY_DOWN) && r < 3) r++;
            if ((g_down_rep & KEY_LEFT) && c > 0) c--;
            if ((g_down_rep & KEY_RIGHT) && c < 3) c++;
            g_sel = r * 4 + c;
        }
        if (g_down & KEY_A) tut_tap(g_sel);
        if ((g_down & KEY_B) && g_tut_board.state[g_sel] != CELL_EMPTY && st->kind == TUT_FREE) g_tut_board.state[g_sel] = CELL_EMPTY;
    }

    /* side buttons */
    if (st->kind == TUT_FREE && button(236, 42, 80, 36, L("ヒント", "Hint"), 0.45f, COL_BTN_ALT, COL_TEXT, true)) {
        if (queens_hint(&g_tut_board) >= 0) {
            sfx(SFX_HINT);
            if (queens_is_solved(&g_tut_board)) { sfx(SFX_CLEAR); tut_goto(g_tut_step + 1); }
        }
    }
    if (st->kind == TUT_INFO &&
        (button(228, 96, 92, 44, last ? L("おわる", "Finish") : L("つぎへ >", "Next >"), 0.48f, COL_GREEN, COL_WHITE, true) ||
         (g_down & KEY_A))) {
        if (last) g_state = ST_HELP;
        else tut_goto(g_tut_step + 1);
        return;
    }
    if (st->kind != TUT_INFO || !last) {
        if (button(236, 176, 80, 34, L("やめる", "Quit"), 0.42f, COL_BTN_ALT, COL_TEXT, true) || (st->kind == TUT_INFO && (g_down & KEY_B)) ||
            (g_down & KEY_START)) {
            g_state = ST_HELP;
            return;
        }
        if (st->kind == TUT_TAP && (g_down & KEY_B)) { g_state = ST_HELP; return; }
    }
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
    const bool upd_new = g_upd.state == UPD_AVAILABLE || g_upd.state == UPD_DONE;
    bool act[8] = { false, false, false, false, false, false, false, false };

    ui_target_bottom(COL_BG);

    /* keys: rows 0-2 hold two items each, row 3 is "updates", row 4 is "back" */
    {
        int row = g_set_cursor < 6 ? g_set_cursor / 2 : g_set_cursor - 3;
        if ((g_down_rep & KEY_DOWN) && row < 4) row++;
        if ((g_down_rep & KEY_UP) && row > 0) row--;
        if ((g_down_rep & KEY_RIGHT) && row < 3) g_set_col = 1;
        if ((g_down_rep & KEY_LEFT) && row < 3) g_set_col = 0;
        int cur = row < 3 ? row * 2 + g_set_col : row + 3;
        if (cur != g_set_cursor) { g_set_cursor = cur; sfx(SFX_MOVE); }
    }

    for (int i = 0; i < 6; i++) {
        const float x = 12 + (float)(i % 2) * 152, y = 12 + (float)(i / 2) * 42;
        switch (i) {
        case 0: snprintf(label, sizeof(label), "BGM: %s", g_save.bgm_off ? "OFF" : "ON"); break;
        case 1: snprintf(label, sizeof(label), L("効果音: %s", "SFX: %s"), g_save.sfx_off ? "OFF" : "ON"); break;
        case 2: snprintf(label, sizeof(label), L("テーマ: %s", "Theme: %s"), theme_name(g_save.theme)); break;
        /* shown in both languages so it can be found whichever one is active */
        case 3: snprintf(label, sizeof(label), "言語/Lang: %s", g_lang == LANG_EN ? "English" : "日本語"); break;
        case 4: snprintf(label, sizeof(label), L("じどう×: %s", "Auto ×: %s"), g_save.auto_x ? "ON" : "OFF"); break;
        default: snprintf(label, sizeof(label), L("起動時チェック: %s", "Startup check: %s"), g_save.auto_update ? "ON" : "OFF"); break;
        }
        if (g_set_cursor == i) ui_round_rect(x - 3, y - 3, 150, 40, 10, COL_TEXT);
        act[i] = button(x, y, 144, 34, label, 0.4f, COL_BTN_ALT, COL_TEXT, true);
    }
    if (g_set_cursor == 6) ui_round_rect(9, 137, 302, 42, 11, COL_TEXT);
    act[6] = button(12, 140, 296, 36, L("アップデート >", "Updates >"), 0.48f, COL_BTN, COL_WHITE, true);
    if (upd_new) ui_text("NEW", 296, 148, 0.36f, COL_WHITE, UI_RIGHT);
    if (g_set_cursor == 7) ui_round_rect(97, 188, 126, 38, 10, COL_TEXT);
    act[7] = button(100, 191, 120, 32, L("もどる", "Back"), 0.5f, COL_BTN_ALT, COL_TEXT, true);

    for (int i = 0; i < 8; i++) {
        if (act[i]) { g_set_cursor = i; if (i < 6) g_set_col = i % 2; g_tap_used = true; }
        else if (key_pick(g_set_cursor, i, true)) act[i] = true;
    }
    if (act[0]) { g_save.bgm_off ^= 1; audio_set_bgm(!g_save.bgm_off); save_write(&g_save); }
    if (act[1]) { g_save.sfx_off ^= 1; audio_set_sfx(!g_save.sfx_off); save_write(&g_save); }
    if (act[2]) { g_save.theme = (uint8_t)((g_save.theme + 1) % THEME_COUNT); ui_set_theme(g_save.theme); save_write(&g_save); }
    if (act[3]) {
        g_save.lang = (uint8_t)(g_lang == LANG_EN ? LANG_PREF_JA : LANG_PREF_EN);
        g_lang = lang_from_pref(g_save.lang);
        save_write(&g_save);
    }
    if (act[4]) { g_save.auto_x ^= 1; save_write(&g_save); }
    if (act[5]) { g_save.auto_update ^= 1; save_write(&g_save); }
    if (act[6]) enter_update(ST_SETTINGS);
    if (act[7] || (g_down & KEY_B)) g_state = ST_TITLE;
}

static void bottom_update(void)
{
    UpdState st = g_upd.state;
    bool busy_check = (st == UPD_CHECKING);
    bool busy_install = (st == UPD_DOWNLOADING || st == UPD_VERIFYING || st == UPD_INSTALLING);
    const bool can_check = !busy_check && !busy_install && st != UPD_DONE;
    const bool can_install = st == UPD_DOWNLOADING || st == UPD_DONE || (st == UPD_AVAILABLE && g_upd.can_install);
    const bool en[3] = { can_check, can_install, !busy_install };
    bool act[3] = { false, false, false };

    ui_target_bottom(COL_BG);
    menu_nav(&g_upd_cursor, 3, en);

    act[0] = button(34, 26, 252, 44, L("アップデートをさがす", "Check for updates"), 0.5f, COL_BTN, COL_WHITE, can_check);
    if (st == UPD_DOWNLOADING)
        act[1] = button(34, 84, 252, 44, L("ちゅうし", "Cancel"), 0.5f, COL_BTN_ALT, COL_TEXT, true);
    else if (st == UPD_DONE)
        act[1] = button(34, 84, 252, 44, L("再起動する", "Restart"), 0.5f, COL_GREEN, COL_WHITE, true);
    else
        act[1] = button(34, 84, 252, 44, L("インストールする", "Install"), 0.5f, COL_GREEN, COL_WHITE, can_install);
    act[2] = button(100, 160, 120, 36, L("もどる", "Back"), 0.5f, COL_BTN_ALT, COL_TEXT, en[2]);

    ui_sunflower_seed(g_upd_cursor == 2 ? 82 : 18, g_upd_cursor == 0 ? 48 : (g_upd_cursor == 1 ? 106 : 178), 9);
    for (int i = 0; i < 3; i++) {
        if (act[i]) { g_upd_cursor = i; g_tap_used = true; }
        else if (key_pick(g_upd_cursor, i, en[i])) act[i] = true;
    }
    if (act[0]) updater_check();
    if (act[1]) {
        if (st == UPD_DOWNLOADING) updater_cancel();
        else if (st == UPD_DONE) relaunch_after_update();
        else updater_install();
    }
    if (act[2] || (!busy_install && (g_down & KEY_B))) g_state = g_update_back;
}

static void draw_bottom(void)
{
    switch (g_state) {
    case ST_TITLE:  bottom_title(); break;
    case ST_MODE:   bottom_mode(); break;
    case ST_SIZE:   bottom_size(); break;
    case ST_GAME:   bottom_game(); break;
    case ST_PAUSE:  bottom_pause(); break;
    case ST_RESULT: bottom_result(); break;
    case ST_FAILED: bottom_failed(); break;
    case ST_HELP:   bottom_help(); break;
    case ST_SETTINGS: bottom_settings(); break;
    case ST_UPDATE: bottom_update(); break;
    case ST_TUTORIAL: bottom_tutorial(); break;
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
    ui_set_theme(g_save.theme);
    audio_set_bgm(!g_save.bgm_off);
    audio_set_sfx(!g_save.sfx_off);
    audio_init();
    for (int m = 0; m < MODE_COUNT; m++)
        for (int i = 0; i <= Q_MAX; i++) g_last_bank[m][i] = -1;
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
        if ((g_down & KEY_B) && g_state != ST_GAME && g_state != ST_TITLE && g_state != ST_FAILED) sfx(SFX_BACK);
        if (g_state == ST_TITLE && !g_update_prompted && g_upd.state == UPD_AVAILABLE && g_upd.can_install) {
            g_update_prompted = true;
            enter_update(ST_TITLE);
        }

        update_timers();

        ui_begin_frame();
        draw_bottom();   /* handles input; drawn first so the top screen sees the new state */
        draw_top();
        ui_end_frame();
        g_frame++;
    }

    if ((g_state == ST_GAME || g_state == ST_PAUSE || g_state == ST_FAILED) && !queens_is_solved(&g_board)) save_game();
    updater_exit();
    audio_exit();
    ui_exit();
    return 0;
}
