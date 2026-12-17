#include "techniques.h"

#define ALL 1022u
static int count(unsigned m) {
    int n = 0;
    for (; m; m &= m - 1)
        ++n;
    return n;
}
static int box(int i) { return i / 27 * 3 + i % 9 / 3; }
static int peer(int a, int b) { return a != b && (a / 9 == b / 9 || a % 9 == b % 9 || box(a) == box(b)); }
static int cell(int unit, int j) {
    if (unit < 9)
        return unit * 9 + j;
    if (unit < 18)
        return j * 9 + unit - 9;
    return (unit - 18) / 3 * 27 + unit % 3 * 3 + j / 3 * 9 + j % 3;
}
static LogicStatus check(const Logic *s) {
    int open = 0;
    for (int i = 0; i < 81; ++i) {
        if (s->grid[i] > 9 || (s->mask[i] & ~ALL) || (s->grid[i] && s->mask[i]))
            return INVALID_STATE;
        if (!s->grid[i]) {
            if (!s->mask[i])
                return CONTRADICTION;
            ++open;
        }
    }
    for (int u = 0; u < 27; ++u) {
        unsigned fixed = 0, possible = 0;
        for (int j = 0; j < 9; ++j) {
            int i = cell(u, j);
            if (s->grid[i]) {
                unsigned bit = 1u << s->grid[i];
                if (fixed & bit)
                    return CONTRADICTION;
                fixed |= bit;
            }
            possible |= s->mask[i];
        }
        if (fixed & possible)
            return INVALID_STATE;
        if ((fixed | possible) != ALL)
            return CONTRADICTION;
    }
    return open ? READY : SOLVED;
}

LogicStatus logic_init(Logic *s, const uint8_t grid[81]) {
    for (int i = 0; i < 81; ++i)
        if (grid[i] > 9)
            return INVALID_STATE;
    for (int i = 0; i < 81; ++i) {
        s->grid[i] = grid[i];
        unsigned m = grid[i] ? 0 : ALL;
        for (int j = 0; j < 81; ++j)
            if (peer(i, j))
                m &= ~(1u << grid[j]);
        s->mask[i] = m;
    }
    return check(s);
}

static int emit(Step *p, int target, unsigned action, unsigned digits, int unit, int n, const uint8_t *list) {
    p->target = target;
    p->action = action;
    p->digits = digits;
    p->unit = unit;
    p->length = n;
    for (int k = 0; k < n; ++k)
        p->cells[k] = list[k];
    return 1;
}

static unsigned positions(const Logic *s, int u, unsigned bit) {
    unsigned pos = 0;
    for (int i = 0; i < 9; ++i)
        if (s->mask[cell(u, i)] & bit)
            pos |= 1u << i;
    return pos;
}

/* Each group of k cells containing only k digits is a naked subset.
   The dual uses positions for k digits confined to k cells. */
static int subset(const Logic *s, Step *p) {
    int n = p->kind / 2 + 1, hidden = p->kind % 2;
    for (int u = 0; u < 27; ++u) {
        unsigned set[9];
        for (int j = 0; j < 9; ++j)
            set[j] = hidden ? positions(s, u, 2u << j) : s->mask[cell(u, j)];
        for (int a = 0; a < 9; ++a) {
            if (!set[a] || count(set[a]) > n)
                continue;
            for (int b = n >= 2 ? a + 1 : a; b < (n >= 2 ? 9 : a + 1); ++b) {
                if (!set[b] || count(set[a] | set[b]) > n)
                    continue;
                for (int c = n == 3 ? b + 1 : b; c < (n == 3 ? 9 : b + 1); ++c) {
                    unsigned combined = set[a] | set[b] | set[c];
                    if (!set[c] || count(combined) != n)
                        continue;
                    unsigned chosen = (1u << a) | (1u << b) | (1u << c);
                    unsigned cells = hidden ? combined : chosen;
                    unsigned digits = hidden ? chosen << 1 : combined;
                    uint8_t list[3];
                    int k = 0;
                    for (int j = 0; j < 9; ++j)
                        if (cells & (1u << j))
                            list[k++] = cell(u, j);
                    if (n == 1)
                        return emit(p, list[0], digits, digits, u, 1, list);
                    for (int j = 0; j < 9; ++j) {
                        if (!!(cells & (1u << j)) != hidden)
                            continue;
                        int target = cell(u, j);
                        unsigned remove = s->mask[target] & (hidden ? ~digits : digits);
                        if (remove)
                            return emit(p, target, remove, digits, u, n, list);
                    }
                }
            }
        }
    }
    return 0;
}

