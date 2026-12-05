#ifndef HAMDOKU_QUEENS_GEN_H
#define HAMDOKU_QUEENS_GEN_H
/* Host-side puzzle generator and solver (used only by the tests: too slow for the 3DS). */
#include "../source/queens.h"

/* Generates a puzzle with a unique, logic-solvable solution. */
void queens_generate(QBoard *b, int n);

/* Counts solutions of a region layout (stops at `limit`). If `exclude` is given,
 * the first solution different from it is stored in alt[]. */
int queens_count_solutions(int n, const uint8_t *region, int limit, const uint8_t *exclude,
                           uint8_t alt[Q_MAX]);

/* Can the layout be solved by deduction alone (no guessing)? */
bool queens_logic_solvable(int n, const uint8_t *region);

#endif
