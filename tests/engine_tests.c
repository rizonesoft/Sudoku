/* Exits 0, or with the number of the first check that failed. */
#include "engine.h"
#include "solve.h"
#include "techniques.h"
#include "make.h"
#include "game.h"
#include "daily.h"
#include "own.h"
#include "hint.h"
#include "store.h"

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

static int generation(void) {
    static const char expected[LEVELS][82] = {
        "600000400000000016009560320000004030500328001090600000034096200250000000001000007",
        "800005070760000000045006000000400500051090740009007000000800490000000061010900003",
        "620700040004001709700000060000009207000107000502400000060000005407800300090006072",
        "080100000000020406670090108060700300300000001005009070403070065708030000000004030",
        "070006000006000000100009304002010706080907050704030800503100007000000900000400010",
    };
    Stock stock;
    stock_init(&stock, 0);
    Puzzle p = {0};
    if (make(0, LEVELS, DEFAULT_WORK, &p) != MAKE_INVALID || stock_take(&stock, EASY, &p) != MAKE_EMPTY)
        return 30;
    Work w = DEFAULT_WORK;
    w.attempts = 0;
    if (make(0, EASY, w, &p) != MAKE_EXHAUSTED || p.grid[0])
        return 31;
    w = DEFAULT_WORK;
    w.nodes = 1;
    w.attempts = 1;
    if (make(0, EASY, w, &p) != MAKE_EXHAUSTED || make(2, MASTER, DEFAULT_WORK, &p) != MAKE_OK)
        return 37;
    Puzzle before = p;
    w.nodes = 356;
    if (make(0, MEDIUM, w, &p) != MAKE_EXHAUSTED || p.seed != before.seed || p.level != before.level)
        return 43;
    for (int i = 0; i < 81; i++)
        if (p.grid[i] != before.grid[i])
            return 44;
    int peak = -1;
    w = DEFAULT_WORK;
    w.chains = 0;
    if (grade(p.grid, w, &peak) != MAKE_EXHAUSTED || peak != -1)
        return 38;
    w = DEFAULT_WORK;
    w.steps = 1;
    if (grade(p.grid, w, &peak) != MAKE_EXHAUSTED || peak != -1)
        return 39;
    w.steps = 730;
    if (make(1, EASY, w, &p) != MAKE_INVALID || p.seed != 2)
        return 40;
    uint8_t empty[81] = {0};
    if (grade(empty, DEFAULT_WORK, &peak) != MAKE_STALLED)
        return 41;
    empty[0] = empty[1] = 1;
    if (grade(empty, DEFAULT_WORK, &peak) != MAKE_INVALID)
        return 42;
    for (int i = 0; i < LEVELS; i++) {
        if (stock_idle(&stock, i) != MAKE_OK || stock_idle(&stock, i) != MAKE_OK ||
            stock_idle(&stock, i) != MAKE_FULL)
            return 32;
        for (int j = 0; j < 2; j++) {
            if (stock_take(&stock, i, &p) != MAKE_OK || p.seed != 2u * i + j || p.level != i)
                return 33;
            int level;
            if (grade(p.grid, DEFAULT_WORK, &level) != MAKE_OK || level != i)
                return 34;
            for (int k = 0; k < 81; k++)
                if (!p.grid[k] != !p.grid[80 - k] || (!j && p.grid[k] != expected[i][k] - '0'))
                    return 35;
        }
        if (stock_take(&stock, i, &p) != MAKE_EMPTY)
            return 36;
    }
    stock.count[EASY] = 1;
    stock.slots[EASY][0].grid[0] = 255;
    if (stock_take(&stock, EASY, &p) != MAKE_INVALID || p.seed != 9 || stock.count[EASY] != 1)
        return 45;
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
    static Game g;
    grid[1] = 0;
    if (game_init(&g, grid) != SOLVE_UNIQUE || game_edit(&g, PLACE, 3, 0) != FIXED_CELL)
        return 50;
    g.board.selected = 1;
    if (game_edit(&g, NOTE, 3, 10) != CHANGED || game_edit(&g, PLACE, 9, 20) != CHANGED || g.board.notes[1] ||
        game_edit(&g, UNDO, 0, 30) != CHANGED || g.board.notes[1] != 8 || g.elapsed != 20)
        return 51;
    const Date dates[] = {{2024, 2, 29}, {2000, 1, 1}, {1, 1, 1}, {9999, 12, 31}};
    static const char expected[4][82] = {
        "000070503000004280002300060305010008000405000200060105060001900054900000908040000",
        "209030080000680100000005020500000874000000000678000002020900000006058000010060503",
        "705002100600050087410060500060000000200506001000000040009010074340070005007600903",
        "000080090005000408970230100400820005083000970500013004001052069706000200090040000"};
    Daily daily;
    for (int k = 0; k < 4; k++) {
        for (int repeat = 0; repeat < 2; repeat++) {
            if (daily_make(dates[k], dates[k], DEFAULT_WORK.attempts, &daily) != MAKE_OK)
                return 60;
            for (int j = 0; j < 81; j++)
                if (daily.puzzle.grid[j] != expected[k][j] - '0')
                    return 61;
        }
    }
    Date date = dates[0];
    if (daily_make(date, date, 512, &daily) != MAKE_OK || daily.puzzle.level != HARD ||
        daily.puzzle.seed != 738945)
        return 62;
    if (game_init(&g, daily.puzzle.grid) != SOLVE_UNIQUE)
        return 63;
    for (int j = 0; j < 81; j++)
        if (!g.clues[j]) {
            g.board.selected = j;
            game_edit(&g, PLACE, g.answer[j], j);
        }
    Streak streak = {738944, 2};
    if (daily_finish(&daily, &g, date, &streak) != CREDITED || streak.count != 3 || streak.last != 738945)
        return 64;
    if (daily_finish(&daily, &g, date, &streak) != NO_CREDIT)
        return 65;
    daily.opened = (Date){2024, 3, 1};
    streak = (Streak){0, 0};
    if (daily_finish(&daily, &g, date, &streak) != NO_CREDIT || streak.count)
        return 66;
    OwnResult own;
    Work work = DEFAULT_WORK;
    work.nodes = 82;
    uint8_t pasted[81] = {0};
    if (own_check(pasted, work, &own) != OWN_SEARCH_LIMIT || own.level != -1)
        return 70;
    if (own_parse(hard, 81, pasted) != OWN_PARSED || pasted[0] != 5 || pasted[1])
        return 71;
    pasted[1] = 5;
    if (own_check(pasted, DEFAULT_WORK, &own) != OWN_NONE || !own.clash[0] || !own.clash[1])
        return 72;
    if (own_check(daily.puzzle.grid, DEFAULT_WORK, &own) != OWN_READY || own.level != HARD)
        return 73;
    Hint hint;
    if (game_init(&g, daily.puzzle.grid) != SOLVE_UNIQUE)
        return 80;
    for (int n = 0; n < 729 && !g.board.solved; n++) {
        if (hint_start(&g, &hint, CHAIN_BUDGET) != HINT_WHERE || !g.hint_used ||
            hint_next(&g, &hint) != HINT_WHY)
            return 81;
        HintStatus action = hint_next(&g, &hint);
        if ((action != HINT_PLACE && action != HINT_REMOVE) || hint_apply(&g, &hint, n) != HINT_APPLIED)
            return 82;
    }
    if (!g.board.solved)
        return 83;
    static Save save, loaded, scratch;
    static uint8_t bytes[SAVE_MAX];
    static Proof proofs[2];
    size_t length;
    save.game = g;
    save.level = HARD;
    save.seed = 738945;
    if (store_credit(&save, NULL, date) != CREDITED || save.stats[HARD].solved != 1 || save.stats[HARD].clean)
        return 90;
    if (store_encode(&save, bytes, sizeof(bytes), &length) != STORE_OK ||
        store_decode(bytes, length, proofs, &loaded, &scratch) != STORE_OK)
        return 91;
    if (!loaded.game.hint_used || store_credit(&loaded, NULL, date) != NO_CREDIT)
        return 92;
    bytes[length - 1] ^= 1;
    if (store_decode(bytes, length, proofs, &loaded, &scratch) != STORE_DAMAGED)
        return 93;
    int rc = techniques();
    return rc ? rc : generation();
}
