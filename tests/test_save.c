/* Save file: round trip, and conversion of the old (version 2) layout of Hamdoku 1.0 - 1.2. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../source/save.h"
#include "../source/config.h"

static int fails = 0;
#define CHECK(c, ...) do { if (!(c)) { printf("FAIL: "); printf(__VA_ARGS__); printf("\n"); fails++; } } while (0)

/* the version-2 file layout, written out independently of source/save.c */
typedef struct {
    uint32_t magic, version;
    uint8_t auto_update, auto_x, lang, reserved0;
    uint32_t best_time[Q_MAX + 1], wins[Q_MAX + 1];
    uint8_t has_game, reserved1[3];
    uint32_t elapsed;
    uint16_t hints, reserved2;
    struct { uint8_t n, region[Q_CELLS], solution[Q_MAX], state[Q_CELLS]; } board;
} OldSave;

static void put_file(const void *p, size_t n)
{
    FILE *f = fopen(SAVE_PATH, "wb");
    if (!f) { printf("cannot write %s\n", SAVE_PATH); exit(2); }
    fwrite(p, 1, n, f);
    fclose(f);
}

int main(void)
{
    SaveData s;
    QBoard b;

    save_ensure_dir();
    queens_seed(5);
    queens_new_game(&b, 6, NULL);

    /* old file -> new data */
    {
        OldSave o;
        memset(&o, 0, sizeof(o));
        o.magic = 0x314B4448u; o.version = 2;
        o.auto_update = 0; o.auto_x = 1; o.lang = 2;
        o.best_time[6] = 83; o.wins[6] = 4; o.wins[10] = 1;
        o.has_game = 1; o.elapsed = 77; o.hints = 2;
        o.board.n = (uint8_t)b.n;
        memcpy(o.board.region, b.region, sizeof(b.region));
        memcpy(o.board.solution, b.solution, sizeof(b.solution));
        o.board.state[7] = CELL_HAMSTER; o.board.state[9] = CELL_MARK;
        put_file(&o, sizeof(o));
        CHECK(save_load(&s), "old save not accepted");
        CHECK(s.auto_update == 0 && s.auto_x == 1 && s.lang == 2, "settings kept");
        CHECK(s.best_time[MODE_NORMAL][6] == 83 && s.wins[MODE_NORMAL][6] == 4 && s.wins[MODE_NORMAL][10] == 1, "stats kept");
        CHECK(s.best_time[MODE_DUO][9] == 0 && s.streak[0] == 0 && s.streak_best[1] == 0, "duo/streak start empty");
        CHECK(s.has_game && s.elapsed == 77 && s.hints == 2 && s.mistakes == 0 && !s.no_record && !s.failed, "game kept");
        CHECK(s.board.n == 6 && s.board.k == 1 && queens_validate(&s.board), "board converted");
        CHECK(s.board.state[7] == CELL_HAMSTER && s.board.state[9] == CELL_MARK, "cell states kept");
    }

    /* new file round trip */
    {
        save_defaults(&s);
        s.theme = 2; s.bgm_off = 1; s.sfx_off = 1;
        s.lang = 1; s.streak[MODE_NORMAL] = 5; s.streak_best[MODE_NORMAL] = 9; s.streak[MODE_DUO] = 2; s.streak_best[MODE_DUO] = 3;
        s.best_time[MODE_DUO][10] = 321; s.wins[MODE_DUO][9] = 6;
        queens_new_game_mode(&s.board, MODE_DUO, 9, NULL);
        s.has_game = 1; s.mistakes = 2; s.no_record = 1; s.failed = 0; s.elapsed = 5; s.hints = 1;
        CHECK(save_write(&s), "write");
        SaveData t;
        CHECK(save_load(&t), "reload");
        CHECK(!memcmp(&s, &t, sizeof(s)), "round trip differs");
        CHECK(t.theme == 2 && t.bgm_off == 1 && t.sfx_off == 1, "sound and theme settings");
        CHECK(t.board.k == 2 && t.mistakes == 2 && t.no_record == 1 && t.streak[MODE_DUO] == 2 && t.streak_best[MODE_NORMAL] == 9, "fields");
        /* a damaged game is dropped, statistics survive */
        t.board.region[0] = 99;
        save_write(&t);
        CHECK(save_load(&s) && !s.has_game && s.streak_best[MODE_NORMAL] == 9, "damaged game dropped");
    }

    /* garbage */
    {
        char junk[100] = "not a save file";
        put_file(junk, sizeof(junk));
        CHECK(!save_load(&s) && s.auto_update == 1 && !s.has_game, "junk gives defaults");
    }

    if (fails) { printf("%d failure(s)\n", fails); return 1; }
    printf("save tests passed\n");
    return 0;
}
