/* Every key that plays, and the square chosen by pointer, touch and arrows. */
#include "window.h"

static View v;
static Game game;

static Command down(int key, uint32_t mods, bool repeat) {
    return handle(&v, &(im_event){.kind = IM_KEY_DOWN,
                                  .key = key,
                                  .mods = mods,
                                  .key_repeat = repeat,
                                  .physical_shift = mods & IM_MOD_SHIFT});
}

static bool arrows(void) {
    static const struct {
        int from, key, to;
    } steps[] = {{0, 37, 8},   {8, 39, 0},   {0, 38, 72},  {72, 40, 0},  {40, 37, 39},
                 {40, 39, 41}, {40, 38, 31}, {40, 40, 49}, {80, 39, 72}, {80, 40, 8}};
    for (int repeat = 0; repeat < 2; repeat++)
        for (unsigned i = 0; i < sizeof steps / sizeof steps[0]; i++) {
            game.board.selected = steps[i].from;
            v.focus = TOOL_HINT;
            v.grid_keyboard = false;
            if (down(steps[i].key, 0, repeat) != CELL || v.target != steps[i].to || v.focus ||
                !v.grid_keyboard || !v.keyboard)
                return false;
        }
    return true;
}

static bool keys(void) {
    enum { S = IM_MOD_SHIFT, C = IM_MOD_CTRL, A = IM_MOD_ALT };
    static const struct {
        int key;
        uint32_t mods;
        Command first, repeat;
    } table[] = {{'N', 0, TOOL_NOTES, NONE},
                 {'N', S, TOOL_NOTES, NONE},
                 {'H', 0, TOOL_HINT, NONE},
                 {'P', 0, PAUSE, NONE},
                 {'P', S, PAUSE, NONE},
                 {'C', 0, COLOUR_CELL, NONE},
                 {'0', 0, TOOL_ERASE, NONE},
                 {0x60, 0, TOOL_ERASE, NONE},
                 {8, 0, TOOL_ERASE, NONE},
                 {46, 0, TOOL_ERASE, NONE},
                 {'Z', C, TOOL_UNDO, TOOL_UNDO},
                 {'Y', C, TOOL_REDO, TOOL_REDO},
                 {'Z', C | S, TOOL_REDO, TOOL_REDO},
                 {'Z', 0, NONE, NONE},
                 {'Y', 0, NONE, NONE},
                 {'5', C, NONE, NONE},
                 {'N', C, NONE, NONE},
                 {'P', C, NONE, NONE},
                 {'C', C, NONE, NONE},
                 {'N', A, NONE, NONE},
                 {'Z', C | A, NONE, NONE},
                 {39, C, NONE, NONE},
                 {39, A, NONE, NONE},
                 {'X', 0, NONE, NONE},
                 {0x6A, 0, NONE, NONE},
                 {27, 0, NONE, NONE}};
    for (unsigned i = 0; i < sizeof table / sizeof table[0]; i++)
        if (down(table[i].key, table[i].mods, false) != table[i].first ||
            down(table[i].key, table[i].mods, true) != table[i].repeat)
            return false;
    for (int n = 1; n <= 9; n++) {
        Command digit = DIGIT_1 + n - 1;
        if (down('0' + n, 0, false) != digit || down(0x60 + n, 0, false) != digit || down('0' + n, 0, true) ||
            down(0x60 + n, 0, true))
            return false;
    }
    return true;
}

static bool squares(im_pointer_kind device) {
    bool touch = device != IM_POINTER_KIND_MOUSE; // Windows gives a pen as a contact too
    im_rect a = grid_focus(&v, 20), b = grid_focus(&v, 21);
    im_event e = {.kind = touch ? IM_TOUCH_DOWN : IM_POINTER_DOWN,
                  .pointer_kind = device,
                  .pointer_id = 3,
                  .mouse_button = device ? 0 : IM_MOUSE_BUTTON_PRIMARY,
                  .x = (a.left + a.right) / 2,
                  .y = (a.top + a.bottom) / 2};
    im_event up = e;
    up.kind = touch ? IM_TOUCH_UP : IM_POINTER_UP;
    v.target = -1;
    // Chosen on release, on the square it was pressed on.
    if (handle(&v, &e) || handle(&v, &up) != CELL || v.target != 20 || v.keyboard || v.focus)
        return false;
    up.x = (b.left + b.right) / 2;
    if (handle(&v, &e) || handle(&v, &up) || v.pressed)
        return false;
    // No key acts while a square is held.
    if (handle(&v, &e) || down(39, 0, false) || down('5', 0, false) || down('P', 0, false))
        return false;
    // Escape lets go of the press and leaves the lock for the next one.
    v.lock = 3;
    if (down(27, 0, false) || v.pressed || v.lock != 3 || down(27, 0, true) || v.lock != 3 ||
        handle(&v, &up) || down(27, 0, false) || v.lock)
        return false;
    // While it is still held it ends no press that began after it.
    if (handle(&v, &e) || down(27, 0, true) || v.pressed != CELL)
        return false;
    // Another contact neither moves nor ends it, and every way to lose the press drops it for good.
    im_event other = e, home = e;
    other.pointer_id = 4;
    other.kind = up.kind;
    if (handle(&v, &other) || v.pressed != CELL)
        return false;
    home.kind = up.kind;
    im_event moved = up;
    moved.kind = touch ? IM_TOUCH_MOVE : IM_POINTER_MOVE;
    im_event cancel = e;
    cancel.kind = touch ? IM_TOUCH_CANCEL : IM_POINTER_CANCEL;
    im_event leave = e;
    leave.kind = IM_POINTER_LEAVE;
    im_event lost[] = {moved,
                       cancel,
                       {.kind = IM_WINDOW_FOCUS_LOST},
                       {.kind = IM_WINDOW_ACTIVE_CHANGED},
                       {.kind = IM_DPI_CHANGED},
                       {.kind = IM_WINDOW_MINIMIZED_CHANGED},
                       {.kind = IM_SESSION_LOCK_CHANGED},
                       leave};
    for (unsigned i = 0; i < sizeof lost / sizeof lost[0] - touch; i++) {
        if (!v.pressed)
            handle(&v, &e);
        if (v.pressed != CELL || handle(&v, &lost[i]) || v.pressed || handle(&v, &home))
            return false;
    }
    handle(&v, &(im_event){.kind = IM_WINDOW_ACTIVE_CHANGED, .active = true});
    return !v.pressed;
}

