#include "hint.h"
#include "game_internal.h"

typedef struct {
    char *data;
    unsigned n;
} Text;
static void put(Text *t, const char *words) {
    for (int i = 0; words[i] && t->n < HINT_TEXT - 1; i++)
        t->data[t->n++] = words[i];
    t->data[t->n] = 0;
}
static void number(Text *t, int n) {
    char str[3] = {(char)('0' + n / 10), (char)('0' + n % 10), 0};
    put(t, str + (n < 10));
}
static void square(Text *t, int i, int capital) {
    put(t, capital ? "Row " : "row ");
    number(t, i / 9 + 1);
    put(t, ", column ");
    number(t, i % 9 + 1);
}
static void unit(Text *t, int u) {
    put(t, u < 9 ? "row " : u < 18 ? "column " : "box ");
    number(t, u % 9 + 1);
}
static void digits(Text *t, unsigned mask) {
    int first = 1;
    for (int i = 1; i <= 9; i++)
        if (mask & (1u << i)) {
            if (!first)
                put(t, ", ");
            number(t, i);
            first = 0;
        }
}
static void group(Text *t, const Step *p, int side) {
    int first = 1;
    for (int i = 0; i < p->length; i++) {
        if (side && p->side[i] != side)
            continue;
        if (!first)
            put(t, ", ");
        first = 0;
        put(t, "r");
        number(t, p->cells[i] / 9 + 1);
        put(t, "c");
        number(t, p->cells[i] % 9 + 1);
    }
}

static void cells(Text *t, const Step *p) { group(t, p, 0); }

int hint_reason(const Logic *s, const Step *p, char text[HINT_TEXT]) {
    if (!text)
        return 0;
    text[0] = 0;
    if (!s || !p)
        return 0;
    Logic after = *s;
    LogicStatus status = logic_apply(&after, p, CHAIN_BUDGET);
    if (status != READY && status != SOLVED)
        return 0;
    Text t = {text, 0};
    int k = p->kind;
    if (k == NAKED_SINGLE) {
        Logic base;
        logic_init(&base, s->grid);
        put(&t, base.mask[p->target] == p->action ? "Its row, column and box already hold "
                                                  : "Earlier deductions and its peers rule out ");
        digits(&t, 1022u & ~p->action);
        put(&t, ". Only ");
        digits(&t, p->action);
        put(&t, " is left.");
    } else if (k == HIDDEN_SINGLE) {
        put(&t, "In ");
        unit(&t, p->unit);
        put(&t, " every other empty square rules out ");
        digits(&t, p->action);
        put(&t, ".");
    } else if (k <= HIDDEN_TRIPLE) {
        put(&t, "In ");
        unit(&t, p->unit);
        put(&t, ", ");
        if (k % 2) {
            digits(&t, p->digits);
            put(&t, " can only go in ");
            cells(&t, p);
            put(&t, ". No other digits fit there.");
        } else {
            cells(&t, p);
            put(&t, " must use ");
            digits(&t, p->digits);
            put(&t, ". No other square in this group can use them.");
        }
    } else if (k <= CLAIMING) {
        put(&t, "In ");
        unit(&t, p->unit);
        put(&t, ", ");
        digits(&t, p->digits);
        put(&t, " can only go in ");
        cells(&t, p);
        put(&t, k == POINTING ? ". That rules it out elsewhere on the same line."
                              : ". That rules it out elsewhere in their box.");
    } else if (k <= SWORDFISH) {
        put(&t, "For ");
        digits(&t, p->digits);
        put(&t, ", the only places in these ");
        put(&t, k == X_WING ? "two " : "three ");
        put(&t, p->unit < 9 ? "rows are " : "columns are ");
        cells(&t, p);
        put(&t, p->unit < 9 ? ". They use all those columns, excluding the target."
                            : ". They use all those rows, excluding the target.");
    } else if (k <= XYZ_WING) {
        put(&t, "Consider ");
        cells(&t, p);
        put(&t, ". Each choice in the first square forces ");
        digits(&t, p->action);
        put(&t, k == XY_WING ? " into one of the other two." : " into one of the three.");
        put(&t, k == XY_WING ? " The target sees both of them." : " The target sees all three.");
    } else if (k == COLOURING) {
        int side = 0;
        for (int i = 0; i < p->length; i++)
            if (p->cells[i] == p->target)
                side = p->side[i];
        put(&t, "For ");
        digits(&t, p->action);
        put(&t, ", each linked pair needs one true square. Side A has ");
        group(&t, p, 1);
        put(&t, ". Side B has ");
        group(&t, p, 2);
        put(&t, ". ");
        if (side) {
            put(&t, side == 1 ? "Two squares on side A clash" : "Two squares on side B clash");
            put(&t, ", so that side is false.");
        } else
            put(&t, "The target sees both sides, so either choice rules it out.");
    } else {
        put(&t, "Follow the two choices in each square along ");
        cells(&t, p);
        put(&t, ". If the first end lacks ");
        digits(&t, p->action);
        put(&t, ", the other end must take it. The target sees both ends.");
    }
    return t.n < HINT_TEXT - 1;
}

const char *hint_button(HintStatus stage) {
    switch (stage) {
    case HINT_WHERE:
        return "Why?";
    case HINT_WHY:
        return "Show digit";
    case HINT_PLACE:
        return "Place it";
    case HINT_REMOVE:
        return "Remove notes";
    default:
        return 0;
    }
}

