#include "window.h"
#include <impossible/text.h>

static View v;
static Game game;
static int hover_tests(im_surface *dest, Style *style) {
    const char *labels[] = {NULL, "Difficulty", "Pause (P)", NULL, "More"};
    v.now_ms = UINT32_MAX - 500;
    game.started = true;
    game.elapsed = 999;
    if (next_frame(&v) != 1)
        return 40;
    game.started = false; // no clock to wait for
    for (int i = 0; i < v.count; i++) {
        Element *a = &v.nodes[i];
        if (!a->button)
            continue;
        im_event move = {.kind = a->button == MORE ? IM_TOUCH_MOVE : IM_POINTER_MOVE,
                         .pointer_kind = a->button == MORE ? IM_POINTER_KIND_PEN : IM_POINTER_KIND_MOUSE,
                         .x = (a->box.left + a->box.right) / (2 * IM_ONE),
                         .y = 52};
        v.now_ms += 600;
        handle(&v, &move);
        if (a->button == NEW_GAME) {
            if (v.tip.is_open || next_frame(&v))
                return 41;
            continue;
        }
        if (next_frame(&v) != 1000 || !im_equal(v.tip.text, labels[a->button]))
            return 42;
        v.now_ms += 999;
        if (!render(&v, dest, style, true, false) || v.tip.is_open || next_frame(&v) != 1)
            return 43;
        v.now_ms++;
        if (!render(&v, dest, style, true, false) || !v.tip.is_open || next_frame(&v) != 16)
            return 44;
        // Without Windows' animations it stands in the next frame as it does at the end.
        static uint32_t stands[450 * 900];
        size_t bytes = (size_t)dest->stride * dest->height * 4;
        im_tooltip_set_reduced_motion(&v.tip, true);
        if (bytes > sizeof stands || !render(&v, dest, style, true, false) || next_frame(&v))
            return 51;
        memcpy(stands, dest->pixels, bytes);
        im_tooltip_set_reduced_motion(&v.tip, false);
        if (!render(&v, dest, style, true, false) || !memcmp(stands, dest->pixels, bytes))
            return 52;
        im_rect b = v.tip.placed_rect;
        int x = (b.left + b.right) / (2 * IM_ONE), y = (b.top + b.bottom) / (2 * IM_ONE);
        if (x < 0 || x >= dest->width || y < 70 || y >= dest->height)
            return 45;
        uint32_t before = dest->pixels[y * dest->stride + x];
        v.now_ms += 300;
        if (!render(&v, dest, style, true, false) || next_frame(&v) ||
            dest->pixels[y * dest->stride + x] == before || memcmp(stands, dest->pixels, bytes))
            return 46;
        handle(&v, &(im_event){.kind = IM_POINTER_MOVE, .x = x, .y = y});
        if (!v.tip.is_open)
            return 47;
        handle(&v, &(im_event){.kind = IM_KEY_DOWN, .key = 27});
        if (v.tip.is_open)
            return 48;
        handle(&v, &move);
        if (!v.tip.is_open)
            return 49;
        handle(&v, &(im_event){.kind = a->button == MORE ? IM_WINDOW_FOCUS_LOST : IM_POINTER_LEAVE});
        if (v.tip.is_open || next_frame(&v))
            return 50;
    }
    game.started = game.paused = false;
    return 0;
}