/* A button that has the focus is pressed by Enter and Space alone or with Shift, and not with Ctrl. */
static bool focused(void) {
    static const int press[] = {13, 32};
    for (unsigned i = 0; i < 2; i++)
        for (uint32_t mods = 0; mods < 3; mods++) {
            v.focus = DIGIT_1;
            uint32_t held = mods == 1 ? IM_MOD_SHIFT : mods == 2 ? IM_MOD_CTRL : 0;
            down(press[i], held, false);
            if ((v.pressed == DIGIT_1) != (mods < 2) ||
                handle(&v, &(im_event){.kind = IM_KEY_UP, .key = press[i], .mods = held}) !=
                    (mods < 2 ? DIGIT_1 : NONE))
                return false;
        }
    return true;
}
/* Ctrl with any key but Z and Y is for Windows: neither the square, the focus, the lock nor a press changes.
 */
static bool reserved(void) {
    for (int held = 0; held < 2; held++)
        for (int key = 1; key < 256; key++)
            for (int more = 0; more < 4; more++) {
                if (key == 'Y' || key == 'Z')
                    continue;
                v.focus = DIGIT_1 + 1;
                v.lock = 3;
                v.pressed = held ? CELL : NONE;
                v.target = 7;
                v.grid_keyboard = false;
                uint32_t mods = IM_MOD_CTRL | (more & 1 ? IM_MOD_SHIFT : 0);
                if (down(key, mods, more & 2) || v.focus != DIGIT_1 + 1 || v.lock != 3 || v.key ||
                    v.pressed != (held ? CELL : NONE) || v.target != 7 || v.grid_keyboard)
                    return false;
            }
    v.pressed = NONE;
    v.focus = NONE;
    v.lock = 0;
    return true;
}
/* In a pause Tab stays on the one button that goes on, and no other takes a press. */
static bool stands(void) {
    for (int n = 0; n < 20; n++)
        if (down(9, n % 2 ? IM_MOD_SHIFT : 0, false) || v.focus != RESUME)
            return false;
    static const Command dead[] = {DIFFICULTY, NEW_GAME, MORE};
    for (unsigned i = 0; i < sizeof dead / sizeof dead[0]; i++) {
        v.focus = dead[i];
        if (down(13, 0, false) || v.pressed)
            return false;
        for (int n = 0; n < v.count; n++) {
            im_rect r = v.nodes[n].box;
            im_event e = {.kind = IM_POINTER_DOWN,
                          .mouse_button = IM_MOUSE_BUTTON_PRIMARY,
                          .x = (r.left + r.right) / 2 / IM_ONE,
                          .y = (r.top + r.bottom) / 2 / IM_ONE};
            if (v.nodes[n].button == dead[i] && (handle(&v, &e) || v.pressed))
                return false;
        }
    }
    return true;
}

int play_tests(void) {
    if (!view_init(&v, &game))
        return 130;
    game.board.selected = 40;
    game.board.notes[40] = 2; // something to erase, undo and redo
    game.cursor = 1;
    game.used = 2;
    if (!keys())
        return 131;
    if (!arrows())
        return 132;
    for (int device = 0; device <= 2; device++)
        if (!squares((im_pointer_kind)device))
            return 133;
    if (!focused())
        return 137;
    if (!reserved())
        return 139;
    // In pause only P and Escape do anything, and Escape does nothing to a running game.
    game.paused = true;
    static const int silent[] = {37, 39, '5', '0', 'N', 'H', 'C', 8};
    for (unsigned i = 0; i < sizeof silent / sizeof silent[0]; i++)
        if (down(silent[i], 0, false))
            return 134;
    v.lock = 3;
    if (down('Z', IM_MOD_CTRL, false) || down('P', 0, false) != RESUME || down(27, 0, false) != RESUME ||
        down('P', IM_MOD_SHIFT, false) != RESUME ||
        down(27, 0, true) || v.lock != 3)
        return 135;
    // The Escape that ended the pause is still held.
    game.paused = false;
    if (down(27, 0, true) || v.lock != 3)
        return 140;
    game.paused = true;
    v.lock = 0;
    if (!stands())
        return 138;
    game.paused = false;
    game.board.solved = true;
    if (down('P', 0, false) || down('5', 0, false) || down('H', 0, false) || down('N', 0, false) ||
        down('C', 0, false) != COLOUR_CELL || down(39, 0, false) != CELL)
        return 136;
    game.board.solved = false;
    view_release(&v);
    return 0;
}
