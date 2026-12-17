#pragma once
#include <stdint.h>

enum { EASY, MEDIUM, HARD, EXPERT, MASTER, LEVELS };
typedef enum {
    MAKE_OK,
    MAKE_INVALID,
    MAKE_EXHAUSTED,
    MAKE_STALLED,
    MAKE_FULL,
    MAKE_EMPTY,
    MAKE_DUPLICATE
} MakeStatus;
typedef struct {
    uint32_t attempts, nodes, chains, steps;
} Work;
#define DEFAULT_WORK ((Work){512, 100000, 8192, 729})
typedef struct {
    uint32_t seed;
    int level;
    uint8_t grid[81];
} Puzzle;
typedef struct {
    Puzzle slots[LEVELS][2];
    uint32_t next;
    uint8_t count[LEVELS];
} Stock;

/* Work may reduce the default limits. Nodes and chains are per search.
   Only MAKE_OK writes an output. A grade requires at least one deduction. */
int tier(unsigned rule);
MakeStatus grade(const uint8_t grid[81], Work work, int *level);
MakeStatus make(uint32_t seed, int level, Work work, Puzzle *out);
void stock_init(Stock *stock, uint32_t seed);
MakeStatus stock_idle(Stock *stock, int level);
MakeStatus stock_take(Stock *stock, int level, Puzzle *out);
