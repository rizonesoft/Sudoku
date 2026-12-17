#include "solve.h"

int compare(const uint8_t *grid, const uint8_t *expected) {
    SolveResult result;
    solve(grid, SOLVE_BUDGET, &result);
    if (result.status != SOLVE_UNIQUE || result.count != 1 || result.nodes > SOLVE_BUDGET)
        return 1;
    for (int i = 0; i < 81; ++i) {
        int d = result.solution[i];
        if (d < 1 || d > 9 || d != expected[i] || (grid[i] && grid[i] != d))
            return 2;
        for (int j = 0; j < i; ++j)
            if (result.solution[j] == d &&
                (i / 9 == j / 9 || i % 9 == j % 9 || (i / 27 == j / 27 && i % 9 / 3 == j % 9 / 3)))
                return 3;
    }
    return 0;
}

int plain(const uint8_t *grid, unsigned *branches);

int compare_count(const uint8_t *grid, int expected) {
    unsigned branches;
    SolveResult result;
    solve(grid, SOLVE_BUDGET, &result);
    if (plain(grid, &branches) != expected || result.count != expected)
        return 1;
    if (expected == 2 && !branches)
        return 2;
    if (result.status != (expected == 2 ? SOLVE_MULTIPLE : expected ? SOLVE_UNIQUE : SOLVE_NONE))
        return 3;
    if (!expected)
        return 0;
    for (int i = 0; i < 81; ++i)
        if (!result.solution[i] || (grid[i] && grid[i] != result.solution[i]))
            return 4;
    return plain(result.solution, &branches) == 1 ? 0 : 5;
}
