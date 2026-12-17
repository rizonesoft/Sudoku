/* Exits 0, or with the number of the first check that failed. */
#include <impossible/base.h>
#include "engine.h"
#include "solve.h"

static int clashes(int a, int b, int c, int d) {
    uint8_t grid[81] = {0};
    SolveResult result;
    grid[a] = grid[b] = 3;
    if (c >= 0)
        grid[c] = grid[d] = 3;
    solve(grid, 1, &result);
    if (result.status != SOLVE_NONE)
        return 0;
    for (int i = 0; i < 81; ++i)
        if (result.clash[i] != (grid[i] != 0))
            return 0;
    return 1;
}

int im_main(void) {
    static const char hard[] =
        "500000000000009200360408050007090000010002500040000080000000940200007005070600000";
    static const char answer[] =
        "591236478784159236362478159827594361613782594945361782156823947238947615479615823";
    uint8_t grid[81] = {0};
    SolveResult r;
    if (engine_version() != 0)
        return 1;
    solve(grid, 0, &r);
    if (r.status != SOLVE_EXHAUSTED || r.nodes)
        return 2;
    solve(grid, 81, &r);
    if (r.status != SOLVE_EXHAUSTED || r.nodes != 81 || r.count)
        return 3;
    solve(grid, 82, &r);
    if (r.status != SOLVE_EXHAUSTED || r.count != 1 || r.nodes != 82)
        return 4;
    solve(grid, SOLVE_BUDGET, &r);
    if (r.status != SOLVE_MULTIPLE || r.count != 2)
        return 5;
    for (int v = 10; v <= 255; ++v) {
        grid[80] = (uint8_t)v;
        solve(grid, SOLVE_BUDGET, &r);
        if (r.status != SOLVE_INVALID || r.nodes)
            return 6;
    }
    if (!clashes(0, 8, -1, -1) || !clashes(0, 72, -1, -1) || !clashes(0, 20, -1, -1) ||
        !clashes(0, 8, 0, 72) || !clashes(0, 8, 64, 73))
        return 7;
    for (int i = 0; i < 81; ++i)
        grid[i] = hard[i] - '0';
    solve(grid, 5, &r);
    if (r.status != SOLVE_EXHAUSTED || r.nodes != 5)
        return 8;
    solve(grid, SOLVE_BUDGET, &r);
    if (r.status != SOLVE_UNIQUE || r.count != 1 || !r.forced)
        return 9;
    for (int i = 0; i < 81; ++i)
        if (r.solution[i] != answer[i] - '0' || grid[i] != hard[i] - '0')
            return 10;
    uint32_t required = r.nodes;
    solve(grid, required, &r);
    if (r.status != SOLVE_UNIQUE || r.nodes != required)
        return 13;
    solve(grid, required - 1, &r);
    if (r.status != SOLVE_EXHAUSTED || r.nodes != required - 1)
        return 14;
    grid[1] = 2;
    solve(grid, SOLVE_BUDGET, &r);
    if (r.status != SOLVE_NONE || r.count)
        return 11;
    for (int i = 0; i < 81; ++i)
        if (r.clash[i])
            return 12;
    return 0;
}
