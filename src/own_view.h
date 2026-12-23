#pragma once
#include "own.h"
#include "window.h"
#include <impossible/clipboard.h>

/* A puzzle of one's own while it is typed. The window shows the draft in place of the saved game, which
   stays as it is until the puzzle is accepted and saved. */
typedef struct {
    Game draft;
    struct {
        char said[HINT_TEXT + 1], strong[40];
        Hint hint;
        int hint_cell, lock;
        bool result, notes;
    } kept; // what the window showed with the saved game
    /* At most OWN_MAX_TEXT + 1 bytes of the clipboard's text. A test puts its own function here. */
    im_clipboard_error (*read)(char *text, size_t *length);
} Own;

void own_open(Own *o, View *v, uint64_t now);
/* Show `saved` again. With `back` everything is as own_open found it. */
void own_close(Own *o, View *v, Game *saved, uint64_t now, bool back);
/* A square, a digit, Erase or the paste. */
void own_command(Own *o, View *v, Command c);
bool own_typed(const Own *o);
/* What Start makes of the draft. Only OWN_READY writes `out`. */
OwnStatus own_puzzle(const Own *o, Puzzle *out);
im_clipboard_error clipboard_text(char *text, size_t *length);
