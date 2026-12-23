/* What the keyboard means for the puzzle itself: the square chosen, the entries and the tools. */
#include "window.h"

/* The square one step from `i`. The edges lead round to the other side. */
static int neighbour(int i, int key) {
    int row = i / 9, col = i % 9;
    if (key == 37 || key == 39)
        col = (col + (key == 39 ? 1 : 8)) % 9;
    else
        row = (row + (key == 40 ? 1 : 8)) % 9;
    return row * 9 + col;
}

static Command meaning(const im_event *e) {
    bool shift = e->mods & IM_MOD_SHIFT;
    if (e->mods & IM_MOD_ALT)
        return NONE;
    if (e->mods & IM_MOD_CTRL)
        return e->key == 'Z'                     ? (shift ? TOOL_REDO : TOOL_UNDO)
               : e->key == 'Y'                   ? TOOL_REDO
               : e->key == 'V' && !e->key_repeat ? OWN_PASTE
                                                 : NONE;
    if (e->key >= 37 && e->key <= 40)
        return CELL;
    if (e->key_repeat)
        return NONE;
    // The number row, and the keypad while Num Lock is on.
    int digit = e->key >= 0x60 && e->key <= 0x69 ? e->key - 0x60 : e->key - '0';
    if (digit >= 1 && digit <= 9)
        return DIGIT_1 + digit - 1;
    if (!digit || e->key == 8 || e->key == 46) // Backspace and Delete
        return TOOL_ERASE;
    return e->key == 'N' ? TOOL_NOTES : e->key == 'H' ? TOOL_HINT : e->key == 'C' ? COLOUR_CELL : NONE;
}

Command play_key(View *v, const im_event *e) {
    if (v->pressed)
        return NONE;
    if (!(e->mods & ~(uint32_t)IM_MOD_SHIFT) && !e->key_repeat && e->key == 'P')
        return v->game->board.solved || v->entering ? NONE : PAUSE;
    Command c = meaning(e);
    if (c == NONE || !key_enabled(v, c))
        return NONE;
    if (c == CELL) {
        v->target = neighbour(v->game->board.selected, e->key);
        v->grid_keyboard = v->keyboard = true;
        v->focus = NONE;
    }
    return c;
}
