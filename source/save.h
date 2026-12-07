#ifndef HAMDOKU_SAVE_H
#define HAMDOKU_SAVE_H
#include <stdbool.h>
#include <stdint.h>
#include "queens.h"

typedef struct {
    uint32_t magic;
    uint32_t version;
    /* settings */
    uint8_t  auto_update;      /* check for updates on start-up */
    uint8_t  auto_x;           /* show x on cells that a hamster rules out */
    uint8_t  lang;             /* LANG_PREF_*: 0 = console language, 1 = ja, 2 = en */
    uint8_t  theme;            /* THEME_NORMAL / THEME_COCOA / THEME_MIDNIGHT */
    /* statistics, indexed by mode (MODE_NORMAL / MODE_DUO) and board size */
    uint32_t best_time[MODE_COUNT][Q_MAX + 1];   /* seconds, 0 = none */
    uint32_t wins[MODE_COUNT][Q_MAX + 1];
    uint16_t streak[MODE_COUNT];        /* clears in a row without being disqualified */
    uint16_t streak_best[MODE_COUNT];
    /* game in progress */
    uint8_t  has_game;
    uint8_t  mistakes;         /* wrong hamsters placed so far */
    uint8_t  no_record;        /* carried on after being disqualified: nothing is recorded */
    uint8_t  failed;           /* disqualified, the "retry / continue" choice is still open */
    uint32_t elapsed;          /* seconds */
    uint16_t hints;
    uint8_t  bgm_off;          /* settings, stored as "off" so that old saves keep the sound on */
    uint8_t  sfx_off;
    QBoard   board;
} SaveData;

void save_defaults(SaveData *s);

/* Loads the save file (older versions are converted); falls back to defaults when missing/corrupt. */
bool save_load(SaveData *s);
bool save_write(const SaveData *s);

/* Ensures sdmc:/3ds/hamdoku exists. */
void save_ensure_dir(void);

#endif
