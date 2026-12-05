/* Renders the real screens of source/main.c to SVG files:  tests/preview/run.sh */
#include <stdio.h>
#include <string.h>
#define main app_main
#include "../../source/main.c"
#undef main

void mock_save(const char *path);

/* ---- stubs for the platform (libctru) and modules we do not link ---- */
u64 osGetTime(void) { return 1000000; }
u64 svcGetSystemTick(void) { return 12345; }
void osSetSpeedupEnable(bool e) { (void)e; }
void hidScanInput(void) {}
u32 hidKeysDown(void) { return 0; }
u32 hidKeysHeld(void) { return 0; }
u32 hidKeysDownRepeat(void) { return 0; }
void hidTouchRead(touchPosition *p) { (void)p; }
void hidSetRepeatParameters(u32 d, u32 i) { (void)d; (void)i; }
bool aptMainLoop(void) { return false; }
void aptSetHomeAllowed(bool a) { (void)a; }
void aptSetSleepAllowed(bool a) { (void)a; }
void aptSetChainloader(u64 id, u8 m) { (void)id; (void)m; }
void gfxExit(void) {}
void updater_init(void) {}
void updater_exit(void) {}
bool updater_configured(void) { return false; }
void updater_check(void) {}
void updater_install(void) {}
void updater_cancel(void) {}
void updater_get(UpdInfo *o) { *o = g_upd; }
void updater_error_text(const UpdInfo *u, char *out, size_t cap)
{
    snprintf(out, cap, L("サーバーに接続できません。Wi-Fiを確認してください\n[%s]",
                         "Cannot reach the server. Please check your Wi-Fi.\n[%s]"), u->err_detail);
}
void save_defaults(SaveData *s) { memset(s, 0, sizeof(*s)); }
bool save_load(SaveData *s) { save_defaults(s); return false; }
bool save_write(const SaveData *s) { (void)s; return true; }
void save_ensure_dir(void) {}

static const char *OUT;
static const char *PFX = "";
static void shot(const char *name, bool top)
{
    char path[512];
    if (top) draw_top(); else draw_bottom();
    snprintf(path, sizeof(path), "%s/%s%s_%s.svg", OUT, PFX, name, top ? "top" : "bottom");
    mock_save(path);
}
static void both(const char *name)
{
    g_frame = 40;
    shot(name, false);
    shot(name, true);
}

static void scenes(void)
{
    queens_seed(7);
    memset(&g_save, 0, sizeof(g_save));
    for (int i = 0; i <= Q_MAX; i++) g_last_bank[i] = -1;
    g_save.best_time[6] = 83; g_save.best_time[8] = 305;
    memset(&g_upd, 0, sizeof(g_upd));
    g_toast_timer = 0;

    g_state = ST_TITLE; g_save.has_game = 1; both("01_title");
    g_size_cursor = 3; g_state = ST_SIZE; both("02_size"); g_size_cursor = 0;

    /* mid-game board, 8x8, with marks, hamsters and one conflict */
    new_game(8);
    {
        const QBoard *b = &g_board;
        const int n = b->n;
        g_save.auto_x = 1;
        for (int r = 0; r < 4; r++) g_board.state[r * n + b->solution[r]] = CELL_HAMSTER;
        g_board.state[5 * n + (b->solution[5] + 3) % n] = CELL_HAMSTER;     /* a wrong one */
        g_board.state[6 * n + 1] = CELL_MARK; g_board.state[6 * n + 2] = CELL_MARK; g_board.state[7 * n + 6] = CELL_MARK;
        g_sel = 4 * n + 3;
        g_hints = 1; g_elapsed_ms = 95000; g_state = ST_GAME;
        both("03_game8");
    }
    new_game(5); g_state = ST_GAME; g_elapsed_ms = 12000; both("04_game5");
    new_game(10); g_state = ST_GAME; g_elapsed_ms = 400000;
    for (int r = 0; r < 6; r++) g_board.state[r * 10 + g_board.solution[r]] = CELL_HAMSTER;
    g_board.state[7 * 10 + 7] = CELL_MARK;
    both("05_game10");
    g_pause_cursor = 2; g_state = ST_PAUSE; both("06_pause"); g_pause_cursor = 0;
    new_game(7); for (int r = 0; r < 7; r++) g_board.state[r * 7 + g_board.solution[r]] = CELL_HAMSTER;
    g_elapsed_ms = 123000; g_hints = 0; g_new_best = true; g_state = ST_RESULT; both("07_result");
    g_state = ST_HELP; both("08_help");
    memset(&g_upd, 0, sizeof(g_upd)); g_upd.state = UPD_DOWNLOADING; g_upd.downloaded = 120000; g_upd.total = 243136;
    g_upd.can_install = true; strcpy(g_upd.latest, "1.2.0");
    g_state = ST_SETTINGS; both("09_settings_downloading");
    memset(&g_upd, 0, sizeof(g_upd)); g_upd.state = UPD_AVAILABLE; g_upd.can_install = true; strcpy(g_upd.latest, "1.2.0");
    strcpy(g_upd.notes, "言語切り替えを追加しました。"); strcpy(g_upd.notes_en, "Added a language switch.");
    g_set_cursor = 1; both("10_settings_available"); g_set_cursor = 0;
    memset(&g_upd, 0, sizeof(g_upd)); g_upd.state = UPD_ERROR; g_upd.err = UE_NETWORK;
    strcpy(g_upd.err_detail, "handshake -0x7780 / httpc 0xD8A0A03C"); both("11_settings_error");
    g_state = ST_TITLE; g_upd.state = UPD_AVAILABLE; g_upd.can_install = true; strcpy(g_upd.latest, "1.2.0"); both("12_title_new");
}

int main(int argc, char **argv)
{
    OUT = argc > 1 ? argv[1] : ".";
    g_lang = LANG_JA; PFX = "ja_"; scenes();
    g_lang = LANG_EN; PFX = "en_"; scenes();
    return 0;
}
