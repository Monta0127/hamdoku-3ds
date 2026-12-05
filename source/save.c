#include "save.h"
#include "config.h"
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>

#define SAVE_MAGIC   0x314B4448u /* "HDK1" little endian */
#define SAVE_VERSION 2u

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

bool save_load(SaveData *s)
{
    SaveData tmp;
    FILE *f = fopen(SAVE_PATH, "rb");

    save_defaults(s);
    if (!f) return false;
    size_t n = fread(&tmp, 1, sizeof(tmp), f);
    fclose(f);

    if (n != sizeof(tmp) || tmp.magic != SAVE_MAGIC || tmp.version != SAVE_VERSION)
        return false;
    if (tmp.has_game && !queens_validate(&tmp.board)) tmp.has_game = 0;
    *s = tmp;
    return true;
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
