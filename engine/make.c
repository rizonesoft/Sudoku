#include "make.h"
#include "solve.h"
#include "techniques.h"

int tier(unsigned rule) {
    if (rule >= RULE_COUNT)
        return -1;
    if (rule <= HIDDEN_SINGLE)
        return EASY;
    if (rule <= HIDDEN_PAIR)
        return MEDIUM;
    if (rule <= CLAIMING)
        return HARD;
    if (rule <= XYZ_WING)
        return EXPERT;
    return MASTER;
}

MakeStatus grade(const uint8_t grid[81], Work w, int *level) {
    Logic s;
    Step step;
    if (!grid || !level || w.chains > CHAIN_BUDGET || w.steps > 729 || logic_init(&s, grid) != READY)
        return MAKE_INVALID;
    int peak = -1;
    for (unsigned i = 0; i < w.steps; i++) {
        LogicStatus st = logic_next(&s, &step, w.chains);
        if (st == LIMIT)
            return MAKE_EXHAUSTED;
        if (st != DEDUCTION)
            return MAKE_STALLED;
        int t = tier(step.kind);
        if (peak < t)
            peak = t;
        st = logic_apply(&s, &step, w.chains);
        if (st == SOLVED) {
            *level = peak;
            return MAKE_OK;
        }
        if (st != READY)
            return st == LIMIT ? MAKE_EXHAUSTED : MAKE_INVALID;
    }
    return MAKE_EXHAUSTED;
}

/* Mix a counter using the MurmurHash3 finalizer. */
static uint32_t draw(uint32_t *state) {
    uint32_t x = (*state += 0x9e3779b9u);
    x = (x ^ (x >> 16)) * 0x85ebca6bu;
    x = (x ^ (x >> 13)) * 0xc2b2ae35u;
    return x ^ (x >> 16);
}

static void shuffle(uint32_t *state, uint8_t *a, int n) {
    for (int i = 0; i < n; i++) {
        int j = draw(state) % (i + 1);
        if (i != j)
            a[i] = a[j];
        a[j] = i;
    }
}

static int carve(uint32_t state, Work w, uint8_t grid[81]) {
    uint8_t digits[9], order[41];
    for (int i = 0; i < 81; i++)
        grid[i] = 0;
    for (int b = 0; b < 3; b++) {
        shuffle(&state, digits, 9);
        for (int j = 0; j < 9; j++)
            grid[30 * b + j / 3 * 9 + j % 3] = digits[j] + 1;
    }
    SolveResult r;
    solve(grid, w.nodes, &r);
    if (r.status != SOLVE_MULTIPLE && r.status != SOLVE_UNIQUE)
        return 0;
    for (int i = 0; i < 81; i++)
        grid[i] = r.solution[i];
    shuffle(&state, order, 41);
    for (int j = 0; j < 41; j++) {
        int a = order[j], b = 80 - a;
        uint8_t x = grid[a], y = grid[b];
        grid[a] = grid[b] = 0;
        solve(grid, w.nodes, &r);
        if (r.status != SOLVE_UNIQUE) {
            grid[a] = x;
            grid[b] = y;
            if (r.status != SOLVE_MULTIPLE)
                return 0;
        }
    }
    return 1;
}

MakeStatus make(uint32_t seed, int level, Work w, Puzzle *out) {
    if (!out || (unsigned)level >= LEVELS || w.attempts > DEFAULT_WORK.attempts || w.nodes > SOLVE_BUDGET ||
        w.chains > CHAIN_BUDGET || w.steps > 729)
        return MAKE_INVALID;
    Puzzle p = {seed, level, {0}};
    uint32_t state = draw(&seed);
    for (unsigned attempt = 0; attempt < w.attempts; attempt++) {
        int peak;
        if (carve(draw(&state), w, p.grid) && grade(p.grid, w, &peak) == MAKE_OK && peak == level) {
            *out = p;
            return MAKE_OK;
        }
    }
    return MAKE_EXHAUSTED;
}

void stock_init(Stock *s, uint32_t seed) {
    s->next = seed;
    for (int i = 0; i < LEVELS; i++)
        s->count[i] = 0;
}

MakeStatus stock_idle(Stock *s, int level) {
    if (!s || (unsigned)level >= LEVELS || s->count[level] > 2)
        return MAKE_INVALID;
    int n = s->count[level];
    if (n == 2)
        return MAKE_FULL;
    Puzzle p;
    MakeStatus status = make(s->next++, level, DEFAULT_WORK, &p);
    if (status != MAKE_OK)
        return status;
    if (n) {
        int i = 0;
        while (i < 81 && p.grid[i] == s->slots[level][0].grid[i])
            ++i;
        if (i == 81)
            return MAKE_DUPLICATE;
    }
    s->slots[level][n] = p;
    ++s->count[level];
    return MAKE_OK;
}

MakeStatus stock_take(Stock *s, int level, Puzzle *out) {
    if (!s || !out || (unsigned)level >= LEVELS || s->count[level] > 2)
        return MAKE_INVALID;
    if (!s->count[level])
        return MAKE_EMPTY;
    const Puzzle *p = &s->slots[level][0];
    if (p->level != level)
        return MAKE_INVALID;
    for (int i = 0; i < 40; i++)
        if (!p->grid[i] != !p->grid[80 - i])
            return MAKE_INVALID;
    SolveResult r;
    int peak;
    solve(p->grid, SOLVE_BUDGET, &r);
    if (r.status != SOLVE_UNIQUE || grade(p->grid, DEFAULT_WORK, &peak) != MAKE_OK || peak != level)
        return MAKE_INVALID;
    *out = *p;
    if (--s->count[level])
        s->slots[level][0] = s->slots[level][1];
    return MAKE_OK;
}
