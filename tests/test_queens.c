#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "queens_gen.h"
#include "duo_solver.h"
#include "../source/puzzle_bank.h"
#include "../source/puzzle_bank_duo.h"

static int fails = 0;
#define CHECK(c, ...) do { if (!(c)) { printf("FAIL: "); printf(__VA_ARGS__); printf("\n"); fails++; } } while (0)

static void check_board(const QBoard *b, int n, const char *what)
{
    CHECK(b->n == n, "%s: size", what);
    CHECK(queens_validate(b), "%s: n=%d invalid board", what, n);
    CHECK(queens_count_solutions(n, b->region, 3, NULL, NULL) == 1, "%s: n=%d not unique", what, n);
    CHECK(queens_logic_solvable(n, b->region), "%s: n=%d needs guessing", what, n);

    QBoard t = *b;
    uint8_t conf[Q_CELLS];
    for (int r = 0; r < n; r++) t.state[r * n + b->solution[r]] = CELL_HAMSTER;
    CHECK(queens_is_solved(&t), "%s: n=%d stored solution not accepted", what, n);
    CHECK(queens_find_conflicts(&t, conf) == 0, "%s: n=%d conflicts in solution", what, n);
    /* it is THE solution */
    uint8_t alt[Q_MAX];
    CHECK(queens_count_solutions(n, b->region, 2, b->solution, alt) == 1, "%s: unique again", what);
}

