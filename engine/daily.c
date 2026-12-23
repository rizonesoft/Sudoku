#include "daily.h"

uint32_t ordinal(Date d) {
    static const unsigned start[] = {0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334, 365};
    if (d.year < 1 || d.year > 9999 || d.month < 1 || d.month > 12 || d.day < 1)
        return 0;
    int leap = d.year % 4 == 0 && (d.year % 100 != 0 || d.year % 400 == 0);
    unsigned first = start[d.month - 1];
    if ((unsigned)d.day > start[d.month] - first + (d.month == 2 && leap))
        return 0;
    unsigned y = d.year - 1;
    return y * 365 + y / 4 - y / 100 + y / 400 + first + (d.month > 2 && leap) + d.day;
}

MakeStatus daily_make(Date selected, Date today, uint32_t attempts, Daily *out) {
    static const int week[] = {EASY, MEDIUM, MEDIUM, HARD, EXPERT, MASTER, HARD};
    uint32_t day = ordinal(selected);
    if (!out || !day || day > ordinal(today))
        return MAKE_INVALID;
    Work w = DEFAULT_WORK;
    w.attempts = attempts;
    Puzzle puzzle;
    MakeStatus status = make(day, week[(day - 1) % 7], w, &puzzle);
    if (status == MAKE_OK)
        *out = (Daily){selected, today, puzzle};
    return status;
}

static int valid(Streak s) { return s.last <= 3652059 && s.count <= s.last && (!!s.last == !!s.count); }

uint32_t daily_count(Streak s, Date today) {
    uint32_t day = ordinal(today);
    return valid(s) && day && day <= s.last + 1 ? s.count : 0;
}

Credit daily_credit(const Daily *daily, Date today, Streak *s) {
    uint32_t day = ordinal(today);
    if (!s || !valid(*s) || !daily)
        return CREDIT_INVALID;
    if (!day)
        return CREDIT_NO_DATE;
    uint32_t selected = ordinal(daily->selected), opened = ordinal(daily->opened);
    if (!selected || selected > opened)
        return CREDIT_INVALID;
    if (selected != opened || selected != day || day <= s->last)
        return NO_CREDIT;
    s->count = day == s->last + 1 ? s->count + 1 : 1;
    s->last = day;
    return CREDITED;
}

Credit daily_finish(const Daily *daily, const Game *game, Date today, Streak *s) {
    if (!game || !s)
        return CREDIT_INVALID;
    Streak next = *s;
    Credit credit = daily_credit(daily, today, &next);
    if (credit != CREDITED || !game->board.solved)
        return credit == CREDITED ? NO_CREDIT : credit;
    /* Verify restored identity and the actual completion, even after a restart. */
    Daily expected;
    if (daily_make(today, today, DEFAULT_WORK.attempts, &expected) != MAKE_OK ||
        daily->puzzle.seed != ordinal(today) || daily->puzzle.level != expected.puzzle.level)
        return CREDIT_INVALID;
    SolveResult r;
    solve(expected.puzzle.grid, SOLVE_BUDGET, &r);
    if (r.status != SOLVE_UNIQUE)
        return CREDIT_INVALID;
    for (int i = 0; i < 81; i++) {
        if (expected.puzzle.grid[i] != daily->puzzle.grid[i] || game->clues[i] != expected.puzzle.grid[i] ||
            game->board.grid[i] != r.solution[i])
            return CREDIT_INVALID;
    }
    *s = next;
    return CREDITED;
}
