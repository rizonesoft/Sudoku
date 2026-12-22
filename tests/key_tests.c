#include "window.h"
#include <impossible/text.h>
#include <impossible/appearance.h>
static View v;
static Game game;

static bool presses(int device) {
    im_event down = {.kind = device ? IM_TOUCH_DOWN : IM_POINTER_DOWN,
                     .pointer_kind = device,
                     .pointer_id = device,
                     .mouse_button = IM_MOUSE_BUTTON_PRIMARY,
                     .x = 130,
                     .y = 582};
    im_event up = down;
    up.kind = device ? IM_TOUCH_UP : IM_POINTER_UP;
    im_event move = down;
    move.kind = device ? IM_TOUCH_MOVE : IM_POINTER_MOVE;
    move.x = 400;
    for (int i = 0; i < 6; i++) {
        v.now_ms += 1000;
        if (handle(&v, &down) || v.pressed != DIGIT_1 + 2 || next_frame(&v) != 470)
            return false;
        im_event other = up;
        other.pointer_id++;
        if (handle(&v, &other) || !v.pressed)
            return false;
        if (i == 0) {
            handle(&v, &move);
            move.x = 130;
            handle(&v, &move);
        } else {
            im_event cancel = down;
            cancel.kind = i == 1   ? (device ? IM_TOUCH_CANCEL : IM_POINTER_CANCEL)
                          : i == 2 ? IM_WINDOW_FOCUS_LOST
                          : i == 3 ? IM_DPI_CHANGED
                          : i == 4 ? IM_WINDOW_ACTIVE_CHANGED
                                   : IM_POINTER_LEAVE;
            handle(&v, &cancel);
        }
        v.now_ms += 480;
        hold_step(&v);
        if (v.pressed || v.lock || handle(&v, &up) || next_frame(&v))
            return false;
    }
    handle(&v, &(im_event){.kind = IM_WINDOW_ACTIVE_CHANGED, .active = true});
    if (!device) {
        down.is_double_click = true;
        handle(&v, &down);
        if (handle(&v, &up) != DIGIT_1 + 2 || v.lock)
            return false;
        down.is_double_click = false;
    }
    v.now_ms = UINT32_MAX - 300;
    handle(&v, &down);
    v.now_ms += 469;
    hold_step(&v);
    if (v.lock || next_frame(&v) != 1)
        return false;
    v.now_ms++;
    hold_step(&v);
    if (v.lock != 3 || next_frame(&v) || handle(&v, &up))
        return false;
    handle(&v, &(im_event){.kind = IM_KEY_DOWN, .key = 27});
    if (v.lock)
        return false;
    v.now_ms += 1000;
    handle(&v, &down);
    if (handle(&v, &up) != DIGIT_1 + 2)
        return false;
    v.now_ms += 100;
    down.is_double_click = !device;
    down.pointer_id += device;
    up.pointer_id = down.pointer_id;
    handle(&v, &down);
    if (v.lock || handle(&v, &up) || v.lock != 3)
        return false;
    layout(&v);
    if (!im_equal(v.place, "Tap squares to place 3") || !im_equal(v.keys[18].name, "lock"))
        return false;
    handle(&v, &(im_event){.kind = IM_KEY_DOWN, .key = '3', .mods = IM_MOD_SHIFT, .physical_shift = true});
    return !v.lock;
}

