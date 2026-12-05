#include "queens.h"
#include "puzzle_bank.h"
#include <string.h>

/* ------------------------------------------------------------------ RNG */

static uint32_t rng_state = 0x9E3779B9u;

void queens_seed(uint32_t seed)
{
    rng_state = seed ? seed : 0x9E3779B9u;
    for (int i = 0; i < 8; i++) {
        rng_state ^= rng_state << 13;
        rng_state ^= rng_state >> 17;
        rng_state ^= rng_state << 5;
    }
}

static uint32_t rng_next(void)
{
    uint32_t x = rng_state;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    rng_state = x;
    return x;
}

int queens_rand(int n) { return (int)(((uint64_t)rng_next() * (uint32_t)n) >> 32); }

static inline int iabs(int v) { return v < 0 ? -v : v; }

/* ------------------------------------------------------------------ geometry */

/* do hamsters at the distinct cells a and b exclude each other? */
bool queens_attacks(int n, const uint8_t *region, int a, int b)
{
    int ar = a / n, ac = a % n, br = b / n, bc = b % n;
    return ar == br || ac == bc || region[a] == region[b] ||
           (iabs(ar - br) <= 1 && iabs(ac - bc) <= 1);
}

#define attacks queens_attacks

int queens_region_reach(int n, const uint8_t *region, int start, int g)
{
    uint8_t seen[Q_CELLS];
    int stack[Q_CELLS], sp = 0, cnt = 0;
    memset(seen, 0, sizeof(seen));
    stack[sp++] = start; seen[start] = 1;
    while (sp) {
        int i = stack[--sp];
        int r = i / n, c = i % n;
        cnt++;
        int nb[4], k = 0;
        if (r > 0) nb[k++] = i - n;
        if (r < n - 1) nb[k++] = i + n;
        if (c > 0) nb[k++] = i - 1;
        if (c < n - 1) nb[k++] = i + 1;
        for (int j = 0; j < k; j++)
            if (!seen[nb[j]] && region[nb[j]] == g) { seen[nb[j]] = 1; stack[sp++] = nb[j]; }
    }
    return cnt;
}

#define region_reach queens_region_reach

/* ------------------------------------------------------------------ puzzle bank */

void queens_transform(QBoard *dst, int n, const uint8_t *region, const uint8_t *solution,
                      int sym, const uint8_t *perm)
{
    memset(dst, 0, sizeof(*dst));
    dst->n = (uint8_t)n;
    for (int r = 0; r < n; r++) {
        for (int c = 0; c < n; c++) {
            int tr = r, tc = c;
            if (sym & 1) { int t = tr; tr = tc; tc = t; }  /* transpose */
            if (sym & 2) tc = n - 1 - tc;                  /* mirror left/right */
            if (sym & 4) tr = n - 1 - tr;                  /* mirror top/bottom */
            dst->region[tr * n + tc] = perm[region[r * n + c]];
            if (solution[r] == c) dst->solution[tr] = (uint8_t)tc;
        }
    }
}

bool queens_bank_get(QBoard *b, int n, int index)
{
    if (n < Q_MIN || n > Q_MAX || index < 0 || index >= QUEENS_BANK_COUNT[n]) return false;
    const uint8_t *entry = QUEENS_BANK_DATA[n] + (size_t)index * (size_t)(n * n + n);
    uint8_t ident[Q_MAX];
    for (int i = 0; i < n; i++) ident[i] = (uint8_t)i;
    queens_transform(b, n, entry, entry + n * n, 0, ident);
    return true;
}