/* The brightest channel difference from the pixel left of the bar's icon. */
static int strongest(const im_surface *s, int left, int top, int right, int bottom) {
    int most = 0;
    uint32_t ground = s->pixels[top * s->stride + left - 2];
    for (int y = top; y < bottom; y++)
        for (int x = left; x < right; x++)
            for (int shift = 0; shift <= 16; shift += 8) {
                int d = (int)(s->pixels[y * s->stride + x] >> shift & 255) - (int)(ground >> shift & 255);
                d = d < 0 ? -d : d;
                most = d > most ? d : most;
            }
    return most;
}
/* How far a brush stands out from the opaque ground under the title. */
static int distance(const im_surface *s, const Style *style, enum im_brush_id id) {
    uint32_t over = im_brush_over(&style->palette, id, 0, IM_ONE, IM_ONE), ground = s->pixels[0];
    int most = 0;
    for (int shift = 0; shift <= 16; shift += 8) {
        int under = ground >> shift & 255;
        int d = ((int)(over >> shift & 255) - under) * (int)(over >> 24) / 255;
        d = d < 0 ? -d : d;
        most = d > most ? d : most;
    }
    return most;
}
/* Points inside and just outside every part of the bar, and the ink of its icon and name. */
static bool caption(im_surface *s, const Style *style, int dpi) {
#define AT(n) (((n) * dpi + 95) / 96) // the first pixel at or after a DIP
    im_rect name = v.caption.layout.parts[IM_TITLE_TEXT];
    if (name.left != 48 * IM_ONE || name.top != 8 * IM_ONE || name.bottom != 24 * IM_ONE)
        return false;
    int width = 450 * dpi / 96, buttons = 312;
    const struct {
        int x, y;
        im_title_part part;
    } points[] = {{AT(16), AT(8), IM_TITLE_ICON},      {AT(32) - 1, AT(24) - 1, IM_TITLE_ICON},
                  {AT(16) - 1, AT(16), IM_TITLE_DRAG}, {AT(32), AT(16), IM_TITLE_DRAG},
                  {AT(20), AT(8) - 1, IM_TITLE_DRAG},  {AT(20), AT(24), IM_TITLE_DRAG},
                  {AT(60), AT(16), IM_TITLE_DRAG},     {AT(200), AT(32) - 1, IM_TITLE_DRAG},
                  {AT(200), AT(32), IM_TITLE_OUTSIDE}, {AT(buttons) - 1, 0, IM_TITLE_DRAG},
                  {AT(buttons), 0, IM_TITLE_NATIVE},   {width - 1, AT(32) - 1, IM_TITLE_NATIVE},
                  {width, 0, IM_TITLE_OUTSIDE},        {-1, AT(16), IM_TITLE_OUTSIDE},
                  {AT(200), -1, IM_TITLE_OUTSIDE}};
    for (unsigned i = 0; i < sizeof points / sizeof points[0]; i++)
        if (title_hit(&v, points[i].x, points[i].y, dpi) != points[i].part)
            return false;
    static const enum im_brush_id brush[] = {IM_BRUSH_TitleBarForegroundBrush,
                                             IM_BRUSH_TitleBarDeactivatedForegroundBrush};
    int ink[2][2], full[2];
    for (int inactive = 0; inactive < 2; inactive++) {
        if (!render(&v, s, style, !inactive, false))
            return false;
        ink[inactive][0] = strongest(s, AT(16), AT(8), AT(32), AT(24));
        ink[inactive][1] = strongest(s, AT(48), AT(8), AT(88), AT(24));
        // The name is there in the colour the contract gives this state.
        full[inactive] = distance(s, style, brush[inactive]);
        if (ink[inactive][1] < full[inactive] * 3 / 4 || ink[inactive][1] > full[inactive] + 2)
            return false;
        // Nothing is drawn between the parts or under the buttons of Windows.
        if (strongest(s, AT(33), AT(1), AT(47), AT(31)) > 3 ||
            strongest(s, AT(90), AT(1), AT(94), AT(31)) > 3)
            return false;
    }
    bool contrast = style->palette.theme == IM_CONTRAST;
    return ink[0][0] > 60 && ink[1][0] < ink[0][0] * 3 / 4 && ink[1][0] > ink[0][0] / 4 && full[0] > 90 &&
           full[1] > 40 && (contrast || ink[1][1] < ink[0][1] * 3 / 4);
#undef AT
}
/* The bar grows with Windows' text, a narrow window keeps a valid one, and measured buttons move its end.
 */