int key_tests(void) {
    if (!view_init(&v, &game))
        return 100;
    for (int device = 0; device <= 2; device++)
        if (!presses(device))
            return 101 + device;
    for (int n = 1; n <= 9; n++) {
        // What Windows sends for Shift and a keypad digit: End to Page up, without Shift under Num Lock.
        static const uint8_t navigation[] = {0, 35, 40, 34, 37, 12, 39, 36, 38, 33};
        for (int num = 0; num < 2; num++) {
            im_event key = {.kind = IM_KEY_DOWN,
                            .key = navigation[n],
                            .mods = num ? 0 : IM_MOD_SHIFT,
                            .keypad_digit = (uint8_t)n,
                            .physical_shift = true};
            v.lock = 0;
            handle(&v, &key);
            if (v.lock != n || v.grid_keyboard)
                return 104;
            key.key_repeat = true;
            handle(&v, &key);
            if (v.lock != n)
                return 105;
            // The separate navigation key, the keypad without Shift and other modifiers lock nothing.
            key.key_repeat = false;
            key.keypad_digit = 0;
            handle(&v, &key);
            key.keypad_digit = (uint8_t)n;
            key.physical_shift = false;
            key.mods = 0;
            handle(&v, &key);
            key.key = 0x60 + n;
            handle(&v, &key);
            key.physical_shift = true;
            key.mods = IM_MOD_SHIFT | IM_MOD_CTRL;
            handle(&v, &key);
            if (v.lock != n)
                return 105;
            v.grid_keyboard = false;
        }
    }
    game.paused = true;
    layout(&v);
    if (v.lock != 9 || key_enabled(&v, LOCK_CELL))
        return 117;
    game.paused = false;
    for (int i = 0; i < 9; i++) {
        game.board.selected = i;
        if (game_edit(&game, PLACE, 9, 100) != CHANGED)
            return 106;
        layout(&v);
        if (v.remaining[8][0] != '8' - i || key_enabled(&v, DIGIT_9) != (i < 8))
            return 107;
    }
    handle(&v, &(im_event){.kind = IM_KEY_DOWN, .key = '9', .mods = IM_MOD_SHIFT, .physical_shift = true});
    if (v.lock || key_enabled(&v, LOCK_CELL))
        return 108;
    game.board.selected = 9;
    if (game_edit(&game, PLACE, 9, 100) != CHANGED)
        return 118;
    layout(&v);
    if (!im_equal(v.remaining[8], "0 left") || key_enabled(&v, DIGIT_9) ||
        game_edit(&game, UNDO, 0, 100) != CHANGED)
        return 119;
    layout(&v);
    if (!im_equal(v.remaining[8], "0 left") || key_enabled(&v, DIGIT_9))
        return 120;
    if (game_edit(&game, UNDO, 0, 101) != CHANGED)
        return 109;
    layout(&v);
    if (v.lock || !key_enabled(&v, DIGIT_9) || !key_enabled(&v, TOOL_REDO) ||
        !im_equal(v.remaining[8], "1 left"))
        return 110;
    v.notes = true;
    v.hide_counts = true;
    layout(&v);
    if (v.key_count != 30 || v.keys[6].ink != CYAN || v.keys[6].fill != SUBTLE_SECONDARY)
        return 111;
    v.focus = TOOL_NOTES;
    handle(&v, &(im_event){.kind = IM_KEY_DOWN, .key = 32});
    handle(&v, &(im_event){.kind = IM_KEY_DOWN, .key = 9});
    if (handle(&v, &(im_event){.kind = IM_KEY_UP, .key = 32}) || v.focus != TOOL_CHECK)
        return 112;
    for (int i = 0; i < 2; i++) {
        v.focus = i ? DIGIT_9 : TOOL_NOTES;
        handle(&v, &(im_event){.kind = IM_KEY_DOWN, .key = 13});
        if (handle(&v, &(im_event){.kind = IM_KEY_UP, .key = 13}) != v.focus)
            return 113;
    }
    static uint32_t pixels[450 * 656];
    im_surface frame = {.pixels = pixels, .width = 450, .height = 656, .stride = 450, .scale = IM_ONE};
    im_appearance system;
    im_appearance_defaults(&system);
    Style style;
    appearance(&style, &system, USE_LIGHT);
    for (int row = 0; row < 2; row++) {
        v.focus = row ? DIGIT_1 : TOOL_NOTES;
        v.keyboard = false;
        if (!render(&v, &frame, &style, true, false))
            return 114;
        int at = row ? 559 * 450 + 38 : 499 * 450 + 260;
        uint32_t bare = pixels[at];
        v.keyboard = true;
        if (!render(&v, &frame, &style, true, false) || pixels[at] == bare)
            return 115;
        handle(&v, &(im_event){.kind = IM_WINDOW_FOCUS_LOST});
        if (!render(&v, &frame, &style, true, false) || pixels[at] != bare)
            return 116;
        handle(&v, &(im_event){.kind = IM_WINDOW_ACTIVE_CHANGED, .active = true});
    }
    v.keyboard = false;
    v.hide_counts = false;
    system.palette.theme = IM_CONTRAST;
    system.palette.slot[IM_SLOT_COLOR_BUTTON_TEXT] = 0xffff0000;
    system.palette.slot[IM_SLOT_COLOR_WINDOW_TEXT] = 0xff00ff00;
    system.palette.slot[IM_SLOT_COLOR_BUTTON_FACE] = 0xff000000;
    appearance(&style, &system, FOLLOW_WINDOWS);
    if (!render(&v, &frame, &style, true, false))
        return 121;
    int red[2] = {0};
    for (int y = 567; y < 610; y++)
        for (int x = 22; x < 53; x++) {
            uint32_t px = pixels[y * 450 + x];
            if ((px & 0xff0000) > 0x800000 && !(px & 0xff00))
                red[y >= 594]++;
        }
    if (!red[0] || !red[1])
        return 122;
    uint32_t before[40][32];
    for (int y = 0; y < 40; y++)
        memcpy(before[y], pixels + (566 + y) * 450 + 22, sizeof before[y]);
    v.hover = v.pressed = DIGIT_1;
    if (!render(&v, &frame, &style, true, false))
        return 123;
    for (int line = 0; line < 2; line++) {
        bool changed = false;
        for (int y = line ? 28 : 0; y < (line ? 40 : 28); y++)
            changed |= memcmp(before[y], pixels + (566 + y) * 450 + 22, sizeof before[y]) != 0;
        if (!changed)
            return 124;
    }
    view_release(&v);
    return 0;
}
