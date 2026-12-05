#ifndef HAMDOKU_DUO_SOLVER_H
#define HAMDOKU_DUO_SOLVER_H
/* Host-side checks for Duo Mode puzzles (two hamsters in every row, column and region,
 * none touching). Used by the tests to verify the bundled bank; too slow for the 3DS.
 * Solutions are cell masks: mask[i] = 1 where a hamster sits. */
#include <stdbool.h>
#include <stdint.h>

#define DUO_MAX_N     10
#define DUO_MAX_CELLS 100

/* Counts the solutions of a region layout (stops at `limit`). If `exclude` is given, the
 * first solution different from it is stored in alt[]. */
int duo_count_solutions(int n, const uint8_t *region, int limit, const uint8_t *exclude,
                        uint8_t alt[DUO_MAX_CELLS]);

/* Can the layout be solved by deduction alone: line counts, touching, "m lines fit in m
 * other lines" subsets, 2x2 block capacity, plus one-step what-if (trial) reasoning? */
bool duo_logic_solvable(int n, const uint8_t *region);

#endif
