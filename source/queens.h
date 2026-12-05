#ifndef HAMDOKU_QUEENS_H
#define HAMDOKU_QUEENS_H

/* "Queens"-style puzzle (the rules of Meowdoku / LinkedIn Queens):
 *   - n x n board split into n coloured regions
 *   - exactly one hamster in every row, every column and every region
 *   - no two hamsters may touch, not even diagonally
 *   - every puzzle has exactly one solution (solvable by logic alone) */

#include <stdbool.h>
#include <stdint.h>

#define Q_MIN   5
#define Q_MAX   10
#define Q_CELLS (Q_MAX * Q_MAX)

enum { CELL_EMPTY = 0, CELL_MARK = 1, CELL_HAMSTER = 2 };

typedef struct {
    uint8_t n;
    uint8_t region[Q_CELLS];  /* region[r*n + c] = 0..n-1 */
    uint8_t solution[Q_MAX];  /* solution[r] = column of the hamster in row r */
    uint8_t state[Q_CELLS];   /* CELL_EMPTY / CELL_MARK (x) / CELL_HAMSTER */
} QBoard;

void queens_seed(uint32_t seed);
int  queens_rand(int n);   /* 0..n-1 */

/* Starts a new game of size n (Q_MIN..Q_MAX) from the built-in puzzle bank
 * (source/puzzle_bank.h, made by tools/gen_bank.c): a random puzzle, randomly
 * rotated/mirrored with shuffled colours. *last_index (optional) is used to
 * avoid repeating the previous puzzle. */
bool queens_new_game(QBoard *b, int n, int *last_index);

/* The index-th bank puzzle of size n exactly as stored (for the tutorial picture). */
bool queens_bank_get(QBoard *b, int n, int index);

/* Rotate/mirror a puzzle (sym 0..7) and rename its regions through perm[]. */
void queens_transform(QBoard *dst, int n, const uint8_t *region, const uint8_t *solution,
                      int sym, const uint8_t *perm);

/* Sanity check (used for save files): sizes, regions connected, solution valid. */
bool queens_validate(const QBoard *b);

bool queens_attacks(int n, const uint8_t *region, int a, int b);
int  queens_region_reach(int n, const uint8_t *region, int start, int g);

int  queens_count_hamsters(const QBoard *b);

/* conflict[i] = 1 when the hamster at i shares a row/column/region with, or
 * touches, another hamster. Returns the number of conflicting hamsters. */
int  queens_find_conflicts(const QBoard *b, uint8_t conflict[Q_CELLS]);

/* Is the (empty) cell idx excluded by a placed hamster? (for the auto-x option) */
bool queens_is_attacked(const QBoard *b, int idx);

/* n hamsters placed and no conflicts. */
bool queens_is_solved(const QBoard *b);

/* Puts one correct hamster on the board (removing wrong ones that block it).
 * Returns the cell index or -1 if everything is already correct. */
int  queens_hint(QBoard *b);

#endif
