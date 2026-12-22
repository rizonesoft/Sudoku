#pragma once
#include "game.h"
#include "techniques.h"

#define HINT_TEXT 2048
typedef enum {
    HINT_INVALID,
    HINT_WHERE,
    HINT_WHY,
    HINT_PLACE,
    HINT_REMOVE,
    HINT_APPLIED,
    HINT_WRONG,
    HINT_PAUSED,
    HINT_SOLVED,
    HINT_CONTRADICTION,
    HINT_STALLED,
    HINT_LIMIT,
    HINT_STALE,
    HINT_REFUSED, /* the last number, whose credit cannot be kept */
    HINT_NO_DATE  /* the last number of the day while its credit has no date */
} HintStatus;
typedef struct {
    HintStatus stage;
    int target;
    char text[HINT_TEXT];
    /* Binding for revalidation, never an answer key. */
    Position source;
    uint8_t clues[81];
    uint32_t budget;
} Hint;

const char *hint_button(HintStatus stage);
HintStatus hint_start(Game *game, Hint *hint, uint32_t chain_budget);
HintStatus hint_next(const Game *game, Hint *hint);
HintStatus hint_apply(Game *game, Hint *hint, uint64_t now);
/* Describe a verified witness, including steps outside the current game. */
int hint_reason(const Logic *logic, const Step *step, char text[HINT_TEXT]);
