#pragma once
#include "game.h"

/* Commit a validated edit, including an elimination with no visible note. */
void game_commit(Game *game, Position next, uint64_t now);
Move game_edit_at(Game *game, unsigned target, Action action, unsigned value, uint64_t now);