int main(void)
{
    /* 1. every puzzle of the built-in bank, in all 8 orientations with random colours */
    queens_seed(424242u);
    for (int n = Q_MIN; n <= Q_MAX; n++) {
        const int count = QUEENS_BANK_COUNT[n];
        CHECK(count >= 30, "bank for n=%d has only %d puzzles", n, count);
        for (int i = 0; i < count; i++) {
            const uint8_t *e = QUEENS_BANK_DATA[n] + (size_t)i * (n * n + n);
            uint8_t ident[Q_MAX], perm[Q_MAX];
            for (int k = 0; k < n; k++) ident[k] = perm[k] = (uint8_t)k;
            for (int k = n - 1; k > 0; k--) { int j = queens_rand(k + 1); uint8_t t = perm[k]; perm[k] = perm[j]; perm[j] = t; }
            QBoard b;
            queens_transform(&b, n, e, e + n * n, 0, ident);
            check_board(&b, n, "bank");
            for (int sym = 1; sym < 8; sym++) {
                queens_transform(&b, n, e, e + n * n, sym, perm);
                if (i % 10 == 0) check_board(&b, n, "sym");
                else CHECK(queens_validate(&b), "sym %d invalid", sym);
            }
        }
        printf("n=%2d  bank: %3d puzzles OK\n", n, count);
    }

    /* 2. queens_new_game(): never repeats back-to-back, always valid */
    for (int n = Q_MIN; n <= Q_MAX; n++) {
        int last = -1, prev = -2;
        for (int k = 0; k < 25; k++) {
            QBoard b;
            CHECK(queens_new_game(&b, n, &last), "new_game n=%d", n);
            CHECK(last != prev, "n=%d repeated puzzle index %d", n, last);
            prev = last;
            CHECK(queens_validate(&b), "new_game n=%d invalid", n);
        }
    }
    {
        QBoard b;
        CHECK(!queens_new_game(&b, 4, NULL) && !queens_new_game(&b, 11, NULL), "bad sizes rejected");
    }

    /* 3. the run-time generator used to build the bank */
    for (int n = 5; n <= 8; n++) {
        for (int k = 0; k < 8; k++) {
            QBoard b;
            queens_generate(&b, n);
            check_board(&b, n, "generator");
        }
    }

    /* 4. rule details on a hand-made 5x5 board (rows are regions) */
    {
        QBoard b; memset(&b, 0, sizeof(b)); b.n = 5;
        for (int i = 0; i < 25; i++) b.region[i] = (uint8_t)(i / 5);
        uint8_t conf[Q_CELLS];
        b.state[0] = CELL_HAMSTER; b.state[1 * 5 + 1] = CELL_HAMSTER;   /* diagonal touch */
        CHECK(queens_find_conflicts(&b, conf) == 2 && conf[0] && conf[6], "diagonal touch");
        b.state[1 * 5 + 1] = CELL_EMPTY; b.state[1 * 5 + 2] = CELL_HAMSTER;
        CHECK(queens_find_conflicts(&b, conf) == 0, "gap of one column is allowed");
        b.state[2 * 5 + 0] = CELL_HAMSTER;                                /* same column as (0,0) */
        CHECK(queens_find_conflicts(&b, conf) == 2 && conf[0] && conf[10], "same column");
        CHECK(queens_is_attacked(&b, 4 * 5 + 0), "column attack");
        CHECK(!queens_is_attacked(&b, 4 * 5 + 4), "free cell");
        CHECK(queens_is_attacked(&b, 0 * 5 + 1), "row attack");
        QBoard c; memset(&c, 0, sizeof(c)); c.n = 5;
        for (int i = 0; i < 25; i++) c.region[i] = (uint8_t)(i / 5);
        c.state[0] = CELL_HAMSTER;
        CHECK(!queens_is_attacked(&c, 2 * 5 + 2), "distant diagonal must be allowed");
        CHECK(queens_is_attacked(&c, 1 * 5 + 1), "adjacent diagonal must be blocked");
        /* marks do not count as hamsters */
        c.state[24] = CELL_MARK;
        CHECK(queens_count_hamsters(&c) == 1, "marks are not hamsters");
    }

    /* 5. same colour twice is a conflict */
    {
        QBoard b; queens_new_game(&b, 6, NULL);
        int a = -1, c2 = -1;
        for (int i = 0; i < 36 && c2 < 0; i++)
            for (int j = i + 1; j < 36; j++)
                if (b.region[i] == b.region[j] && i / 6 != j / 6 && i % 6 != j % 6 &&
                    abs(i / 6 - j / 6) > 1 && abs(i % 6 - j % 6) > 1) { a = i; c2 = j; break; }
        if (c2 >= 0) {
            uint8_t conf[Q_CELLS];
            b.state[a] = b.state[c2] = CELL_HAMSTER;
            CHECK(queens_find_conflicts(&b, conf) == 2, "same region conflict");
        }
    }

    /* 6. hints finish a board that also contains wrong hamsters */
    for (int n = 5; n <= 10; n++) {
        QBoard b; queens_new_game(&b, n, NULL);
        for (int i = 0; i < n * n; i += 7) b.state[i] = CELL_HAMSTER; /* junk */
        int guard = 0;
        while (queens_hint(&b) >= 0 && guard++ < 40) {}
        CHECK(queens_is_solved(&b), "hints should solve n=%d", n);
    }

    /* 7. validate() rejects damaged boards */
    {
        QBoard b; queens_new_game(&b, 8, NULL);
        QBoard d = b; d.n = 11;                CHECK(!queens_validate(&d), "n too big");
        d = b; d.region[0] = 9;                CHECK(!queens_validate(&d), "region id out of range");
        d = b; d.solution[0] = d.solution[1];  CHECK(!queens_validate(&d), "duplicate column");
        d = b; d.state[3] = 7;                 CHECK(!queens_validate(&d), "bad state");
        d = b;
        for (int i = 0; i < 64; i++) if (d.region[i] == 0) d.region[i] = 1; /* region 0 vanishes */
        CHECK(!queens_validate(&d), "missing region");
    }

    /* 8. Duo Mode bank: every puzzle valid, unique and logic-solvable, in all 8 orientations */
    for (int n = Q_DUO_MIN; n <= Q_MAX; n++) {
        const int count = DUO_BANK_COUNT[n];
        CHECK(count >= 30, "duo bank for n=%d has only %d puzzles", n, count);
        for (int i = 0; i < count; i++) {
            const uint8_t *e = DUO_BANK_DATA[n] + (size_t)i * (n * n + 2 * n);
            uint8_t sol[Q_MAX], sol2[Q_MAX], perm[Q_MAX];
            for (int r = 0; r < n; r++) { sol[r] = e[n * n + 2 * r]; sol2[r] = e[n * n + 2 * r + 1]; perm[r] = (uint8_t)r; }
            for (int k = n - 1; k > 0; k--) { int j = queens_rand(k + 1); uint8_t t = perm[k]; perm[k] = perm[j]; perm[j] = t; }
            for (int sym = 0; sym < 8; sym++) {
                QBoard b;
                queens_transform_k(&b, n, 2, e, sol, sol2, sym, perm);
                CHECK(b.k == 2 && queens_validate(&b), "duo n=%d #%d sym %d invalid", n, i, sym);
                uint8_t mask[DUO_MAX_CELLS], alt[DUO_MAX_CELLS];
                int cells = 0;
                for (int c = 0; c < n * n; c++) { mask[c] = queens_is_solution(&b, c); cells += mask[c]; }
                CHECK(cells == 2 * n, "duo n=%d #%d: %d solution cells", n, i, cells);
                if (sym == 0 || i % 10 == 0) {
                    CHECK(duo_count_solutions(n, b.region, 3, mask, alt) == 1, "duo n=%d #%d not unique", n, i);
                    CHECK(duo_logic_solvable(n, b.region), "duo n=%d #%d needs guessing", n, i);
                }
                QBoard t = b;
                uint8_t conf[Q_CELLS];
                for (int c = 0; c < n * n; c++) if (mask[c]) t.state[c] = CELL_HAMSTER;
                CHECK(queens_is_solved(&t) && queens_find_conflicts(&t, conf) == 0, "duo n=%d #%d solution not accepted", n, i);
            }
        }
        printf("n=%2d  duo bank: %3d puzzles OK\n", n, count);
    }

    /* 9. Duo Mode new_game(): valid, never repeats, only 9x9 and 10x10 exist */
    for (int n = Q_DUO_MIN; n <= Q_MAX; n++) {
        int last = -1, prev = -2;
        for (int k = 0; k < 25; k++) {
            QBoard b;
            CHECK(queens_new_game_mode(&b, MODE_DUO, n, &last), "duo new_game n=%d", n);
            CHECK(last != prev, "duo n=%d repeated puzzle index %d", n, last);
            prev = last;
            CHECK(b.k == 2 && queens_validate(&b), "duo new_game n=%d invalid", n);
        }
    }
    {
        QBoard b;
        CHECK(!queens_new_game_mode(&b, MODE_DUO, 8, NULL) && !queens_new_game_mode(&b, MODE_DUO, 5, NULL), "duo sizes below 9 rejected");
        CHECK(queens_min_size(MODE_NORMAL) == 5 && queens_min_size(MODE_DUO) == 9, "min sizes");
    }

    /* 10. Duo Mode rules: two per line are fine, three are not */
    {
        QBoard b;
        queens_new_game_mode(&b, MODE_DUO, 9, NULL);
        const int n = 9;
        uint8_t conf[Q_CELLS];
        /* one hamster: nothing in its row (apart from touching cells) is excluded yet */
        int r = 4, c1 = b.solution[r], c2 = b.solution2[r];
        b.state[r * n + c1] = CELL_HAMSTER;
        CHECK(!queens_is_attacked(&b, r * n + c2), "second hamster of a row is allowed");
        CHECK(queens_is_attacked(&b, (r + 1) * n + c1), "cell below touches");
        CHECK(queens_is_attacked(&b, (r - 1) * n + (c1 + 1)), "diagonal touches");
        b.state[r * n + c2] = CELL_HAMSTER;
        CHECK(queens_find_conflicts(&b, conf) == 0, "two in a row, apart: no conflict");
        /* the row is full now: every other cell in it is excluded */
        int free_col = -1;
        for (int c = 0; c < n; c++) if (c != c1 && c != c2 && abs(c - c1) > 1 && abs(c - c2) > 1) { free_col = c; break; }
        if (free_col >= 0) {
            CHECK(queens_is_attacked(&b, r * n + free_col), "full row excludes the rest");
            b.state[r * n + free_col] = CELL_HAMSTER;
            CHECK(queens_find_conflicts(&b, conf) >= 3 && conf[r * n + c1] && conf[r * n + c2] && conf[r * n + free_col],
                  "three in a row all conflict");
        }
        b.state[r * n + free_col] = CELL_EMPTY;
    }

    /* 11. hints finish a Duo board that also contains wrong hamsters */
    for (int n = Q_DUO_MIN; n <= Q_MAX; n++) {
        QBoard b;
        queens_new_game_mode(&b, MODE_DUO, n, NULL);
        for (int i = 0; i < n * n; i += 7) b.state[i] = CELL_HAMSTER; /* junk */
        int guard = 0, placed = 0;
        while (queens_hint(&b) >= 0 && guard++ < 60) placed++;
        CHECK(queens_is_solved(&b), "hints should solve duo n=%d", n);
        CHECK(placed <= 2 * n, "duo n=%d needed %d hints", n, placed);
    }

    if (fails) { printf("%d failure(s)\n", fails); return 1; }
    printf("queens tests passed\n");
    return 0;
}
