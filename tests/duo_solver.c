#include "duo_solver.h"
#include <string.h>

typedef unsigned __int128 u128;

static inline int iabs(int v) { return v < 0 ? -v : v; }

/* ------------------------------------------------------------------ solution counting */

typedef struct {
    int n;
    const uint8_t *region;
    const uint8_t *exclude;
    int limit, count;
    int colc[DUO_MAX_N], regc[DUO_MAX_N];
    uint8_t cur[DUO_MAX_CELLS], alt[DUO_MAX_CELLS];
    bool have_alt;
} Count;

static void rec(Count *c, int row, int pa, int pb)
{
    const int n = c->n;
    if (row == n) {
        c->count++;
        if (c->exclude && !c->have_alt && memcmp(c->cur, c->exclude, (size_t)(n * n)) != 0) {
            memcpy(c->alt, c->cur, (size_t)(n * n));
            c->have_alt = true;
        }
        return;
    }
    for (int a = 0; a < n; a++) {
        if (c->colc[a] >= 2 || iabs(a - pa) <= 1 || iabs(a - pb) <= 1) continue;
        const int g1 = c->region[row * n + a];
        if (c->regc[g1] >= 2) continue;
        for (int b = a + 2; b < n; b++) {
            if (c->colc[b] >= 2 || iabs(b - pa) <= 1 || iabs(b - pb) <= 1) continue;
            const int g2 = c->region[row * n + b];
            if (g1 == g2 ? c->regc[g1] > 0 : c->regc[g2] >= 2) continue;
            c->colc[a]++; c->colc[b]++; c->regc[g1]++; c->regc[g2]++;
            c->cur[row * n + a] = c->cur[row * n + b] = 1;
            const int rest = n - row - 1;
            bool ok = true;
            for (int k = 0; k < n && ok; k++) ok = (2 - c->colc[k]) <= rest && (2 - c->regc[k]) <= 2 * rest;
            if (ok) rec(c, row + 1, a, b);
            c->cur[row * n + a] = c->cur[row * n + b] = 0;
            c->colc[a]--; c->colc[b]--; c->regc[g1]--; c->regc[g2]--;
            if (c->count >= c->limit) return;
        }
    }
}

int duo_count_solutions(int n, const uint8_t *region, int limit, const uint8_t *exclude,
                        uint8_t alt[DUO_MAX_CELLS])
{
    Count c;
    memset(&c, 0, sizeof(c));
    c.n = n; c.region = region; c.exclude = exclude; c.limit = limit;
    rec(&c, 0, -9, -9);
    if (alt && c.have_alt) memcpy(alt, c.alt, (size_t)(n * n));
    return c.count;
}

/* ------------------------------------------------------------------ logic solver */

#define MAX_BLOCKS 6
#define BIT(i) (((u128)1) << (i))

typedef struct {
    int n, cells;
    u128 all;
    u128 line[30];          /* rows 0..n-1, columns n..2n-1, regions 2n..3n-1 */
    u128 nb[DUO_MAX_CELLS]; /* the (up to) 8 touching cells */
    int nbands;
    u128 block[40][MAX_BLOCKS];
    int nblocks[40];
} Geo;

static int pop(u128 x)
{
    return __builtin_popcountll((unsigned long long)x) + __builtin_popcountll((unsigned long long)(x >> 64));
}

static int lowbit(u128 x)
{
    unsigned long long lo = (unsigned long long)x;
    if (lo) return __builtin_ctzll(lo);
    return 64 + __builtin_ctzll((unsigned long long)(x >> 64));
}

static void geo_init(Geo *g, int n, const uint8_t *region)
{
    memset(g, 0, sizeof(*g));
    g->n = n; g->cells = n * n;
    g->all = g->cells == 128 ? ~(u128)0 : (BIT(g->cells) - 1);
    for (int r = 0; r < n; r++)
        for (int c = 0; c < n; c++) {
            int i = r * n + c;
            g->line[r] |= BIT(i);
            g->line[n + c] |= BIT(i);
            g->line[2 * n + region[i]] |= BIT(i);
            for (int dr = -1; dr <= 1; dr++)
                for (int dc = -1; dc <= 1; dc++) {
                    int rr = r + dr, cc = c + dc;
                    if ((dr || dc) && rr >= 0 && rr < n && cc >= 0 && cc < n) g->nb[i] |= BIT(rr * n + cc);
                }
        }
    /* 2x2 block partitions of every pair of neighbouring rows / columns */
    for (int dir = 0; dir < 2; dir++)
        for (int p = 0; p + 1 < n; p++)
            for (int off = 0; off < 2; off++) {
                int b = g->nbands++, k = 0;
                for (int s = -off; s < n; s += 2) {
                    u128 m = 0;
                    for (int t = s; t < s + 2; t++) {
                        if (t < 0 || t >= n) continue;
                        for (int q = p; q < p + 2; q++) m |= BIT(dir == 0 ? q * n + t : t * n + q);
                    }
                    g->block[b][k++] = m;
                }
                g->nblocks[b] = k;
            }
}