static int locked(const Logic *s, Step *p) {
    int pointing = p->kind == POINTING;
    for (int u = pointing ? 18 : 0; u < (pointing ? 27 : 18); ++u)
        for (unsigned d = 2; d <= 512; d *= 2) {
            unsigned pos = positions(s, u, d);
            int n = count(pos);
            if (n < 2 || n > 3)
                continue;
            uint8_t list[3];
            int k = 0;
            for (int j = 0; j < 9; ++j)
                if (pos & (1u << j))
                    list[k++] = cell(u, j);
            for (int axis = 0; axis < (pointing ? 2 : 1); ++axis) {
                int v = !pointing ? 18 + box(list[0]) : axis ? 9 + list[0] % 9 : list[0] / 9;
                int inside = 0;
                for (int j = 0; j < 9; ++j)
                    for (int i = 0; i < n; ++i)
                        inside += cell(v, j) == list[i];
                if (inside != n)
                    continue;
                for (int j = 0; j < 9; ++j) {
                    int t = cell(v, j);
                    int source = pointing ? 18 + box(t) : u < 9 ? t / 9 : 9 + t % 9;
                    if ((s->mask[t] & d) && source != u)
                        return emit(p, t, d, d, u, n, list);
                }
            }
        }
    return 0;
}

static int fish(const Logic *s, Step *p) {
    int n = p->kind == X_WING ? 2 : 3;
    for (int base = 0; base <= 9; base += 9)
        for (unsigned d = 2; d <= 512; d *= 2) {
            unsigned mask[9];
            for (int j = 0; j < 9; ++j) {
                unsigned pos = positions(s, base + j, d);
                int width = count(pos);
                mask[j] = width >= 2 && width <= n ? pos : 0;
            }
            for (int a = 0; a < 9; ++a)
                if (mask[a])
                    for (int b = a + 1; b < 9; ++b)
                        if (mask[b])
                            for (int c = n == 3 ? b + 1 : b; c < (n == 3 ? 9 : b + 1); ++c) {
                                unsigned cols = mask[a] | mask[b] | mask[c];
                                if (!mask[c] || count(cols) != n)
                                    continue;
                                int lines[] = {a, b, c};
                                uint8_t list[9];
                                int k = 0;
                                for (int v = 0; v < n; ++v)
                                    for (int j = 0; j < 9; ++j)
                                        if (mask[lines[v]] & (1u << j))
                                            list[k++] = cell(base + lines[v], j);
                                for (int v = 0; v < 9; ++v)
                                    if (v != a && v != b && v != c)
                                        for (int j = 0; j < 9; ++j)
                                            if ((cols & (1u << j)) && (s->mask[cell(base + v, j)] & d))
                                                return emit(p, cell(base + v, j), d, d, base + a, k, list);
                            }
        }
    return 0;
}

static int wings(const Logic *s, Step *p) {
    int xyz = p->kind == XYZ_WING;
    for (int a = 0; a < 81; ++a)
        if (count(s->mask[a]) == 2 + xyz)
            for (int b = 0; b < 81; ++b)
                if (peer(a, b) && count(s->mask[b]) == 2)
                    for (int c = b + 1; c < 81; ++c)
                        if (peer(a, c) && count(s->mask[c]) == 2) {
                            unsigned x = s->mask[a], y = s->mask[b], z = s->mask[c], common = y & z;
                            if (count(x | y | z) != 3 || count(common) != 1 || !!(x & common) != xyz)
                                continue;
                            for (int i = 0; i < 81; ++i)
                                if (i != a && (s->mask[i] & common) && peer(i, b) && peer(i, c) &&
                                    (!xyz || peer(i, a))) {
                                    uint8_t list[] = {a, b, c};
                                    return emit(p, i, common, x | y | z, 0, 3, list);
                                }
                        }
    return 0;
}

/* Conjugate pairs force opposite colours. A colour seeing itself is
   false everywhere. A candidate seeing both colours is false as well. */
static int colour_step(Step *p, int target, unsigned d, int n, const uint8_t *list, const uint8_t *colour) {
    for (int i = 0; i < n; i++)
        p->side[i] = colour[list[i]];
    return emit(p, target, d, d, 0, n, list);
}

