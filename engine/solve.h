#pragma once
#include <stdint.h>

#define SOLVE_BUDGET 100000u

typedef enum { SOLVE_INVALID, SOLVE_NONE, SOLVE_UNIQUE, SOLVE_MULTIPLE, SOLVE_EXHAUSTED } SolveStatus;

typedef struct {
    SolveStatus status;
    uint32_t nodes;
    uint32_t forced;
    uint8_t count;
    uint8_t solution[81];
    uint8_t clash[81];
} SolveResult;

/* grid and result are distinct. Cells are row-major, zero empty, 1..9 given.
   Each visited board costs one node. Only SOLVE_UNIQUE certifies uniqueness.
   On exhaustion count is a lower bound. solution holds the first answer if any.
   clash marks every given with a duplicate peer, not a deeper contradiction. */
void solve(const uint8_t grid[81], uint32_t budget, SolveResult *result);
