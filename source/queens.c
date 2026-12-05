#include "queens.h"
#include "puzzle_bank.h"
#include "puzzle_bank_duo.h"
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

/* ------------------------------------------------------------------ helpers */

static inline int kk(const QBoard *b) { return b->k == 2 ? 2 : 1; }

int queens_min_size(int mode) { return mode == MODE_DUO ? Q_DUO_MIN : Q_MIN; }
int queens_max_size(int mode) { (void)mode; return Q_MAX; }

bool queens_is_solution(const QBoard *b, int idx)
{
    const int n = b->n, r = idx / n, c = idx % n;
    return c == b->solution[r] || (kk(b) == 2 && c == b->solution2[r]);
}

/* ------------------------------------------------------------------ puzzle bank */

void queens_transform_k(QBoard *dst, int n, int k, const uint8_t *region, const uint8_t *solution,
                        const uint8_t *solution2, int sym, const uint8_t *perm)
{
    uint8_t mask[Q_CELLS];
    memset(dst, 0, sizeof(*dst));
    memset(mask, 0, sizeof(mask));
    dst->n = (uint8_t)n;
    dst->k = (uint8_t)k;
    for (int r = 0; r < n; r++) {
        for (int c = 0; c < n; c++) {
            int tr = r, tc = c;
            if (sym & 1) { int t = tr; tr = tc; tc = t; }  /* transpose */
            if (sym & 2) tc = n - 1 - tc;                  /* mirror left/right */
            if (sym & 4) tr = n - 1 - tr;                  /* mirror top/bottom */
            dst->region[tr * n + tc] = perm[region[r * n + c]];
            if (solution[r] == c || (k == 2 && solution2[r] == c)) mask[tr * n + tc] = 1;
        }
    }
    for (int r = 0; r < n; r++) {
        int seen = 0;
        for (int c = 0; c < n; c++)
            if (mask[r * n + c]) {
                if (seen == 0) dst->solution[r] = (uint8_t)c;
                else dst->solution2[r] = (uint8_t)c;
                seen++;
            }
    }
}

void queens_transform(QBoard *dst, int n, const uint8_t *region, const uint8_t *solution,
                      int sym, const uint8_t *perm)
{
    queens_transform_k(dst, n, 1, region, solution, NULL, sym, perm);
}

static const uint8_t *bank_entry(int mode, int n, int index)
{
    if (mode == MODE_DUO) {
        if (n < Q_DUO_MIN || n > Q_MAX || index < 0 || index >= DUO_BANK_COUNT[n]) return NULL;
        return DUO_BANK_DATA[n] + (size_t)index * (size_t)(n * n + 2 * n);
    }
    if (n < Q_MIN || n > Q_MAX || index < 0 || index >= QUEENS_BANK_COUNT[n]) return NULL;
    return QUEENS_BANK_DATA[n] + (size_t)index * (size_t)(n * n + n);
}

int queens_bank_count(int mode, int n)
{
    if (n < 0 || n > Q_MAX) return 0;
    return mode == MODE_DUO ? DUO_BANK_COUNT[n] : QUEENS_BANK_COUNT[n];
}

/* decodes a stored entry and applies symmetry sym and colour permutation perm */
static void bank_decode(QBoard *b, int mode, int n, const uint8_t *entry, int sym, const uint8_t *perm)
{
    uint8_t sol[Q_MAX], sol2[Q_MAX];
    if (mode == MODE_DUO) {
        for (int r = 0; r < n; r++) {
            sol[r] = entry[n * n + 2 * r];
            sol2[r] = entry[n * n + 2 * r + 1];
        }
        queens_transform_k(b, n, 2, entry, sol, sol2, sym, perm);
    } else {
        queens_transform_k(b, n, 1, entry, entry + n * n, NULL, sym, perm);
    }
}

bool queens_bank_get(QBoard *b, int n, int index)
{
    const uint8_t *entry = bank_entry(MODE_NORMAL, n, index);
    uint8_t ident[Q_MAX];
    if (!entry) return false;
    for (int i = 0; i < n; i++) ident[i] = (uint8_t)i;
    bank_decode(b, MODE_NORMAL, n, entry, 0, ident);
    return true;
}

bool queens_new_game_mode(QBoard *b, int mode, int n, int *last_index)
{
    const int count = queens_bank_count(mode, n);
    if (count <= 0 || !bank_entry(mode, n, 0)) return false;

    int idx = queens_rand(count);
    if (count > 1 && last_index && idx == *last_index) idx = (idx + 1 + queens_rand(count - 1)) % count;
    if (last_index) *last_index = idx;

    uint8_t perm[Q_MAX];
    for (int i = 0; i < n; i++) perm[i] = (uint8_t)i;
    for (int i = n - 1; i > 0; i--) {
        int j = queens_rand(i + 1);
        uint8_t t = perm[i]; perm[i] = perm[j]; perm[j] = t;
    }
    bank_decode(b, mode, n, bank_entry(mode, n, idx), queens_rand(8), perm);
    return true;
}

