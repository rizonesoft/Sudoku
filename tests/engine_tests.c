/* Exits 0, or with the number of the first check that failed. */
#include <impossible/base.h>
#include "engine.h"
#include "solve.h"
#include "techniques.h"

static int clashes(int a, int b, int c, int d) {
    uint8_t grid[81] = {0};
    SolveResult result;
    grid[a] = grid[b] = 3;
    if (c >= 0)
        grid[c] = grid[d] = 3;
    grid[40] = 7;
    solve(grid, 0, &result);
    if (result.status != SOLVE_EXHAUSTED || result.nodes)
        return 0;
    solve(grid, 1, &result);
    if (result.status != SOLVE_NONE || result.nodes != 1)
        return 0;
    for (int i = 0; i < 81; ++i)
        if (result.clash[i] != (i == a || i == b || i == c || i == d))
            return 0;
    return 1;
}

static int techniques(void) {
    Logic s;
    Step p;
    const uint8_t empty[81] = {0};
    if (logic_init(&s, empty) != READY)
        return 20;
    s.mask[0] = s.mask[1] = 6;
    s.mask[2] = 14;
    if (logic_next(&s, &p, CHAIN_BUDGET) != DEDUCTION || p.kind != NAKED_PAIR || p.target != 2 ||
        p.digits != 6 || p.action != 6 || p.unit || p.length != 2 || p.cells[0] != 0 || p.cells[1] != 1)
        return 21;
    p.action = 8;
    if (logic_apply(&s, &p, CHAIN_BUDGET) != INVALID_STATE || s.mask[2] != 14)
        return 22;
    p.action = 6;
    if (logic_apply(&s, &p, CHAIN_BUDGET) != READY || s.mask[2] != 8)
        return 23;
    if (logic_next(&s, &p, CHAIN_BUDGET) != DEDUCTION || p.kind != NAKED_SINGLE || p.target != 2 ||
        p.action != 8)
        return 24;
    if (logic_apply(&s, &p, CHAIN_BUDGET) != READY || s.grid[2] != 3 || s.mask[2] || (s.mask[8] & 8))
        return 25;
    if (logic_apply(&s, &p, CHAIN_BUDGET) != INVALID_STATE)
        return 26;
    return 0;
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
    for (int i = 0; i < 81; ++i) {
        if (!r.solution[i] || r.solution[i] > 9)
            return 15;
        for (int j = 0; j < i; ++j)
            if (r.solution[i] == r.solution[j] &&
                (i / 9 == j / 9 || i % 9 == j % 9 || (i / 27 == j / 27 && i % 9 / 3 == j % 9 / 3)))
                return 16;
    }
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
    return techniques();
}