bool queens_new_game(QBoard *b, int n, int *last_index)
{
    if (n < Q_MIN || n > Q_MAX) return false;
    const int count = QUEENS_BANK_COUNT[n];
    const uint8_t *data = QUEENS_BANK_DATA[n];
    if (count <= 0 || !data) return false;

    int idx = queens_rand(count);
    if (count > 1 && last_index && idx == *last_index) idx = (idx + 1 + queens_rand(count - 1)) % count;
    if (last_index) *last_index = idx;

    const size_t stride = (size_t)(n * n + n);
    const uint8_t *entry = data + (size_t)idx * stride;

    uint8_t perm[Q_MAX];
    for (int i = 0; i < n; i++) perm[i] = (uint8_t)i;
    for (int i = n - 1; i > 0; i--) {
        int j = queens_rand(i + 1);
        uint8_t t = perm[i]; perm[i] = perm[j]; perm[j] = t;
    }
    queens_transform(b, n, entry, entry + n * n, queens_rand(8), perm);
    return true;
}

/* ------------------------------------------------------------------ queries */

bool queens_validate(const QBoard *b)
{
    const int n = b->n;
    if (n < Q_MIN || n > Q_MAX) return false;

    int size[Q_MAX] = {0};
    for (int i = 0; i < n * n; i++) {
        if (b->region[i] >= n) return false;
        if (b->state[i] > CELL_HAMSTER) return false;
        size[b->region[i]]++;
    }
    for (int g = 0; g < n; g++) {
        if (size[g] == 0) return false;
        int start = -1;
        for (int i = 0; i < n * n; i++) if (b->region[i] == g) { start = i; break; }
        if (region_reach(n, b->region, start, g) != size[g]) return false;
    }

    unsigned cols = 0, regs = 0;
    for (int r = 0; r < n; r++) {
        int c = b->solution[r];
        if (c >= n) return false;
        if (cols & (1u << c)) return false;
        if (r > 0 && iabs(c - b->solution[r - 1]) <= 1) return false;
        int g = b->region[r * n + c];
        if (regs & (1u << g)) return false;
        cols |= 1u << c;
        regs |= 1u << g;
    }
    return true;
}

int queens_count_hamsters(const QBoard *b)
{
    int k = 0;
    for (int i = 0; i < b->n * b->n; i++) if (b->state[i] == CELL_HAMSTER) k++;
    return k;
}

int queens_find_conflicts(const QBoard *b, uint8_t conflict[Q_CELLS])
{
    const int n = b->n;
    int list[Q_CELLS], k = 0, bad = 0;
    memset(conflict, 0, Q_CELLS);
    for (int i = 0; i < n * n; i++) if (b->state[i] == CELL_HAMSTER) list[k++] = i;
    for (int i = 0; i < k; i++)
        for (int j = i + 1; j < k; j++)
            if (attacks(n, b->region, list[i], list[j])) conflict[list[i]] = conflict[list[j]] = 1;
    for (int i = 0; i < k; i++) bad += conflict[list[i]];
    return bad;
}

bool queens_is_attacked(const QBoard *b, int idx)
{
    const int n = b->n;
    for (int i = 0; i < n * n; i++)
        if (i != idx && b->state[i] == CELL_HAMSTER && attacks(n, b->region, idx, i)) return true;
    return false;
}

bool queens_is_solved(const QBoard *b)
{
    uint8_t conflict[Q_CELLS];
    if (queens_count_hamsters(b) != b->n) return false;
    return queens_find_conflicts(b, conflict) == 0;
}

int queens_hint(QBoard *b)
{
    const int n = b->n;
    int rows[Q_MAX], nr = 0;
    for (int r = 0; r < n; r++)
        if (b->state[r * n + b->solution[r]] != CELL_HAMSTER) rows[nr++] = r;
    if (nr == 0) return -1;

    int r = rows[queens_rand(nr)];
    int idx = r * n + b->solution[r];
    for (int i = 0; i < n * n; i++)
        if (i != idx && b->state[i] == CELL_HAMSTER && attacks(n, b->region, idx, i))
            b->state[i] = CELL_EMPTY; /* a wrong hamster in the way */
    b->state[idx] = CELL_HAMSTER;
    return idx;
}
