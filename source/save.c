#include "save.h"
#include "config.h"
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>

#define SAVE_MAGIC   0x314B4448u /* "HDK1" little endian */
#define SAVE_VERSION 3u

void save_defaults(SaveData *s)
{
    memset(s, 0, sizeof(*s));
    s->magic = SAVE_MAGIC;
    s->version = SAVE_VERSION;
    s->auto_update = 1;
    s->auto_x = 0;
}

void save_ensure_dir(void)
{
    mkdir("sdmc:/3ds", 0777);
    mkdir(DATA_DIR, 0777);
}

/* Layout of save version 2 (Hamdoku 1.0 - 1.2): normal mode only. */
typedef struct {
    uint8_t n;
    uint8_t region[Q_CELLS];
    uint8_t solution[Q_MAX];
    uint8_t state[Q_CELLS];
} QBoardV2;

typedef struct {
    uint32_t magic;
    uint32_t version;
    uint8_t  auto_update;
    uint8_t  auto_x;
    uint8_t  lang;
    uint8_t  reserved0;
    uint32_t best_time[Q_MAX + 1];
    uint32_t wins[Q_MAX + 1];
    uint8_t  has_game;
    uint8_t  reserved1[3];
    uint32_t elapsed;
    uint16_t hints;
    uint16_t reserved2;
    QBoardV2 board;
} SaveDataV2;

static void convert_v2(SaveData *s, const SaveDataV2 *o)
{
    save_defaults(s);
    s->auto_update = o->auto_update;
    s->auto_x = o->auto_x;
    s->lang = o->lang;
    for (int i = 0; i <= Q_MAX; i++) {
        s->best_time[MODE_NORMAL][i] = o->best_time[i];
        s->wins[MODE_NORMAL][i] = o->wins[i];
    }
    s->has_game = o->has_game;
    s->elapsed = o->elapsed;
    s->hints = o->hints;
    s->board.n = o->board.n;
    s->board.k = 1;
    memcpy(s->board.region, o->board.region, sizeof(s->board.region));
    memcpy(s->board.solution, o->board.solution, sizeof(s->board.solution));
    memcpy(s->board.state, o->board.state, sizeof(s->board.state));
}

bool save_load(SaveData *s)
{
    union { SaveData v3; SaveDataV2 v2; } buf;
    FILE *f = fopen(SAVE_PATH, "rb");
    save_defaults(s);
    if (!f) return false;
    size_t n = fread(&buf, 1, sizeof(buf), f);
    fclose(f);

    if (n == sizeof(SaveData) && buf.v3.magic == SAVE_MAGIC && buf.v3.version == SAVE_VERSION) {
        SaveData *t = &buf.v3;
        if (t->has_game && !queens_validate(&t->board)) t->has_game = 0;
        if (t->mistakes > 3) t->mistakes = 3;
        *s = *t;
        return true;
    }
    if (n == sizeof(SaveDataV2) && buf.v2.magic == SAVE_MAGIC && buf.v2.version == 2u) {
        convert_v2(s, &buf.v2);
        if (s->has_game && !queens_validate(&s->board)) s->has_game = 0;
        return true;
    }
    return false;
}

bool save_write(const SaveData *s)
{
    save_ensure_dir();
    FILE *f = fopen(SAVE_TMP_PATH, "wb");
    if (!f) return false;
    size_t n = fwrite(s, 1, sizeof(*s), f);
    int rc = fclose(f);
    if (n != sizeof(*s) || rc != 0) {
        remove(SAVE_TMP_PATH);
        return false;
    }
    remove(SAVE_PATH);
    if (rename(SAVE_TMP_PATH, SAVE_PATH) != 0) {
        remove(SAVE_TMP_PATH);
        return false;
    }
    return true;
}
