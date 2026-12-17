#include "solve.h"

typedef struct {
    uint16_t row[9], column[9], box[9];
    uint8_t grid[81];
} Board;

typedef struct {
    uint16_t remaining;
    uint8_t cell;
} Choice;

_Static_assert(sizeof(Board) + 81 * sizeof(Choice) + sizeof(SolveResult) < 2048, "solver storage");

static int box(int i) { return i / 27 * 3 + i % 9 / 3; }

static unsigned used(const Board *b, int i) { return b->row[i / 9] | b->column[i % 9] | b->box[box(i)]; }

/* A search move always adds an absent bit or removes its sole occurrence. */
static void toggle(Board *b, int i, unsigned bit) {
    b->row[i / 9] ^= bit;
    b->column[i % 9] ^= bit;
    b->box[box(i)] ^= bit;
}

static unsigned candidates(const Board *b, int *cell) {
    unsigned best = 0;
    int least = 10;
    *cell = -1;
    for (int i = 0; i < 81; ++i) {
        if (b->grid[i])
            continue;
        unsigned mask = 0x3feu & ~used(b, i);
        int n = 0;
        for (unsigned bits = mask; bits; bits &= bits - 1)
            ++n;
        if (n < least) {
            *cell = i;
            best = mask;
            least = n;
            if (!n)
                break;
        }
    }
    return best;
}

void solve(const uint8_t grid[81], uint32_t budget, SolveResult *r) {
    Board board = {0};
    Choice path[81];
    int depth = 0;
    *r = (SolveResult){0};
    for (int i = 0; i < 81; ++i)
        if (grid[i] > 9)
            return;
    if (!budget) {
        r->status = SOLVE_EXHAUSTED;
        return;
    }
    r->status = SOLVE_NONE;
    int conflict = 0;
    for (int i = 0; i < 81; ++i) {
        if (!grid[i])
            continue;
        board.grid[i] = grid[i];
        unsigned bit = 1u << grid[i];
        if (used(&board, i) & bit) {
            for (int j = 0; j < i; ++j) {
                if (grid[j] == grid[i] && (i / 9 == j / 9 || i % 9 == j % 9 || box(i) == box(j)))
                    r->clash[i] = r->clash[j] = 1;
            }
            conflict = 1;
        }
        board.row[i / 9] |= bit;
        board.column[i % 9] |= bit;
        board.box[box(i)] |= bit;
    }
    if (conflict) {
        r->nodes = 1;
        return;
    }

    while (r->nodes < budget) {
        ++r->nodes;
        int cell;
        unsigned mask = candidates(&board, &cell);
        if (mask) {
            /* Propagate a single without introducing a second branch. */
            if (!(mask & (mask - 1)))
                ++r->forced;
            path[depth++] = (Choice){(uint16_t)mask, (uint8_t)cell};
        } else {
            if (cell < 0) {
                if (++r->count == 2) {
                    r->status = SOLVE_MULTIPLE;
                    return;
                }
                for (int i = 0; i < 81; ++i)
                    r->solution[i] = board.grid[i];
            }
            /* A dead end or a completed board: unwind to a real choice. */
            while (depth) {
                Choice *last = &path[depth - 1];
                cell = last->cell;
                toggle(&board, cell, 1u << board.grid[cell]);
                board.grid[cell] = 0;
                if (last->remaining)
                    break;
                --depth;
            }
            if (!depth) {
                r->status = r->count ? SOLVE_UNIQUE : SOLVE_NONE;
                return;
            }
        }
        Choice *next = &path[depth - 1];
        unsigned digit = 1;
        while (!(next->remaining & (1u << digit)))
            ++digit;
        next->remaining &= next->remaining - 1;
        board.grid[next->cell] = (uint8_t)digit;
        toggle(&board, next->cell, 1u << digit);
    }
    r->status = SOLVE_EXHAUSTED;
}
