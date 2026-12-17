/* Independent recursive oracle for the corpus maker, never linked into Sudoku.
   Place a digit in the tightest cell, undo it and try the rest. */
#include <stdint.h>

typedef struct {
    uint8_t cells[81];
    unsigned row[9], col[9], box[9], branches;
} Board;

static int search(Board *b) {
    int best = -1, least = 10;
    unsigned choices = 0;
    for (int i = 80; i >= 0; --i) {
        if (b->cells[i])
            continue;
        unsigned mask = 511 & ~(b->row[i / 9] | b->col[i % 9] | b->box[i / 27 * 3 + i % 9 / 3]);
        int n = __builtin_popcount(mask);
        if (!n)
            return 0;
        if (n < least) {
            best = i;
            choices = mask;
            least = n;
            if (n == 1)
                break;
        }
    }
    if (best < 0)
        return 1;
    if (least > 1)
        ++b->branches;
    int count = 0, r = best / 9, c = best % 9, k = r / 3 * 3 + c / 3;
    for (int d = 9; d && count < 2; --d) {
        unsigned bit = 1u << (d - 1);
        if (!(choices & bit))
            continue;
        b->cells[best] = d;
        b->row[r] |= bit;
        b->col[c] |= bit;
        b->box[k] |= bit;
        count += search(b);
        b->row[r] ^= bit;
        b->col[c] ^= bit;
        b->box[k] ^= bit;
        b->cells[best] = 0;
    }
    return count > 1 ? 2 : count;
}

int plain(const uint8_t *grid, unsigned *branches) {
    Board b = {0};
    *branches = 0;
    for (int i = 0; i < 81; ++i) {
        if (!grid[i])
            continue;
        if (grid[i] > 9)
            return 0;
        unsigned bit = 1u << (grid[i] - 1);
        int r = i / 9, c = i % 9, k = r / 3 * 3 + c / 3;
        if ((b.row[r] | b.col[c] | b.box[k]) & bit)
            return 0;
        b.row[r] |= bit;
        b.col[c] |= bit;
        b.box[k] |= bit;
        b.cells[i] = grid[i];
    }
    int count = search(&b);
    *branches = b.branches;
    return count;
}