static HintStatus clear(Hint *h, HintStatus status) {
    if (h)
        *h = (Hint){.stage = status, .target = -1};
    return status;
}

/* Player annotations never supply proof. The game retains only logical
   exclusions, with digit constraints rebuilt from the current grid. */
static HintStatus deduction(const Game *g, Hint *h, Logic *logic, Step *step, uint32_t budget) {
    if (!g || !h || budget > CHAIN_BUDGET || g->board.selected >= 81 || g->cursor > g->used ||
        g->used > HISTORY || g->head >= HISTORY)
        return clear(h, HINT_INVALID);
    if (g->paused)
        return clear(h, HINT_PAUSED);
    for (int i = 0; i < 81; i++) {
        if (g->board.grid[i] > 9 || !g->answer[i] || g->answer[i] > 9)
            return clear(h, HINT_INVALID);
        if (g->clues[i] && (g->clues[i] != g->board.grid[i] || g->clues[i] != g->answer[i]))
            return clear(h, HINT_CONTRADICTION);
    }
    Logic answer;
    if (logic_init(&answer, g->answer) != SOLVED)
        return clear(h, HINT_INVALID);
    Check check = game_errors(g);
    if (check.wrong) {
        clear(h, HINT_WRONG);
        Text t = {h->text, 0};
        if (check.wrong == 1)
            put(&t, "One number is");
        else {
            number(&t, check.wrong);
            put(&t, " numbers are");
        }
        put(&t, " wrong. The first is at ");
        square(&t, check.first, 0);
        put(&t, ".");
        h->target = check.first;
        return h->stage;
    }
    LogicStatus st = logic_init(logic, g->board.grid);
    if (st == SOLVED)
        return clear(h, HINT_SOLVED);
    if (st != READY || g->board.solved)
        return clear(h, HINT_CONTRADICTION);
    for (int i = 0; i < 81; i++) {
        unsigned removed = g->board.excluded[i];
        if ((removed & ~1022u) || (removed & (1u << g->answer[i])))
            return clear(h, HINT_INVALID);
        logic->mask[i] &= ~removed;
    }
    st = logic_next(logic, step, budget);
    if (st == LIMIT)
        return clear(h, HINT_LIMIT);
    if (st == STALLED)
        return clear(h, HINT_STALLED);
    if (st != DEDUCTION)
        return clear(h, HINT_CONTRADICTION);
    return HINT_WHERE;
}

HintStatus hint_start(Game *g, Hint *h, uint32_t budget) {
    Logic logic;
    Step p;
    HintStatus status = deduction(g, h, &logic, &p, budget);
    if (status != HINT_WHERE)
        return status;
    clear(h, HINT_WHERE);
    h->source = g->board;
    h->budget = budget;
    for (int i = 0; i < 81; i++)
        h->clues[i] = g->clues[i];
    h->target = p.target;
    Text t = {h->text, 0};
    put(&t, "Look at ");
    square(&t, p.target, 0);
    put(&t, ".");
    g->hint_used = 1;
    return h->stage;
}

static HintStatus refresh(const Game *g, Hint *h, Logic *s, Step *p) {
    if (!h)
        return HINT_INVALID;
    HintStatus status = deduction(g, h, s, p, h->budget);
    if (status != HINT_WHERE)
        return status;
    const Position *a = &g->board, *b = &h->source;
    if (!g->hint_used || p->target != h->target)
        return clear(h, HINT_STALE);
    for (int i = 0; i < 81; i++)
        if (a->excluded[i] != b->excluded[i] || g->clues[i] != h->clues[i] || a->grid[i] != b->grid[i] ||
            a->notes[i] != b->notes[i] || a->colour[i] != b->colour[i])
            return clear(h, HINT_STALE);
    return HINT_WHERE;
}

HintStatus hint_next(const Game *g, Hint *h) {
    Logic s;
    Step p;
    HintStatus status = refresh(g, h, &s, &p);
    if (status != HINT_WHERE)
        return status;
    if (h->stage == HINT_WHERE) {
        if (!hint_reason(&s, &p, h->text))
            return clear(h, HINT_INVALID);
        return h->stage = HINT_WHY;
    }
    if (h->stage != HINT_WHY)
        return clear(h, HINT_STALE);
    Text t = {h->text, 0};
    if (p.kind <= HIDDEN_SINGLE) {
        square(&t, p.target, 1);
        put(&t, " takes ");
        digits(&t, p.action);
        h->stage = HINT_PLACE;
    } else {
        put(&t, "Remove ");
        digits(&t, p.action);
        put(&t, " from ");
        square(&t, p.target, 0);
        h->stage = HINT_REMOVE;
    }
    put(&t, ".");
    return h->stage;
}

HintStatus hint_apply(Game *g, Hint *h, uint64_t now) {
    Logic s;
    Step p;
    HintStatus status = refresh(g, h, &s, &p);
    if (status != HINT_WHERE)
        return status;
    if (p.kind <= HIDDEN_SINGLE) {
        if (h->stage != HINT_PLACE)
            return clear(h, HINT_STALE);
        int d = 1;
        while (d < 9 && p.action != (1u << d))
            d++;
        game_edit_at(g, p.target, PLACE, d, now);
    } else {
        if (h->stage != HINT_REMOVE)
            return clear(h, HINT_STALE);
        Position next = g->board;
        next.notes[p.target] &= ~p.action;
        next.selected = p.target;
        next.excluded[p.target] |= p.action;
        game_commit(g, next, now);
    }
    return clear(h, HINT_APPLIED);
}
