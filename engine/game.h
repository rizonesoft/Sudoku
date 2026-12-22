#pragma once
#include "solve.h"

#define HISTORY 1000
typedef struct {
    uint16_t notes[81], excluded[81];
    uint8_t grid[81], colour[81], selected, solved;
} Position;

/* Caller-owned live state, not a file format. Allocate outside the stack.
   Only history slots from head through used (exclusive) are live. */
typedef struct {
    Position board, history[HISTORY];
    uint8_t clues[81], answer[81];
    unsigned head, cursor, used;
    uint64_t elapsed, last;
    uint8_t started, paused, auto_check, hint_used, truncated;
} Game;

typedef enum { PLACE, NOTE, ERASE, COLOUR, FILL, UNDO, REDO, REMOVE_NOTES } Action;
typedef enum {
    CHANGED,
    UNCHANGED,
    BAD_MOVE,
    FIXED_CELL,
    OCCUPIED,
    WRONG,
    FULL_WRONG,
    FINISHED,
    INACTIVE,
    NO_DATE /* the last number of the day while its credit has no date */
} Move;
typedef struct {
    unsigned wrong;
    int first;
} Check;

SolveStatus game_init(Game *g, const uint8_t clues[81]);
/* Recreate the base game with its persisted disclosure flag before loading moves. */
SolveStatus game_resume(Game *g, const uint8_t clues[81], unsigned hint_used);
/* Feed monotonic milliseconds. The caller selects a square before editing.
   PLACE and NOTE take 1..9, REMOVE_NOTES a bit mask and the rest zero. */
Move game_edit(Game *g, Action action, unsigned value, uint64_t now);
void game_tick(Game *g, uint64_t now);
void game_pause(Game *g, int pause, uint64_t now);
/* Something has been entered, can be redone or was shown by a hint. */
int game_begun(const Game *g);
int game_clash(const Game *g, unsigned i);
Check game_errors(const Game *g);
Check game_check(Game *g);
const char *game_message(Move result);
