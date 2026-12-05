#include "queens_gen.h"
#include <string.h>

static inline int iabs(int v) { return v < 0 ? -v : v; }
#define rng_below queens_rand
#define attacks queens_attacks
#define region_reach queens_region_reach

static void shuffle(int *a, int n)
{
    for (int i = n - 1; i > 0; i--) {
        int j = queens_rand(i + 1);
        int t = a[i]; a[i] = a[j]; a[j] = t;
    }
}

/* ------------------------------------------------------------------ solution counting */

typedef struct {
    int n;
    const uint8_t *region;
    const uint8_t *exclude;
    int limit, count;
    uint8_t cur[Q_MAX];
    uint8_t alt[Q_MAX];
    bool have_alt;
} CountCtx;

static void bt(CountCtx *c, int row, unsigned colmask, unsigned regmask, int prevcol)
{
    const int n = c->n;
    for (int col = 0; col < n; col++) {
        if (colmask & (1u << col)) continue;
        if (prevcol >= 0 && iabs(col - prevcol) <= 1) continue;
        int g = c->region[row * n + col];
        if (regmask & (1u << g)) continue;
        c->cur[row] = (uint8_t)col;
        if (row == n - 1) {
            c->count++;
            if (c->exclude && !c->have_alt && memcmp(c->cur, c->exclude, (size_t)n) != 0) {
                memcpy(c->alt, c->cur, (size_t)n);
                c->have_alt = true;
            }
            if (c->count >= c->limit) return;
        } else {
            bt(c, row + 1, colmask | (1u << col), regmask | (1u << g), col);
            if (c->count >= c->limit) return;
        }
    }
}

int queens_count_solutions(int n, const uint8_t *region, int limit, const uint8_t *exclude,
                           uint8_t alt[Q_MAX])
{
    CountCtx c;
    memset(&c, 0, sizeof(c));
    c.n = n; c.region = region; c.exclude = exclude; c.limit = limit;
    bt(&c, 0, 0, 0, -1);
    if (alt && c.have_alt) memcpy(alt, c.alt, (size_t)n);
    return c.count;
}

/* ------------------------------------------------------------------ logic solver */

/* Groups: type 0 = rows, 1 = columns, 2 = regions. Each needs exactly one hamster. */
typedef struct {
    int n;
    const uint8_t *region;
    uint8_t cand[Q_CELLS];
    uint8_t placed[Q_CELLS];
    int nplaced;
} Logic;

static inline int gid(const Logic *s, int type, int cell)
{
    return type == 0 ? cell / s->n : (type == 1 ? cell % s->n : s->region[cell]);
}

static void logic_place(Logic *s, int cell)
{
    const int n = s->n;
    for (int x = 0; x < n * n; x++)
        if (x != cell && attacks(n, s->region, cell, x)) s->cand[x] = 0;
    s->placed[cell] = 1;
    s->nplaced++;
}

#define LOGIC_KMAX 4

/* returns -1 on contradiction, 1 if something changed, 0 if stuck */
static int logic_pass(Logic *s)
{
    const int n = s->n;
    int cnt[3][Q_MAX];
    int lastcell[3][Q_MAX];
    uint8_t glist[3][Q_MAX][Q_CELLS]; /* a region can have many cells */
    unsigned touch[3][Q_MAX][3];
    int progress = 0;

    memset(cnt, 0, sizeof(cnt));
    memset(touch, 0, sizeof(touch));
    for (int cell = 0; cell < n * n; cell++) {
        if (!s->cand[cell]) continue;
        for (int t = 0; t < 3; t++) {
            int g = gid(s, t, cell);
            glist[t][g][cnt[t][g]++] = (uint8_t)cell;
            lastcell[t][g] = cell;
            for (int y = 0; y < 3; y++) touch[t][g][y] |= 1u << gid(s, y, cell);
        }
    }

    /* rule 1: a group with a single candidate -> hamster there */
    for (int t = 0; t < 3; t++)
        for (int g = 0; g < n; g++) {
            if (cnt[t][g] == 0) return -1;
            if (cnt[t][g] == 1 && !s->placed[lastcell[t][g]]) {
                logic_place(s, lastcell[t][g]);
                return 1;
            }
        }

    /* rule 2: k groups of one kind whose candidates lie in exactly k groups
     * of another kind -> those k groups can hold no other candidates */
    for (int t = 0; t < 3; t++) {
        for (unsigned mask = 1; mask < (1u << n); mask++) {
            int k = __builtin_popcount(mask);
            if (k > LOGIC_KMAX) continue;
            for (int y = 0; y < 3; y++) {
                if (y == t) continue;
                unsigned u = 0;
                for (int g = 0; g < n; g++)
                    if (mask & (1u << g)) u |= touch[t][g][y];
                int m = __builtin_popcount(u);
                if (m < k) return -1;
                if (m != k) continue;
                for (int cell = 0; cell < n * n; cell++) {
                    if (!s->cand[cell]) continue;
                    if ((u & (1u << gid(s, y, cell))) && !(mask & (1u << gid(s, t, cell)))) {
                        s->cand[cell] = 0;
                        progress = 1;
                    }
                }
            }
        }
    }
    if (progress) return 1;

    /* rule 3: a cell that would wipe out every candidate of some group */
    for (int t = 0; t < 3; t++)
        for (int g = 0; g < n; g++) {
            if (cnt[t][g] < 2) continue;
            for (int cell = 0; cell < n * n; cell++) {
                if (!s->cand[cell] || gid(s, t, cell) == g) continue;
                bool all = true;
                for (int i = 0; i < cnt[t][g]; i++) {
                    if (!attacks(n, s->region, cell, glist[t][g][i])) { all = false; break; }
                }
                if (all) { s->cand[cell] = 0; progress = 1; }
            }
        }
    return progress;
}

