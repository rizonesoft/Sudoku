#include "game_internal.h"

SolveStatus game_init(Game *g, const uint8_t clues[81]) { return game_resume(g, clues, 0); }

SolveStatus game_resume(Game *g, const uint8_t clues[81], unsigned hint_used) {
    if (!g || !clues || hint_used > 1)
        return SOLVE_INVALID;
    SolveResult r;
    solve(clues, SOLVE_BUDGET, &r);
    if (r.status != SOLVE_UNIQUE)
        return r.status;
    g->board.solved = 1;
    for (int i = 0; i < 81; i++) {
        g->board.grid[i] = g->clues[i] = clues[i];
        g->answer[i] = r.solution[i];
        g->board.excluded[i] = g->board.notes[i] = g->board.colour[i] = 0;
        if (!clues[i])
            g->board.solved = 0;
    }
    g->hint_used = hint_used;
    g->board.selected = 0;
    g->truncated = 0;
    g->head = g->cursor = g->used = 0;
    g->elapsed = g->last = 0;
    g->paused = g->started = g->auto_check = 0;
    return r.status;
}

void game_tick(Game *g, uint64_t now) {
    if (!g || now <= g->last)
        return;
    uint64_t delta = now - g->last;
    if (g->started && !g->paused && !g->board.solved)
        g->elapsed = delta > UINT64_MAX - g->elapsed ? UINT64_MAX : g->elapsed + delta;
    g->last = now;
}

void game_pause(Game *g, int pause, uint64_t now) {
    if (!g || g->board.solved)
        return;
    game_tick(g, now);
    g->paused = !!pause;
}

static int peer(int i, int j) {
    return i != j && (i / 9 == j / 9 || i % 9 == j % 9 || (i / 27 == j / 27 && i % 9 / 3 == j % 9 / 3));
}

int game_clash(const Game *g, unsigned i) {
    if (!g || i >= 81 || g->clues[i] || !g->board.grid[i])
        return 0;
    for (int j = 0; j < 81; j++)
        if (peer(i, j) && g->board.grid[i] == g->board.grid[j])
            return 1;
    return 0;
}

Check game_errors(const Game *g) {
    Check result = {0, -1};
    if (!g || g->paused)
        return result;
    for (int i = 0; i < 81; i++) {
        if (g->board.grid[i] && g->board.grid[i] != g->answer[i]) {
            if (!result.wrong)
                result.first = i;
            result.wrong++;
        }
    }
    return result;
}

Check game_check(Game *g) {
    Check result = game_errors(g);
    if (result.wrong)
        g->board.selected = result.first;
    return result;
}

const char *game_message(Move result) {
    if (result == FIXED_CELL)
        return "That number is part of the puzzle.";
    if (result == OCCUPIED)
        return "Erase the number before adding notes.";
    if (result == WRONG)
        return "That number does not fit here.";
    return 0;
}

static Position *destination(Game *g, int redo) {
    if (redo ? g->cursor == g->used : !g->cursor)
        return 0;
    unsigned n = redo ? g->cursor : g->cursor - 1;
    return &g->history[(g->head + n) % HISTORY];
}

int game_can_finish_edit(Game *g, unsigned cell, Action action) {
    if (action == UNDO || action == REDO) {
        Position *slot = destination(g, action == REDO);
        return slot && slot->solved;
    }
    if (action != PLACE || cell >= 81 || g->clues[cell])
        return 0;
    for (unsigned i = 0; i < 81; i++)
        if (i != cell && !g->board.grid[i])
            return 0;
    return 1;
}

/* Exchange snapshots so selection changes between edits survive the round trip. */
static Move travel(Game *g, int redo, uint64_t now) {
    Position *slot = destination(g, redo);
    if (!slot)
        return UNCHANGED;
    game_tick(g, now);
    g->started = 1;
    Position old = g->board;
    g->board = *slot;
    *slot = old;
    g->cursor = redo ? g->cursor + 1 : g->cursor - 1;
    return g->board.solved ? FINISHED : CHANGED;
}

static Move fill(Position *p) {
    int changed = 0;
    for (int i = 0; i < 81; i++) {
        unsigned mask = p->grid[i] ? 0 : 1022;
        for (int j = 0; j < 81; j++)
            if (peer(i, j) && p->grid[j] <= 9)
                mask &= ~(1u << p->grid[j]);
        if (mask != p->notes[i])
            changed = 1;
        p->notes[i] = mask;
    }
    return changed ? CHANGED : UNCHANGED;
}

