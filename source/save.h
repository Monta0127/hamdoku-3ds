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
    uint8_t  reserved0;

    /* statistics, indexed by board size (Q_MIN..Q_MAX) */
    uint32_t best_time[Q_MAX + 1];   /* seconds, 0 = none */
    uint32_t wins[Q_MAX + 1];

    /* game in progress */
    uint8_t  has_game;
    uint8_t  reserved1[3];
    uint32_t elapsed;          /* seconds */
    uint16_t hints;
    uint16_t reserved2;
    QBoard   board;
} SaveData;

void save_defaults(SaveData *s);
/* Loads the save file; falls back to defaults when missing/corrupt. */
bool save_load(SaveData *s);
bool save_write(const SaveData *s);

/* Ensures sdmc:/3ds/hamdoku exists. */
void save_ensure_dir(void);

#endif