bool queens_logic_solvable(int n, const uint8_t *region)
{
    Logic s;
    memset(&s, 0, sizeof(s));
    s.n = n;
    s.region = region;
    memset(s.cand, 1, (size_t)(n * n));
    for (;;) {
        if (s.nplaced == n) return true;
        int r = logic_pass(&s);
        if (r <= 0) return s.nplaced == n;
    }
}

/* ------------------------------------------------------------------ generation */

static bool random_placement(int n, int row, uint8_t *p, unsigned colmask, int prev)
{
    int order[Q_MAX];
    if (row == n) return true;
    for (int i = 0; i < n; i++) order[i] = i;
    shuffle(order, n);
    for (int i = 0; i < n; i++) {
        int col = order[i];
        if (colmask & (1u << col)) continue;
        if (prev >= 0 && iabs(col - prev) <= 1) continue;
        p[row] = (uint8_t)col;
        if (random_placement(n, row + 1, p, colmask | (1u << col), col)) return true;
    }
    return false;
}

/* random contiguous regions grown from the hamster cells */
static void grow_regions(int n, const uint8_t *sol, uint8_t *region)
{
    int weight[Q_MAX], total = 0, remaining = n * n - n;
    memset(region, 255, (size_t)(n * n));
    for (int r = 0; r < n; r++) {
        region[r * n + sol[r]] = (uint8_t)r;
        weight[r] = 1 + rng_below(4);
        total += weight[r];
    }
    while (remaining > 0) {
        int pick = rng_below(total), g = 0;
        while (pick >= weight[g]) { pick -= weight[g]; g++; }

        int cand[Q_CELLS], nc = 0;
        for (int i = 0; i < n * n; i++) {
            if (region[i] != 255) continue;
            int r = i / n, c = i % n;
            if ((r > 0 && region[i - n] == g) || (r < n - 1 && region[i + n] == g) ||
                (c > 0 && region[i - 1] == g) || (c < n - 1 && region[i + 1] == g))
                cand[nc++] = i;
        }
        if (nc == 0) {
            /* this region is boxed in: stop picking it so we always make progress */
            total -= weight[g]; weight[g] = 0;
            if (total <= 0) {
                /* every region boxed in but cells remain: cannot happen on a connected grid */
                for (int i = 0; i < n * n; i++) if (region[i] == 255) region[i] = 0;
                return;
            }
            continue;
        }
        region[cand[rng_below(nc)]] = (uint8_t)g;
        remaining--;
    }
}

/* Reassigns single cells between neighbouring regions until the only solution
 * is `sol` (the hamsters never move, so sol stays valid). */
static bool make_unique(int n, uint8_t *region, const uint8_t *sol)
{
    for (int iter = 0; iter < 400; iter++) {
        uint8_t alt[Q_MAX];
        if (queens_count_solutions(n, region, 2, sol, alt) <= 1) return true;

        int rows[Q_MAX], nr = 0;
        for (int r = 0; r < n; r++) if (alt[r] != sol[r]) rows[nr++] = r;
        if (nr == 0) return true;
        int r = rows[rng_below(nr)];
        int cell = r * n + alt[r];
        int R = region[cell];

        int nb[4], k = 0, cr = cell / n, cc = cell % n;
        if (cr > 0) nb[k++] = cell - n;
        if (cr < n - 1) nb[k++] = cell + n;
        if (cc > 0) nb[k++] = cell - 1;
        if (cc < n - 1) nb[k++] = cell + 1;

        int kill[4], nk = 0, any[4], na = 0;
        for (int j = 0; j < k; j++) {
            int g = region[nb[j]];
            if (g == R) continue;
            any[na++] = g;
            for (int r2 = 0; r2 < n; r2++)
                if (r2 != r && region[r2 * n + alt[r2]] == g) { kill[nk++] = g; break; }
        }
        if (na == 0) continue;
        int g = nk ? kill[rng_below(nk)] : any[rng_below(na)];

        region[cell] = (uint8_t)g;
        /* region R must stay connected (it still contains its hamster) */
        int queen = -1, size = 0;
        for (int i = 0; i < n * n; i++) {
            if (region[i] == R) { size++; if (sol[i / n] == i % n) queen = i; }
        }
        if (queen < 0 || region_reach(n, region, queen, R) != size)
            region[cell] = (uint8_t)R; /* revert */
    }
    return false;
}

void queens_generate(QBoard *b, int n)
{
    uint8_t sol[Q_MAX], region[Q_CELLS];
    uint8_t keep_sol[Q_MAX], keep_region[Q_CELLS];
    bool have_unique = false, done = false;

    if (n < Q_MIN) n = Q_MIN;
    if (n > Q_MAX) n = Q_MAX;

    for (int attempt = 0; !done && (attempt < 60 || !have_unique); attempt++) {
        if (!random_placement(n, 0, sol, 0, -1)) continue;
        grow_regions(n, sol, region);
        if (!make_unique(n, region, sol)) continue;
        if (!have_unique) {
            memcpy(keep_sol, sol, sizeof(sol));
            memcpy(keep_region, region, sizeof(region));
            have_unique = true;
        }
        if (queens_logic_solvable(n, region)) {
            memcpy(keep_sol, sol, sizeof(sol));
            memcpy(keep_region, region, sizeof(region));
            done = true;
        }
    }

    /* random colour numbering so the region index tells nothing */
    int perm[Q_MAX];
    for (int i = 0; i < n; i++) perm[i] = i;
    shuffle(perm, n);

    memset(b, 0, sizeof(*b));
    b->n = (uint8_t)n;
    for (int i = 0; i < n * n; i++) b->region[i] = (uint8_t)perm[keep_region[i]];
    memcpy(b->solution, keep_sol, (size_t)n);
}

