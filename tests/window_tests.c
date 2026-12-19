#include "window.h"
#include <impossible/text.h>

static View v;
static Game game;
int im_main(void) {
    if (!view_init(&v, &game))
        return 1;
    game.board.selected = 41;
    game.elapsed = 59999;
    layout(&v);
    if (!im_equal(v.place, "Row 5, column 6") || !im_equal(v.clock, "00:59") || !im_equal(v.left, "81 to go"))
        return 2;
    im_rect grid = v.grid, tools = v.tools, digits = v.digits;
    v.notes = true;
    v.message = true;
    game.elapsed++;
    layout(&v);
    if (!im_equal(v.place, "Writing notes") || !im_equal(v.clock, "01:00") || v.height != 752 ||
        memcmp(&grid, &v.grid, sizeof grid) || memcmp(&tools, &v.tools, sizeof tools) ||
        memcmp(&digits, &v.digits, sizeof digits))
        return 3;
    v.message = false;
    v.lock = 3;
    layout(&v);
    if (!im_equal(v.place, "Tap squares to place 3") || v.height != 656)
        return 4;
    v.entering = true;
    layout(&v);
    if (!im_equal(v.place, "Your own puzzle") || !im_equal(v.left, "0 numbers"))
        return 5;
    v.entering = false;
    for (int i = 0; i < 81; i++)
        game.board.grid[i] = 1;
    layout(&v);
    if (im_equal(v.place, "Solved") || !im_equal(v.left, "0 to go"))
        return 6;
    game.board.solved = 1;
    layout(&v);
    if (!im_equal(v.place, "Solved"))
        return 7;
    im_event tab = {.kind = IM_KEY_DOWN, .key = 9};
    handle(&v, &tab);
    handle(&v, &tab);
    if (v.focus != NEW_GAME)
        return 8;
    tab.mods = IM_MOD_SHIFT;
    handle(&v, &tab);
    if (v.focus != DIFFICULTY)
        return 9;
    game.board.solved = 0;
    tab.mods = 0;
    for (int k = 0; k < 4; k++) {
        for (int key = 13; key <= 32; key += 19) {
            im_event e = {.kind = IM_KEY_DOWN, .key = key};
            if (handle(&v, &e) || handle(&v, &e))
                return 10;
            e.kind = IM_KEY_UP;
            if (handle(&v, &e) != v.focus || handle(&v, &e))
                return 11;
        }
        handle(&v, &tab);
    }
    im_event e = {.kind = IM_TOUCH_DOWN, .x = 20, .y = 20, .pointer_id = 1};
    handle(&v, &e);
    e.pointer_id = 2;
    handle(&v, &e);
    e.kind = IM_TOUCH_UP;
    if (handle(&v, &e))
        return 12;
    e.pointer_id = 1;
    if (handle(&v, &e) != DIFFICULTY || handle(&v, &e))
        return 13;
    for (int level = 0; level < 7; level++) {
        v.title = level;
        layout(&v);
        if (v.nodes[0].box.right >= v.nodes[3].box.left)
            return 14;
    }
    v.title = 0;
    game.elapsed = 0;
    layout(&v);
    im_fixed edge = v.nodes[3].box.left;
    for (int n = 0; n < 60; n++) {
        game.elapsed = n * 61000;
        layout(&v);
        if (v.nodes[3].box.left != edge)
            return 15;
    }
    v.hide_timer = true;
    layout(&v);
    if (v.count != 13 || v.nodes[3].button != PAUSE)
        return 16;
    for (int device = 0; device < 3; device++) {
        for (int i = 0; i < v.count; i++) {
            Element *a = &v.nodes[i];
            if (!a->button)
                continue;
            int x = (a->box.left + a->box.right) / (2 * IM_ONE);
            im_event press = {.kind = device == 1 ? IM_TOUCH_DOWN : IM_POINTER_DOWN,
                              .pointer_kind = device,
                              .mouse_button = device == IM_POINTER_KIND_MOUSE ? IM_MOUSE_BUTTON_PRIMARY
                                                                              : IM_MOUSE_BUTTON_NONE,
                              .x = x,
                              .y = 20};
            im_event up = press;
            up.kind = device == 1 ? IM_TOUCH_UP : IM_POINTER_UP;
            if (device == IM_POINTER_KIND_MOUSE) {
                for (int button = IM_MOUSE_BUTTON_SECONDARY; button <= IM_MOUSE_BUTTON_MIDDLE; button++) {
                    im_event other = press;
                    other.mouse_button = button;
                    Command focus = v.focus;
                    if (handle(&v, &other) || v.pressed || v.focus != focus)
                        return 35;
                    other.kind = IM_POINTER_UP;
                    if (handle(&v, &other))
                        return 36;
                    handle(&v, &press);
                    if (handle(&v, &other) || v.pressed != a->button || handle(&v, &up) != a->button)
                        return 37;
                }
            }
            handle(&v, &press);
            if (v.pressed != a->button || v.keyboard)
                return 17;
            up.y = 60;
            if (handle(&v, &up) || v.pressed)
                return 18;
            up.y = 20;
            handle(&v, &press);
            if (handle(&v, &up) != a->button || handle(&v, &up))
                return 19;
            handle(&v, &press);
            handle(&v, &(im_event){.kind = device == 1 ? IM_TOUCH_CANCEL : IM_POINTER_CANCEL,
                                   .pointer_kind = device});
            if (handle(&v, &up) || v.pressed)
                return 20;
        }
    }
    for (int loss = 0; loss < 2; ++loss) {
        im_event interrupt = {.kind = loss ? IM_WINDOW_ACTIVE_CHANGED : IM_WINDOW_FOCUS_LOST};
        im_event regain = {.kind = IM_WINDOW_ACTIVE_CHANGED, .active = true};
        for (int device = 0; device < 4; ++device) {
            bool key = device == 3;
            im_event down = {.kind = key           ? IM_KEY_DOWN
                                     : device == 1 ? IM_TOUCH_DOWN
                                                   : IM_POINTER_DOWN,
                             .x = 20,
                             .y = 20,
                             .key = key ? 32 : 0,
                             .pointer_id = 8,
                             .mouse_button = device == IM_POINTER_KIND_MOUSE ? IM_MOUSE_BUTTON_PRIMARY
                                                                            : IM_MOUSE_BUTTON_NONE,
                             .pointer_kind = key ? IM_POINTER_KIND_MOUSE : device};
            im_event release = down;
            release.kind = key ? IM_KEY_UP : device == 1 ? IM_TOUCH_UP : IM_POINTER_UP;
            v.focus = DIFFICULTY;
            if (handle(&v, &down) || v.pressed != DIFFICULTY)
                return 31;
            if (handle(&v, &interrupt) || v.pressed || v.hover || v.key || v.contact)
                return 32;
            if (handle(&v, &regain) || handle(&v, &release))
                return 33;
            if (handle(&v, &down) || handle(&v, &release) != DIFFICULTY)
                return 34;
        }
    }
    v.entering = true;
    layout(&v);
    e = (im_event){.kind = IM_POINTER_DOWN, .mouse_button = IM_MOUSE_BUTTON_PRIMARY, .x = 250, .y = 20};
    handle(&v, &e);
    if (v.pressed)
        return 21;
    v.entering = false;
    handle(&v, &e);
    e.kind = IM_TOUCH_UP;
    if (handle(&v, &e) || v.pressed != PAUSE)
        return 22;
    cancel_press(&v);
    for (int i = 0; i <= 81; i++) {
        game.board.grid[i % 81] = 0;
        layout(&v);
        im_rect bar = v.nodes[v.count - 3].box, progress = v.nodes[v.count - 2].box;
        if (progress.right - progress.left != (int64_t)(bar.right - bar.left) * (i < 81 ? 80 - i : 0) / 81)
            return 23;
    }
    im_appearance system;
    im_appearance_defaults(&system);
    Style style;
    v.hide_timer = false;
    v.title = 0;
    v.keyboard = true;
    v.focus = DIFFICULTY;
    for (int dpi = 96; dpi <= 288; dpi += 48) {
        int w = 450 * dpi / 96, h = 624 * dpi / 96;
        uint32_t *pixels = im_alloc((size_t)w * h * 4);
        if (!pixels)
            return 24;
        im_surface dest = {
            .pixels = pixels, .width = w, .height = h, .stride = w, .scale = dpi * IM_ONE / 96};
        appearance(&style, &system, USE_DARK);
        if (!render(&v, &dest, &style, true, false))
            return 25;
        uint32_t dark = pixels[0];
        if (dpi == 96) {
            // The outer keyboard focus stroke crosses the left margin at x = 3.
            size_t margin = 20 * w + 3;
            uint32_t ring = pixels[margin];
            if (!render(&v, &dest, &style, false, true) || pixels[0] != style.colour[BASE] ||
                pixels[margin] != pixels[0])
                return 35;
            if (!render(&v, &dest, &style, true, false) || pixels[0] != dark || pixels[margin] != ring ||
                ring == pixels[20 * w])
                return 36;
        }
        im_icon_id icons[] = {IM_ICON_CHEVRON_DOWN_SMALL, IM_ICON_PAUSE, IM_ICON_ADD, IM_ICON_MORE};
        int n = 0;
        for (int i = 0; i < v.count; i++) {
            Element *a = &v.nodes[i];
            if (!a->icon)
                continue;
            if (n >= 4 || a->icon != icons[n++] ||
                a->box.right - a->box.left != (a->icon == IM_ICON_ADD ? 16 : 18) * IM_ONE)
                return 26;
            int ink = 0;
            for (int y = (a->box.top / IM_ONE - 32) * dpi / 96; y < (a->box.bottom / IM_ONE - 32) * dpi / 96;
                 y++)
                for (int x = a->box.left / IM_ONE * dpi / 96; x < a->box.right / IM_ONE * dpi / 96; x++)
                    ink += (pixels[y * w + x] & 255) > 128;
            if (ink < 4)
                return 27;
        }
        if (n != 4)
            return 28;
        appearance(&style, &system, USE_LIGHT);
        if (!render(&v, &dest, &style, true, false) || pixels[0] == dark)
            return 29;
        system.palette.theme = IM_CONTRAST;
        appearance(&style, &system, FOLLOW_WINDOWS);
        if (!render(&v, &dest, &style, false, false) || pixels[0] != style.colour[BASE])
            return 30;
        im_appearance_defaults(&system);
        im_free(pixels);
    }
    return 0;
}