/* Applies the deduction rules until nothing changes. Returns 0, or -1 on a contradiction. */
static int propagate(const Geo *g, u128 *ham, u128 *emp, int maxm)
{
    const int n = g->n;
    for (;;) {
        bool changed = false;
        u128 unk = g->all & ~(*ham | *emp);

        /* touching */
        for (u128 h = *ham; h; h &= h - 1) {
            int i = lowbit(h);
            if (g->nb[i] & *ham) return -1;
            if (g->nb[i] & unk) { *emp |= g->nb[i]; unk &= ~g->nb[i]; changed = true; }
        }

        /* every line needs exactly two */
        for (int l = 0; l < 3 * n; l++) {
            int h = pop(g->line[l] & *ham), u = pop(g->line[l] & unk);
            if (h > 2 || h + u < 2) return -1;
            if (u && h == 2) { *emp |= g->line[l] & unk; unk &= ~g->line[l]; changed = true; }
            else if (u && h + u == 2) { *ham |= g->line[l] & unk; unk &= ~g->line[l]; changed = true; }
        }
        if (changed) continue;

        /* m lines of one kind can only be satisfied inside m lines of another kind */
        for (int f = 0; f < 3 && !changed; f++)
            for (unsigned set = 1; set < (1u << n) && !changed; set++) {
                if (__builtin_popcount(set) > maxm) continue;
                u128 U = 0;
                int needA = 0;
                for (int j = 0; j < n; j++)
                    if (set & (1u << j)) {
                        U |= g->line[f * n + j] & unk;
                        needA += 2 - pop(g->line[f * n + j] & *ham);
                    }
                if (!U) continue;
                for (int o = 0; o < 3 && !changed; o++) {
                    if (o == f) continue;
                    u128 B = 0;
                    int needB = 0;
                    for (int j = 0; j < n; j++)
                        if (g->line[o * n + j] & U) {
                            B |= g->line[o * n + j];
                            needB += 2 - pop(g->line[o * n + j] & *ham);
                        }
                    if (needA > needB) return -1;
                    if (needA == needB) {
                        u128 x = B & unk & ~U;
                        if (x) { *emp |= x; changed = true; }
                    }
                }
            }
        if (changed) continue;

        /* two neighbouring rows / columns hold four hamsters, at most one per 2x2 block */
        for (int b = 0; b < g->nbands && !changed; b++) {
            int cap = 0;
            for (int k = 0; k < g->nblocks[b]; k++) {
                u128 m = g->block[b][k];
                if ((m & *ham) || (m & unk)) cap++;
            }
            if (cap < 4) return -1;
            if (cap == 4)
                for (int k = 0; k < g->nblocks[b]; k++) {
                    u128 m = g->block[b][k];
                    if (!(m & *ham) && pop(m & unk) == 1) { *ham |= m & unk; changed = true; }
                }
        }
        if (!changed) return 0;
    }
}

bool duo_logic_solvable(int n, const uint8_t *region)
{
    Geo g;
    u128 ham = 0, emp = 0;
    geo_init(&g, n, region);
    for (;;) {
        if (propagate(&g, &ham, &emp, 4) < 0) return false;
        u128 unk = g.all & ~(ham | emp);
        if (!unk) return pop(ham) == 2 * n;
        bool progress = false;
        for (u128 u = unk; u && !progress; u &= u - 1) {
            const u128 bit = BIT(lowbit(u));
            u128 h = ham | bit, e = emp;
            if (propagate(&g, &h, &e, 2) < 0) { emp |= bit; progress = true; break; }
            h = ham; e = emp | bit;
            if (propagate(&g, &h, &e, 2) < 0) { ham |= bit; progress = true; }
        }
        if (!progress) return false;
    }
}