bool queens_new_game(QBoard *b, int n, int *last_index)
{
    return queens_new_game_mode(b, MODE_NORMAL, n, last_index);
}

/* ------------------------------------------------------------------ queries */

bool queens_validate(const QBoard *b)
{
    const int n = b->n, k = kk(b);
    if (n < Q_MIN || n > Q_MAX) return false;
    if (b->k > 2) return false;
    if (k == 2 && n < Q_DUO_MIN) return false;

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

    int cols[Q_MAX] = {0}, regs[Q_MAX] = {0};
    for (int r = 0; r < n; r++) {
        int c[2] = { b->solution[r], b->solution2[r] };
        for (int j = 0; j < k; j++) {
            if (c[j] >= n) return false;
            if (++cols[c[j]] > k) return false;
            if (++regs[b->region[r * n + c[j]]] > k) return false;
            if (r > 0) {
                const int p[2] = { b->solution[r - 1], b->solution2[r - 1] };
                for (int q = 0; q < k; q++) if (iabs(c[j] - p[q]) <= 1) return false;
            }
        }
        if (k == 2 && c[1] - c[0] < 2) return false;
    }
    return true;
}

int queens_count_hamsters(const QBoard *b)
{
    int k = 0;
    for (int i = 0; i < b->n * b->n; i++) if (b->state[i] == CELL_HAMSTER) k++;
    return k;
}

static void line_counts(const QBoard *b, int rowc[Q_MAX], int colc[Q_MAX], int regc[Q_MAX])
{
    const int n = b->n;
    memset(rowc, 0, sizeof(int) * Q_MAX);
    memset(colc, 0, sizeof(int) * Q_MAX);
    memset(regc, 0, sizeof(int) * Q_MAX);
    for (int i = 0; i < n * n; i++)
        if (b->state[i] == CELL_HAMSTER) { rowc[i / n]++; colc[i % n]++; regc[b->region[i]]++; }
}

static inline bool touching(int n, int a, int b)
{
    return a != b && iabs(a / n - b / n) <= 1 && iabs(a % n - b % n) <= 1;
}

int queens_find_conflicts(const QBoard *b, uint8_t conflict[Q_CELLS])
{
    const int n = b->n, k = kk(b);
    int rowc[Q_MAX], colc[Q_MAX], regc[Q_MAX], list[Q_CELLS], cnt = 0, bad = 0;
    memset(conflict, 0, Q_CELLS);
    line_counts(b, rowc, colc, regc);
    for (int i = 0; i < n * n; i++) if (b->state[i] == CELL_HAMSTER) list[cnt++] = i;
    for (int x = 0; x < cnt; x++) {
        const int i = list[x];
        if (rowc[i / n] > k || colc[i % n] > k || regc[b->region[i]] > k) { conflict[i] = 1; continue; }
        for (int y = 0; y < cnt; y++)
            if (touching(n, i, list[y])) { conflict[i] = 1; break; }
    }
    for (int x = 0; x < cnt; x++) bad += conflict[list[x]];
    return bad;
}

bool queens_is_attacked(const QBoard *b, int idx)
{
    const int n = b->n, k = kk(b);
    int rowc[Q_MAX], colc[Q_MAX], regc[Q_MAX];
    line_counts(b, rowc, colc, regc);
    if (rowc[idx / n] >= k || colc[idx % n] >= k || regc[b->region[idx]] >= k) return true;
    for (int i = 0; i < n * n; i++)
        if (b->state[i] == CELL_HAMSTER && touching(n, idx, i)) return true;
    return false;
}

bool queens_is_solved(const QBoard *b)
{
    uint8_t conflict[Q_CELLS];
    if (queens_count_hamsters(b) != kk(b) * b->n) return false;
    return queens_find_conflicts(b, conflict) == 0;
}

int queens_hint(QBoard *b)
{
    const int n = b->n, k = kk(b);
    int todo[Q_CELLS], nt = 0;
    for (int i = 0; i < n * n; i++)
        if (queens_is_solution(b, i) && b->state[i] != CELL_HAMSTER) todo[nt++] = i;
    if (nt == 0) return -1;

    const int idx = todo[queens_rand(nt)];
    const int r = idx / n, c = idx % n, g = b->region[idx];

    /* wrong hamsters in the way: touching it, or filling one of its lines */
    for (int i = 0; i < n * n; i++)
        if (i != idx && b->state[i] == CELL_HAMSTER && touching(n, idx, i)) b->state[i] = CELL_EMPTY;
    for (int line = 0; line < 3; line++) {
        for (;;) {
            int held = 0, wrong = -1;
            for (int i = 0; i < n * n; i++) {
                if (i == idx || b->state[i] != CELL_HAMSTER) continue;
                const bool in = line == 0 ? (i / n == r) : line == 1 ? (i % n == c) : (b->region[i] == g);
                if (!in) continue;
                held++;
                if (!queens_is_solution(b, i)) wrong = i;
            }
            if (held < k || wrong < 0) break;
            b->state[wrong] = CELL_EMPTY;
        }
    }
    b->state[idx] = CELL_HAMSTER;
    return idx;
}
