#pragma once
#include "game.h"
#include "make.h"

typedef struct {
    int year, month, day;
} Date;
typedef struct {
    Date selected, opened;
    Puzzle puzzle;
} Daily;
typedef struct {
    uint32_t last, count;
} Streak;
typedef enum { CREDIT_NO_DATE = -2, CREDIT_INVALID, NO_CREDIT, CREDITED } Credit;

/* Local civil dates. Zero denotes an invalid ordinal or no credited date. */
uint32_t ordinal(Date d);
MakeStatus daily_make(Date selected, Date today, uint32_t attempts, Daily *out);
Credit daily_finish(const Daily *daily, const Game *game, Date today, Streak *streak);
/* The same for a puzzle that is already known to be the one of its day, solved by its answer. */
Credit daily_credit(const Daily *daily, Date today, Streak *streak);
uint32_t daily_count(Streak streak, Date today);