static bool caption_limits(im_surface *s, const Style *style) {
    im_caption_metrics left = {.left_inset = 207, .dpi = 144};
    int width = s->width;
    for (unsigned percent = 100; percent <= 225; percent += 25) {
        v.text_scale = percent;
        im_rect *name = &v.caption.layout.parts[IM_TITLE_TEXT];
        im_fixed line = 16 * IM_ONE * (int)percent / 100, high = line > 32 * IM_ONE ? line : 32 * IM_ONE;
        if (!render(&v, s, style, true, false) || v.caption.layout.height != high || name->top < 0 ||
            name->bottom - name->top != line || title_height(&v) != high || v.nodes[0].box.top < high)
            return false; // the page begins under it
    }
    v.text_scale = 100;
    title_reserve(&v, &left);
    if (!render(&v, s, style, true, false) || title_hit(&v, 137, 9, 96) != IM_TITLE_NATIVE ||
        title_hit(&v, 154, 9, 96) != IM_TITLE_ICON || title_hit(&v, 449, 9, 96) != IM_TITLE_DRAG)
        return false;
    title_reserve(&v, &(im_caption_metrics){.right_inset = 276, .dpi = 192});
    im_fixed w[] = {IM_ONE, 100 * IM_ONE, 160 * IM_ONE, 450 * IM_ONE};
    for (int i = 0; i < 4; i++) {
        s->width = w[i] / IM_ONE;
        if (!render(&v, s, style, true, false) || v.caption.options.width != w[i])
            return false;
    }
    s->width = width;
    // Windows cannot measure its buttons for a moment: the last measure stands and is asked for again.
    uint32_t delay = next_frame(&v);
    title_reserve(&v, NULL);
    if ((delay && delay <= 100) || next_frame(&v) != 100 || !render(&v, s, style, true, false) ||
        title_hit(&v, 312, 9, 96) != IM_TITLE_NATIVE)
        return false;
    title_reserve(&v, &(im_caption_metrics){.right_inset = 276, .dpi = 192});
    if (next_frame(&v) != delay)
        return false;
    return title_hit(&v, 311, 9, 96) == IM_TITLE_DRAG && title_hit(&v, 312, 9, 96) == IM_TITLE_NATIVE;
}

static bool geometry(void) {
    const im_fixed unit = IM_ONE;
    const im_fixed bottom = 562 * unit + 418 * unit * 31 / 250;
    const im_rect grid = {16 * unit, 76 * unit, 434 * unit, 494 * unit};
    const im_rect tools = {16 * unit, 502 * unit, 434 * unit, 554 * unit};
    const im_rect digits = {16 * unit, 562 * unit, 434 * unit, bottom};
    const im_rect message = {16 * unit, bottom + 12 * unit, 434 * unit, bottom + 96 * unit};
    const im_rect empty = {0};
    im_rect boxes[14];
    for (int step = 0; step < 3; step++) {
        if (step == 1)
            message_check(&v);
        else
            message_clear(&v);
        layout(&v);
        if (v.height != (step == 1 ? 752 : 656) || v.count != (step == 1 ? 17 : 14) ||
            memcmp(&v.grid, &grid, sizeof grid) || memcmp(&v.tools, &tools, sizeof tools) ||
            memcmp(&v.digits, &digits, sizeof digits) ||
            memcmp(&v.notice, step == 1 ? &message : &empty, sizeof message))
            return false;
        for (int i = 0; i < 14; ++i) { // the message stands before the foot, with its text and Close
            im_rect b = v.nodes[i >= 10 && step == 1 ? i + 3 : i].box;
            if (i >= 10 && step == 1) {
                b.top -= 96 * unit;
                b.bottom -= 96 * unit;
            }
            if (!step)
                boxes[i] = b;
            else if (memcmp(&b, &boxes[i], sizeof b))
                return false;
        }
    }
    return true;
}