static Move apply(const Game *g, Position *p, Action a, unsigned d) {
    int i = p->selected;
    if (a == FILL)
        return fill(p);
    if (a == COLOUR) {
        p->colour[i] = (p->colour[i] + 1) % 4;
        return CHANGED;
    }
    if (g->clues[i])
        return FIXED_CELL;
    if (a == NOTE || a == REMOVE_NOTES) {
        if (p->grid[i])
            return OCCUPIED;
        if (a == NOTE)
            p->notes[i] ^= 1u << d;
        else {
            if (!(p->notes[i] & d))
                return UNCHANGED;
            p->notes[i] &= ~d;
        }
        return CHANGED;
    }
    if (p->grid[i] == d && !p->notes[i])
        return UNCHANGED;
    /* Removing a premise invalidates earlier deductions. Adding a correct
       digit can only narrow the candidate sets. */
    if (p->grid[i] && p->grid[i] == g->answer[i])
        for (int j = 0; j < 81; j++)
            p->excluded[j] = 0;
    p->grid[i] = d;
    p->notes[i] = 0;
    if (d)
        for (int j = 0; j < 81; j++)
            if (peer(i, j))
                p->notes[j] &= ~(1u << d);
    return CHANGED;
}

Move game_edit(Game *g, Action action, unsigned value, uint64_t now) {
    return game_edit_at(g, g ? g->board.selected : 81, action, value, now);
}

Move game_edit_at(Game *g, unsigned target, Action action, unsigned value, uint64_t now) {
    if (!g || target >= 81 || g->board.selected >= 81 || g->head >= HISTORY || g->cursor > g->used ||
        g->used > HISTORY || (unsigned)action > REMOVE_NOTES)
        return BAD_MOVE;
    if (action == NOTE || action == PLACE) {
        if (value < 1 || value > 9)
            return BAD_MOVE;
    } else if (action == REMOVE_NOTES) {
        if (!value || (value & ~1022u))
            return BAD_MOVE;
    } else if (value)
        return BAD_MOVE;
    if (g->paused)
        return INACTIVE;
    if (action == UNDO || action == REDO)
        return travel(g, action == REDO, now);
    if (g->board.solved && action != COLOUR)
        return INACTIVE;
    Position next = g->board;
    next.selected = target;
    Move result = apply(g, &next, action, value);
    if (result != CHANGED)
        return result;
    game_commit(g, next, now);
    if (action != PLACE)
        return CHANGED;
    for (int i = 0; i < 81; i++)
        if (!next.grid[i])
            return g->auto_check && value != g->answer[next.selected] ? WRONG : CHANGED;
    if (game_check(g).wrong)
        return FULL_WRONG;
    g->board.solved = 1;
    return FINISHED;
}

void game_commit(Game *g, Position next, uint64_t now) {
    game_tick(g, now);
    g->started = 1;
    if (g->cursor == HISTORY) {
        g->truncated = 1;
        g->head = (g->head + 1) % HISTORY;
        --g->cursor;
    }
    g->history[(g->head + g->cursor) % HISTORY] = g->board;
    g->used = ++g->cursor;
    g->board = next;
}

int game_transition(const Game *g, const Position *a, const Position *b) {
    int digit = -1, colour = -1, note = -1, count = 0;
    for (int i = 0; i < 81; i++) {
        if (a->grid[i] != b->grid[i])
            digit = i;
        if (a->colour[i] != b->colour[i])
            colour = i;
        if (a->notes[i] != b->notes[i]) {
            note = i;
            count++;
        }
    }
    Position next = *a;
    Action action;
    unsigned value = 0;
    if (colour >= 0) {
        action = COLOUR;
        next.selected = colour;
    } else if (a->solved)
        return 0;
    else if (digit >= 0) {
        value = b->grid[digit];
        action = value ? PLACE : ERASE;
        next.selected = digit;
    } else if (count == 1 && !(b->notes[note] & ~a->notes[note])) {
        action = REMOVE_NOTES;
        value = a->notes[note] ^ b->notes[note];
        next.selected = note;
    } else if (count == 1 && !(a->notes[note] & ~b->notes[note]) &&
               !((a->notes[note] ^ b->notes[note]) & ((a->notes[note] ^ b->notes[note]) - 1))) {
        action = NOTE;
        for (value = 1; value < 9; value++)
            if ((1u << value) == (unsigned)(a->notes[note] ^ b->notes[note]))
                break;
        next.selected = note;
    } else
        action = FILL;
    if (apply(g, &next, action, value) != CHANGED)
        return 0;
    for (int i = 0; i < 81; i++)
        if (next.grid[i] != b->grid[i] || next.colour[i] != b->colour[i] || next.notes[i] != b->notes[i] ||
            next.excluded[i] != b->excluded[i])
            return 0;
    return 1;
}

int game_begun(const Game *g) {
    const Position *p = &g->board;
    if (g->used || g->hint_used || p->solved)
        return 1;
    for (int i = 0; i < 81; i++)
        if (p->notes[i] || p->colour[i] || p->excluded[i] || p->grid[i] != g->clues[i])
            return 1;
    return 0;
}
