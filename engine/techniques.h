#pragma once
#include <stdint.h>

/* A live deduction state, never player notes. Bit d denotes digit d. */
typedef struct {
    uint8_t grid[81];
    uint16_t mask[81];
} Logic;

typedef enum {
    NAKED_SINGLE,
    HIDDEN_SINGLE,
    NAKED_PAIR,
    HIDDEN_PAIR,
    NAKED_TRIPLE,
    HIDDEN_TRIPLE,
    POINTING,
    CLAIMING,
    X_WING,
    SWORDFISH,
    XY_WING,
    XYZ_WING,
    COLOURING,
    XY_CHAIN,
    RULE_COUNT
} Rule;
typedef enum { INVALID_STATE = -2, CONTRADICTION = -1, READY, SOLVED, STALLED, DEDUCTION, LIMIT } LogicStatus;

/* Rows 0..8, columns 9..17 and boxes 18..26. For fish, unit is the first
   base line. Wings start at the pivot. For colouring, cells name one
   conjugate component. XY chains list cells in path order. action is a
   placement for singles, otherwise the bits to remove at target. */
typedef struct {
    uint8_t kind, target, unit, length, cells[81];
    uint16_t digits, action;
    uint8_t side[81]; /* Parallel to cells, 1 or 2 for colouring, zero otherwise. */
} Step;
#define CHAIN_BUDGET 8192u

LogicStatus logic_init(Logic *state, const uint8_t grid[81]);
LogicStatus logic_next(const Logic *state, Step *step, uint32_t chain_budget);
LogicStatus logic_find(const Logic *state, Rule kind, Step *step, uint32_t chain_budget);
/* Accept only a reproducible step from this exact state. */
LogicStatus logic_apply(Logic *state, const Step *step, uint32_t chain_budget);
