#include "own_view.h"
#include <impossible/text.h>

void own_open(Own *o, View *v, uint64_t now) {
    Game *g = &o->draft; // the clock of the saved game stands: it runs only once the question was asked
    memcpy(o->kept.said, v->said, sizeof v->said);
    memcpy(o->kept.strong, v->strong, sizeof v->strong);
    o->kept.hint = v->hint;
    o->kept.hint_cell = v->hint_cell;
    o->kept.lock = v->lock;
    o->kept.result = v->result;
    o->kept.notes = v->notes;
    g->board = (Position){0};
    memset(g->clues, 0, sizeof g->clues);
    memset(g->answer, 0, sizeof g->answer);
    g->head = g->cursor = g->used = 0;
    g->elapsed = 0;
    g->last = now;
    g->started = g->paused = g->auto_check = g->hint_used = g->truncated = 0;
    cancel_press(v);
    v->game = g;
    v->entering = true;
    v->notes = false;
    v->focus = NONE;
    message_clear(v);
    message_say(v, own_message(OWN_PARSED));
}
void own_close(Own *o, View *v, Game *saved, uint64_t now, bool back) {
    cancel_press(v);
    v->game = saved;
    v->entering = false;
    v->focus = NONE;
    message_clear(v);
    if (!back)
        return;
    memcpy(v->said, o->kept.said, sizeof v->said);
    memcpy(v->strong, o->kept.strong, sizeof v->strong);
    v->hint = o->kept.hint;
    v->hint_cell = o->kept.hint_cell;
    v->lock = o->kept.lock;
    v->result = o->kept.result;
    v->notes = o->kept.notes;
    saved->last = now; // the time of the entry counts for neither
}

static void show(Game *g, const uint8_t cells[81]) {
    memcpy(g->clues, cells, sizeof g->clues);
    memcpy(g->board.grid, cells, sizeof g->board.grid);
    int first = 0;
    while (first < 80 && cells[first])
        first++;
    g->board.selected = first;
}
static const char *paste(Own *o) {
    static char text[OWN_MAX_TEXT + 1]; // one more than the engine takes, so that it can refuse it
    size_t length = 0;
    uint8_t cells[81];
    OwnStatus status;
    switch (o->read(text, &length)) {
    case IM_CLIPBOARD_OK:
        status = own_parse(text, length, cells);
        break;
    case IM_CLIPBOARD_ERR_TOO_LARGE:
        status = OWN_OVERSIZE;
        break;
    case IM_CLIPBOARD_ERR_MALFORMED:
        status = OWN_CHARACTER;
        break;
    case IM_CLIPBOARD_ERR_NO_DATA:
        return "There is no text to paste.";
    default:
        return "The clipboard could not be read. Try again.";
    }
    if (status == OWN_PARSED)
        show(&o->draft, cells);
    return own_message(status);
}
void own_command(Own *o, View *v, Command c) {
    Game *g = &o->draft;
    int i = g->board.selected;
    if (c == CELL) {
        g->board.selected = v->target;
        return;
    }
    if (c == OWN_PASTE) {
        message_say(v, paste(o));
        return;
    }
    if (c != TOOL_ERASE && (c < DIGIT_1 || c > DIGIT_9))
        return;
    g->clues[i] = g->board.grid[i] = c == TOOL_ERASE ? 0 : c - DIGIT_1 + 1;
    if (!im_equal(v->said, own_message(OWN_PARSED))) // words that still stand there are not said again
        message_say(v, own_message(OWN_PARSED));
}

bool own_typed(const Own *o) {
    for (int i = 0; i < 81; i++)
        if (o->draft.clues[i])
            return true;
    return false;
}
OwnStatus own_puzzle(const Own *o, Puzzle *out) {
    OwnResult found;
    OwnStatus status = own_check(o->draft.clues, DEFAULT_WORK, &found);
    if (status == OWN_READY) {
        *out = (Puzzle){.level = found.level};
        memcpy(out->grid, o->draft.clues, sizeof out->grid);
    }
    return status;
}

im_clipboard_error clipboard_text(char *text, size_t *length) {
    char *all = NULL;
    size_t n = 0;
    if (!im_clipboard_get_text(NULL, &all, &n))
        return im_clipboard_last_error();
    memcpy(text, all, n < OWN_MAX_TEXT + 1 ? n : OWN_MAX_TEXT + 1);
    *length = n;
    im_clipboard_free(all);
    return IM_CLIPBOARD_OK;
}