static int colouring(const Logic *s, Step *p) {
    for (unsigned d = 2; d <= 512; d *= 2) {
        uint8_t colour[81] = {0};
        unsigned links[27] = {0};
        for (int u = 0; u < 27; ++u) {
            unsigned pos = positions(s, u, d);
            if (count(pos) == 2)
                links[u] = pos;
        }
        for (int root = 0; root < 81; ++root)
            if ((s->mask[root] & d) && !colour[root]) {
                uint8_t list[81] = {(uint8_t)root};
                colour[root] = 1;
                int n = 1;
                for (int i = 0; i < n; ++i) {
                    int a = list[i];
                    int units[] = {a / 9, 9 + a % 9, 18 + box(a)};
                    for (int j = 0; j < 3; ++j) {
                        int u = units[j];
                        if (!links[u])
                            continue;
                        for (int k = 0; k < 9; ++k)
                            if (links[u] & (1u << k)) {
                                int b = cell(u, k);
                                if (b == a)
                                    continue;
                                if (colour[b] == colour[a])
                                    return -1;
                                if (!colour[b]) {
                                    colour[b] = 3 - colour[a];
                                    list[n++] = b;
                                }
                            }
                    }
                }
                if (n == 1)
                    continue;
                for (int i = 0; i < n; ++i)
                    for (int j = 0; j < i; ++j)
                        if (peer(list[i], list[j]) && colour[list[i]] == colour[list[j]])
                            return colour_step(p, list[i], d, n, list, colour);
                for (int t = 0; t < 81; ++t)
                    if (s->mask[t] & d) {
                        unsigned seen = 0;
                        for (int i = 0; i < n; ++i)
                            if (peer(t, list[i]))
                                seen |= colour[list[i]];
                        if (seen == 3)
                            return colour_step(p, t, d, n, list, colour);
                    }
            }
    }
    return 0;
}

/* Try both implications of each bivalue start. A false start digit
   forces the other digit, then the next cell's other digit, and so on. */
static int chain(const Logic *s, Step *p, uint32_t budget) {
    uint8_t list[13], next[13], used[81] = {0};
    unsigned forced[13];
    for (int i = 0; i < 81; ++i)
        if (count(s->mask[i]) == 2)
            for (unsigned d = 2; d <= 512; d *= 2)
                if (s->mask[i] & d) {
                    int depth = 0;
                    list[0] = i;
                    forced[0] = s->mask[i] ^ d;
                    next[0] = 0;
                    used[i] = 1;
                    while (depth >= 0) {
                        if (depth == 12 || next[depth] == 81) {
                            used[list[depth--]] = 0;
                            continue;
                        }
                        int b = next[depth]++;
                        if (used[b] || !peer(list[depth], b) || !(s->mask[b] & forced[depth]) ||
                            count(s->mask[b]) != 2)
                            continue;
                        if (!budget)
                            return -2;
                        --budget;
                        unsigned out = s->mask[b] ^ forced[depth];
                        list[depth + 1] = b;
                        if (out == d && depth >= 1) {
                            for (int t = 0; t < 81; ++t)
                                if (!used[t] && peer(t, i) && peer(t, b) && (s->mask[t] & d))
                                    return emit(p, t, d, d, 0, depth + 2, list);
                        }
                        used[b] = 1;
                        forced[++depth] = out;
                        next[depth] = 0;
                    }
                }
    return 0;
}

static LogicStatus detect(const Logic *s, Rule rule, Step *p, uint32_t budget) {
    *p = (Step){.kind = rule};
    int found;
    if (rule <= HIDDEN_TRIPLE)
        found = subset(s, p);
    else if (rule <= CLAIMING)
        found = locked(s, p);
    else if (rule <= SWORDFISH)
        found = fish(s, p);
    else if (rule <= XYZ_WING)
        found = wings(s, p);
    else if (rule == COLOURING)
        found = colouring(s, p);
    else
        found = chain(s, p, budget);
    if (found < 0)
        return found == -1 ? CONTRADICTION : LIMIT;
    return found ? DEDUCTION : STALLED;
}

LogicStatus logic_find(const Logic *s, Rule rule, Step *p, uint32_t budget) {
    if ((unsigned)rule >= RULE_COUNT)
        return INVALID_STATE;
    LogicStatus status = check(s);
    return status == READY ? detect(s, rule, p, budget) : status;
}

LogicStatus logic_next(const Logic *s, Step *p, uint32_t budget) {
    LogicStatus status = check(s);
    if (status != READY)
        return status;
    for (int r = 0; r < RULE_COUNT; ++r) {
        status = detect(s, r, p, budget);
        if (status != STALLED)
            return status;
    }
    return STALLED;
}

LogicStatus logic_apply(Logic *s, const Step *p, uint32_t budget) {
    Step expected;
    LogicStatus status = logic_find(s, p->kind, &expected, budget);
    if (status != DEDUCTION)
        return status == LIMIT ? LIMIT : INVALID_STATE;
    if (expected.target != p->target || expected.digits != p->digits || expected.action != p->action ||
        expected.unit != p->unit || expected.length != p->length)
        return INVALID_STATE;
    for (int j = 0; j < p->length; ++j)
        if (p->cells[j] != expected.cells[j] || p->side[j] != expected.side[j])
            return INVALID_STATE;
    int t = p->target;
    if (p->kind <= HIDDEN_SINGLE) {
        for (int d = 1; d <= 9; ++d)
            if (p->action == (1u << d))
                s->grid[t] = d;
        s->mask[t] = 0;
        for (int i = 0; i < 81; ++i)
            if (peer(i, t))
                s->mask[i] &= ~p->action;
    } else
        s->mask[t] &= ~p->action;
    return check(s);
}