static bool traversal(void) {
    for (int state = 0; state < 4; state++) {
        v.entering = state == 1;
        game.board.solved = state == 2;
        game.paused = state == 3;
        Command expected[20] = {game.paused ? RESUME : DIFFICULTY};
        int n = 1;
        if (game.paused) // it is all there is
            goto walk;
        if (!game.board.solved && !v.entering)
            expected[n++] = PAUSE;
        expected[n++] = NEW_GAME;
        expected[n++] = MORE;
        if (!game.board.solved) {
            if (!v.entering) {
                expected[n++] = TOOL_NOTES;
                expected[n++] = TOOL_CHECK;
                expected[n++] = TOOL_HINT;
            }
            for (int i = 0; i < 9; i++)
                expected[n++] = DIGIT_1 + i;
        }
    walk:
        for (int reverse = 0; reverse <= 1; ++reverse) {
            v.focus = NONE;
            for (int i = 0; i <= n; ++i) {
                im_event tab = {.kind = IM_KEY_DOWN, .key = 9, .mods = reverse ? IM_MOD_SHIFT : 0};
                if (handle(&v, &tab) || v.focus != expected[reverse ? n - 1 - i % n : i % n] || !v.keyboard)
                    return false;
            }
        }
    }
    game.paused = false;
    v.focus = NONE;
    return true;
}

