#include "own.h"
#include "solve.h"

OwnStatus own_parse(const char *text, size_t length, uint8_t draft[81]) {
    if (!text || !draft)
        return OWN_INVALID;
    if (length > OWN_MAX_TEXT)
        return OWN_OVERSIZE;
    uint8_t cells[81];
    int used = 0;
    for (size_t i = 0; i < length; i++) {
        char ch = text[i];
        if (ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n')
            continue;
        if (ch == '.')
            ch = '0';
        if (ch < '0' || ch > '9')
            return OWN_CHARACTER;
        if (used == 81)
            return OWN_EXTRA;
        cells[used++] = ch - '0';
    }
    if (used < 81)
        return OWN_SHORT;
    for (int i = 0; i < 81; i++)
        draft[i] = cells[i];
    return OWN_PARSED;
}

OwnStatus own_check(const uint8_t draft[81], Work w, OwnResult *out) {
    if (!out)
        return OWN_INVALID;
    *out = (OwnResult){.level = -1};
    if (!draft || w.nodes > SOLVE_BUDGET)
        return OWN_INVALID;
    SolveResult r;
    solve(draft, w.nodes, &r);
    int blanks = 0;
    for (int i = 0; i < 81; i++) {
        out->clash[i] = r.clash[i];
        if (!draft[i])
            blanks++;
    }
    switch (r.status) {
    case SOLVE_NONE:
        return OWN_NONE;
    case SOLVE_MULTIPLE:
        return OWN_MULTIPLE;
    case SOLVE_EXHAUSTED:
        return OWN_SEARCH_LIMIT;
    case SOLVE_UNIQUE:
        break;
    default:
        return OWN_INVALID;
    }
    if (!blanks)
        return OWN_COMPLETE;
    int level;
    switch (grade(draft, w, &level)) {
    case MAKE_STALLED:
        return OWN_STALLED;
    case MAKE_EXHAUSTED:
        return OWN_GRADE_LIMIT;
    case MAKE_OK:
        break;
    default:
        return OWN_GRADE_INVALID;
    }
    for (int i = 0; i < 81; i++)
        out->solution[i] = r.solution[i];
    out->level = level;
    return OWN_READY;
}

const char *own_message(OwnStatus status) {
    switch (status) {
    case OWN_READY:
        return "It has exactly one solution. Good luck.";
    case OWN_NONE:
        return "These numbers cannot be completed. Look for two alike in a row, column or box.";
    case OWN_MULTIPLE:
        return "This puzzle has more than one solution. Add a number that is missing.";
    case OWN_SEARCH_LIMIT:
        return "The search stopped before it could confirm a unique solution.";
    case OWN_COMPLETE:
        return "This grid is already complete.";
    case OWN_STALLED:
        return "This puzzle needs a solving technique that is not available.";
    case OWN_GRADE_LIMIT:
        return "The difficulty check reached its limit.";
    case OWN_GRADE_INVALID:
        return "The difficulty check could not start.";
    case OWN_PARSED:
        return "Type the numbers of your puzzle, then choose Start.";
    case OWN_SHORT:
        return "The grid has fewer than 81 squares.";
    case OWN_EXTRA:
        return "The grid has more than 81 squares.";
    case OWN_CHARACTER:
        return "Use digits, dots, spaces, tabs or line breaks only.";
    case OWN_OVERSIZE:
        return "The pasted text is too long. Paste only the grid.";
    default:
        return "Enter digits from 1 to 9 or leave squares empty.";
    }
}