int grid_tests(void);
int key_list(void);
int size_tests(void);
int key_tests(void);
int play_tests(void);
int message_tests(void);
int menu_tests(void);
/* With --keys, what every key and gesture does. */
int im_main(void) {
    int count;
    char **args = im_args(&count);
    if (!args)
        return 1;
    bool list = count == 2 && im_equal(args[1], "--keys");
    im_args_free(args);
    if (list)
        return key_list();
    if (!view_init(&v, &game))
        return 1;
    if (!geometry())
        return 62;
    if (!traversal())
        return 63;
    im_event move = {.kind = IM_POINTER_MOVE, .x = 20, .y = 52};
    handle(&v, &move);
    if (v.hover != DIFFICULTY)
        return 38;
    handle(&v, &(im_event){.kind = IM_POINTER_LEAVE});
    if (v.hover)
        return 39;
    game.board.selected = 41;
    game.elapsed = 59999;
    layout(&v);
    if (!im_equal(v.place, "Row 5, column 6") || !im_equal(v.clock, "00:59") || !im_equal(v.left, "81 to go"))
        return 2;
    im_rect grid = v.grid, tools = v.tools, digits = v.digits;
    v.notes = true;
    message_check(&v);
    game.elapsed++;
    layout(&v);
    if (!im_equal(v.place, "Writing notes") || !im_equal(v.clock, "01:00") || v.height != 752 ||
        memcmp(&grid, &v.grid, sizeof grid) || memcmp(&tools, &v.tools, sizeof tools) ||
        memcmp(&digits, &v.digits, sizeof digits))
        return 3;
    message_clear(&v);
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
            handle(&v, &e);
            handle(&v, &(im_event){.kind = IM_KEY_DOWN, .key = 27});
            e.key_repeat = true;
            if (handle(&v, &e) || v.pressed)
                return 59;
            e.key_repeat = false;
            if (handle(&v, &e) || handle(&v, &e))
                return 10;
            e.kind = IM_KEY_UP;
            if (handle(&v, &e) != v.focus || handle(&v, &e))
                return 11;
        }
        handle(&v, &tab);
    }
    im_event e = {.kind = IM_TOUCH_DOWN, .x = 20, .y = 52, .pointer_id = 1};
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
            im_event press = {.kind = device == 1 || device == 2 ? IM_TOUCH_DOWN : IM_POINTER_DOWN,
                              .pointer_kind = device,
                              .mouse_button = device == IM_POINTER_KIND_MOUSE ? IM_MOUSE_BUTTON_PRIMARY
                                                                              : IM_MOUSE_BUTTON_NONE,
                              .x = x,
                              .y = 52};
            im_event up = press;
            up.kind = device == 1 || device == 2 ? IM_TOUCH_UP : IM_POINTER_UP;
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
            layout(&v);
            if (a->ink != SECONDARY || v.nodes[i + 1].ink != SECONDARY)
                return 60;
            up.y = 92;
            if (handle(&v, &up) || v.pressed)
                return 18;
            up.y = 52;
            handle(&v, &press);
            if (handle(&v, &up) != a->button || handle(&v, &up))
                return 19;
            handle(&v, &press);
            handle(&v, &(im_event){.kind = device == 1 || device == 2 ? IM_TOUCH_CANCEL : IM_POINTER_CANCEL,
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
            im_event down = {.kind = key                          ? IM_KEY_DOWN
                                     : device == 1 || device == 2 ? IM_TOUCH_DOWN
                                                                  : IM_POINTER_DOWN,
                             .x = 20,
                             .y = 52,
                             .key = key ? 32 : 0,
                             .pointer_id = 8,
                             .mouse_button = device == IM_POINTER_KIND_MOUSE ? IM_MOUSE_BUTTON_PRIMARY
                                                                             : IM_MOUSE_BUTTON_NONE,
                             .pointer_kind = key ? IM_POINTER_KIND_MOUSE : device};
            im_event release = down;
            release.kind = key ? IM_KEY_UP : device == 1 || device == 2 ? IM_TOUCH_UP : IM_POINTER_UP;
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
    e = (im_event){.kind = IM_POINTER_DOWN, .mouse_button = IM_MOUSE_BUTTON_PRIMARY, .x = 250, .y = 52};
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
        int w = 450 * dpi / 96, h = 656 * dpi / 96;
        uint32_t *pixels = im_alloc((size_t)w * h * 4);
        if (!pixels)
            return 24;
        im_surface dest = {
            .pixels = pixels, .width = w, .height = h, .stride = w, .scale = dpi * IM_ONE / 96};
        appearance(&style, &system, USE_DARK);
        if (!render(&v, &dest, &style, true, false))
            return 25;
        if (!caption(&dest, &style, dpi) || !render(&v, &dest, &style, true, false))
            return 64;
        uint32_t dark = pixels[0];
        if (dpi == 96) {
            if (!caption_limits(&dest, &style))
                return 65;
            int result = hover_tests(&dest, &style);
            if (result)
                return result;
            handle(&v, &(im_event){.kind = IM_WINDOW_ACTIVE_CHANGED, .active = true});
            if (!render(&v, &dest, &style, true, false))
                return 51;
            // The outer keyboard focus stroke crosses the left margin at x = 3.
            size_t margin = 52 * w + 3;
            uint32_t ring = pixels[margin];
            if (pixels[32 * w + 20] == pixels[32 * w] || pixels[33 * w + 20] == pixels[33 * w] ||
                strongest(&dest, 3, 31, 100, 32) > 3)
                return 61;
            if (!render(&v, &dest, &style, false, true) || pixels[0] != style.colour[BASE] ||
                pixels[margin] != pixels[0])
                return 35;
            if (!render(&v, &dest, &style, true, false) || pixels[0] != dark || pixels[margin] != ring ||
                ring == pixels[52 * w])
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
            for (int y = (a->box.top / IM_ONE) * dpi / 96; y < (a->box.bottom / IM_ONE) * dpi / 96; y++)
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
        if (!caption(&dest, &style, dpi))
            return 66;
        system.palette.theme = IM_CONTRAST;
        appearance(&style, &system, FOLLOW_WINDOWS);
        if (!render(&v, &dest, &style, false, false) || pixels[0] != style.colour[BASE])
            return 30;
        if (!caption(&dest, &style, dpi))
            return 67;
        im_appearance_defaults(&system);
        im_free(pixels);
    }
    // Drive the footer from real moves and the idle clock from elapsed time.
    memset(&game, 0, sizeof game);
    v.notes = v.entering = false;
    v.lock = 0;
    v.focus = NONE;
    game.answer[0] = 5;
    Action edits[] = {NOTE, PLACE, ERASE, UNDO, REDO};
    const char *remaining[] = {"81 to go", "80 to go", "81 to go", "80 to go", "81 to go"};
    for (int i = 0; i < 5; i++) {
        if (game_edit(&game, edits[i], i < 2 ? 5 : 0, 100) != CHANGED)
            return 52;
        layout(&v);
        if (!im_equal(v.left, remaining[i]))
            return 53;
    }
    game_tick(&game, 1100);
    layout(&v);
    if (!im_equal(v.clock, "00:01") || next_frame(&v) != 1000)
        return 54;
    game_pause(&game, true, 1100);
    game_tick(&game, 9100);
    layout(&v);
    if (!im_equal(v.clock, "00:01") || next_frame(&v))
        return 55;
    im_surface invalid = {.scale = IM_ONE};
    if (render(&v, &invalid, &style, true, false))
        return 56;
    v.title = 5;
    game.elapsed = 1000ULL * 60000;
    layout(&v);
    if (v.nodes[1].box.bottom > v.nodes[3].box.top || v.nodes[0].box.right >= v.nodes[4].box.left ||
        v.nodes[1].size != 18 || v.nodes[3].size != 16 || !im_equal(v.clock, "1000:00"))
        return 57;
    game.elapsed = UINT64_MAX;
    layout(&v);
    if (v.nodes[1].box.bottom > v.nodes[3].box.top || v.nodes[0].box.right >= v.nodes[4].box.left ||
        v.nodes[1].size != 18 || v.nodes[3].size != 16 || !im_equal(v.clock, "307445734561825:51"))
        return 58;
    // Bucketed allocator preserves contents, reuses within a bucket, and clears stale bytes on regrowth.
    {
        im_allocator a = v.allocator;
        if (a.alloc(a.ctx, 0))
            return 160;
        unsigned char *p = a.alloc(a.ctx, 1200);
        if (!p)
            return 161;
        for (size_t i = 0; i < 1200; i++)
            if (p[i])
                return 162;
        for (size_t i = 0; i < 1200; i++)
            p[i] = (unsigned char)(i % 251 + 1);
        unsigned char *q = a.realloc(a.ctx, p, 1200, 1100);
        if (q != p)
            return 163;
        for (size_t i = 0; i < 1100; i++)
            if (q[i] != (unsigned char)(i % 251 + 1))
                return 164;
        unsigned char *r = a.realloc(a.ctx, q, 1100, 1500);
        if (r != p)
            return 165;
        for (size_t i = 0; i < 1100; i++)
            if (r[i] != (unsigned char)(i % 251 + 1))
                return 166;
        for (size_t i = 1100; i < 1500; i++)
            if (r[i])
                return 167;
        unsigned char *s = a.realloc(a.ctx, r, 1500, 3000);
        if (!s)
            return 168;
        for (size_t i = 0; i < 1100; i++)
            if (s[i] != (unsigned char)(i % 251 + 1))
                return 169;
        for (size_t i = 1100; i < 3000; i++)
            if (s[i])
                return 170;
        unsigned char *big = a.alloc(a.ctx, 9000);
        if (!big)
            return 171;
        for (size_t i = 0; i < 9000; i++)
            big[i] = 0x5au;
        unsigned char *grown = a.realloc(a.ctx, big, 9000, 15000);
        if (grown != big)
            return 172;
        for (size_t i = 0; i < 9000; i++)
            if (grown[i] != 0x5au)
                return 173;
        for (size_t i = 9000; i < 15000; i++)
            if (grown[i])
                return 174;
        if (a.realloc(a.ctx, s, 3000, 0) || a.realloc(a.ctx, grown, 15000, 0))
            return 175;
    }
    view_release(&v);
    int keys = key_tests();
    if (!keys)
        keys = play_tests();
    if (!keys)
        keys = message_tests();
    if (!keys)
        keys = menu_tests();
    if (!keys)
        keys = size_tests();
    return keys ? keys : grid_tests();
}
