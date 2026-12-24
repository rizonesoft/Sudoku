#include "window.h"
#include <button.h>

#define DIP(x) ((x) * IM_ONE)

static int remaining(const Game *g, int digit) {
    int left = 9;
    for (int i = 0; i < 81; i++)
        left -= g->board.grid[i] == digit;
    return left > 0 ? left : 0;
}

bool key_available(const View *v, Command c) {
    const Game *g = v->game;
    const Position *p = &g->board;
    int i = p->selected;
    if (c == TOOL_UNDO)
        return g->cursor > 0;
    if (c == TOOL_REDO)
        return g->cursor < g->used;
    if (c == CELL)
        return true;
    if (c == COLOUR_CELL)
        return !v->entering;
    if (c == RESUME)
        return g->paused;
    if (c >= SAY_CLOSE)
        return message_has(v, c);
    if (p->solved)
        return false;
    if (c == TOOL_ERASE)
        return (!g->clues[i] || v->entering) && (p->grid[i] || p->notes[i]);
    if (c == LOCK_CELL)
        return v->lock && !v->entering && remaining(g, v->lock);
    if (c >= DIGIT_1 && c <= DIGIT_9)
        return v->entering || remaining(g, c - DIGIT_1 + 1);
    return !v->entering;
}

/* A pause leaves Resume and nothing else. */
bool key_enabled(const View *v, Command c) {
    return !v->vacant && (c == RESUME || !v->game->paused) && key_available(v, c);
}

Element *element(View *v, int index) {
    return index < v->count ? &v->nodes[index] : &v->keys[index - v->count];
}

static Element *add(View *v, Command owner, const char *name, im_rect r, Role ink) {
    Element *e = &v->keys[v->key_count++];
    *e = (Element){.owner = owner, .name = name, .box = r, .fill = ROLE_COUNT, .ink = ink, .face = REGULAR};
    return e;
}
static im_rect centered(const im_font *font, const char *text, im_fixed size, im_fixed x, im_fixed y,
                        im_fixed h) {
    im_fixed width = 0;
    for (const char *p = text; *p; p++)
        width += advance(font, *p, size, false);
    return (im_rect){x - width / 2, y, x + width / 2, y + h};
}
static const char *const names[] = {"Undo", "Redo", "Erase", "Notes", "Check", "Hint"};
/* The six tools in one line, or in two of three where a word has no room in a sixth. */
bool tools_fit(View *v, im_fixed width) {
    im_fixed most = 0;
    for (int i = 0; i < 6; i++) {
        im_fixed w = text_width(v, names[i], REGULAR, 12);
        most = w > most ? w : most;
    }
    return most + DIP(4) <= width / 6;
}
im_fixed tools_height(const View *v, int lines) {
    return lines * (DIP(36) + grown(v, 16)) + (lines - 1) * DIP(4);
}
/* What a key is higher for the larger text under its digit. */
im_fixed digit_extra(const View *v) { return v->hide_counts || v->entering ? 0 : grown(v, 11) - DIP(11); }
void key_layout(View *v) {
    static const im_icon_id icons[] = {IM_ICON_UNDO, IM_ICON_REDO,      IM_ICON_DELETE,
                                       IM_ICON_EDIT, IM_ICON_CHECKMARK, IM_ICON_LIGHTBULB};
    v->key_count = 0;
    im_fixed width = v->tools.right - v->tools.left;
    int row = tools_fit(v, width) ? 6 : 3;
    im_fixed high = tools_height(v, 1);
    for (int i = 0; i < 6; i++) {
        Command c = TOOL_UNDO + i;
        im_rect r = v->tools;
        r.left += width * (i % row) / row;
        r.right = v->tools.left + width * (i % row + 1) / row;
        r.top += i / row * (high + DIP(4));
        r.bottom = r.top + high;
        im_fixed x = (r.left + r.right) / 2, y = r.top + DIP(13) / 2;
        bool on = c == TOOL_NOTES && v->notes;
        Role ink = !key_available(v, c) ? DISABLED : on ? CYAN : c == TOOL_HINT ? ORANGE : PRIMARY;
        Element *e = add(v, c, names[i], r, ink);
        e->size = 12;
        e->caption = centered(&v->fonts.face[REGULAR], e->name, grown(v, 12), x, y + DIP(23), grown(v, 16));
        e->button = c;
        e->radius = 4;
        if (on)
            e->fill = SUBTLE_SECONDARY;
        add(v, c, "symbol", (im_rect){x - DIP(10), y, x + DIP(10), y + DIP(20)}, ink)->icon = icons[i];
    }
    width = v->digits.right - v->digits.left;
    im_fixed gap = width / 100, size = (int64_t)width * 58 / 1000, below = grown(v, 11);
    // "9 left" where it has room in each key, or the number alone. The name of the key always says it whole.
    im_rect most = centered(&v->fonts.face[REGULAR], "8 left", below, 0, 0, 0);
    bool whole = most.right - most.left + DIP(4) <= (width + gap) / 9 - gap;
    for (int i = 0; i < 9; i++) {
        Command c = DIGIT_1 + i;
        im_rect r = v->digits;
        r.left += (width + gap) * i / 9;
        r.right = v->digits.left + (width + gap) * (i + 1) / 9 - gap;
        Element *e = add(v, c, v->lock == i + 1 ? "lock" : "button", r, PRIMARY);
        e->radius = 6;
        e->button = c;
        e->fill = KEY;
        im_fixed x = (r.left + r.right) / 2, y = (r.top + r.bottom - size -
                                                  (v->entering      ? DIP(3)
                                                   : v->hide_counts ? 0
                                                                    : below + DIP(3))) /
                                                 2;
        char *number = v->digits_text[i];
        number[0] = '1' + i;
        e = add(v, c, number, centered(&v->fonts.face[SEMIBOLD], number, size, x, y, size), PRIMARY);
        e->digit_size = size;
        e->face = SEMIBOLD;
        if (!v->hide_counts && !v->entering) {
            char *text = v->remaining[i];
            text[0] = '0' + remaining(v->game, i + 1);
            memcpy(text + 1, " left", 6);
            static const char *const alone[] = {"0", "1", "2", "3", "4", "5", "6", "7", "8", "9"};
            const char *seen = whole ? text : alone[text[0] - '0'];
            add(v, c, seen, centered(&v->fonts.face[REGULAR], seen, below, x, y + size + DIP(3), below),
                SECONDARY)
                ->size = 11;
        }
    }
}
/* Notes on, in a contrast theme: on the highlight, and the other way round while the pointer has it. */
bool notes_marked(const View *v, const Style *style, Command c, im_button_state state) {
    return c == TOOL_NOTES && v->notes && style->palette.theme == IM_CONTRAST && state != IM_DISABLED;
}
void key_background(View *v, im_surface *s, const Style *style, Element *e, im_rect b,
                    im_button_state state) {
    Command c = e->button;
    bool enabled = state != IM_DISABLED, down = state == IM_PRESSED, hot = enabled && v->hover == c;
    if (c < DIGIT_1) {
        if (notes_marked(v, style, c, state)) {
            im_fixed r = e->radius * v->scale;
            im_radii round = {r, r, r, r};
            im_fill_argb(s, b, round, style->colour[state == IM_REST ? PICK : SELECTED_TEXT]);
            im_fixed line = 2 * (v->scale < IM_ONE ? IM_ONE : v->scale / IM_ONE * IM_ONE);
            if (state != IM_REST)
                im_stroke_edges_argb(s, b, round, line, line, line, line, style->colour[PICK]);
            return;
        }
        if (c == TOOL_NOTES && v->notes && enabled && !down)
            state = IM_HOVER;
        im_draw_button(s, b, IM_BUTTON_SUBTLE, state);
        return;
    }
    if (down) {
        im_fixed dx = (b.right - b.left) / 50, dy = (b.bottom - b.top) / 50;
        b.left += dx;
        b.right -= dx;
        b.top += dy;
        b.bottom -= dy;
        if (style->palette.theme == IM_CONTRAST) // there it has a line around it
            b = (im_rect){rounded(b.left), rounded(b.top), rounded(b.right), rounded(b.bottom)};
    }
    im_fixed radius = e->radius * v->scale;
    im_radii radii = {radius, radius, radius, radius};
    bool locked = v->lock == (int)c - DIGIT_1 + 1;
    if (style->palette.theme == IM_CONTRAST)
        im_draw_button(s, b, IM_BUTTON, state);
    else {
        uint32_t fill = style->colour[hot ? HOT : KEY];
        if (!enabled)
            fill = faded(fill);
        im_resource_override resources[] = {
            {.kind = 2, .id = IM_VALUE_ControlCornerRadius, .val = {DIP(6), DIP(6), DIP(6), DIP(6)}},
            {.kind = 2, .id = IM_VALUE_ButtonBorderThemeThickness},
            {.kind = 1, .id = IM_BRUSH_ButtonBackground, .argb = fill},
            {.kind = 1, .id = IM_BRUSH_ButtonBackgroundPointerOver, .argb = fill},
            {.kind = 1, .id = IM_BRUSH_ButtonBackgroundPressed, .argb = fill},
            {.kind = 1, .id = IM_BRUSH_ButtonBackgroundDisabled, .argb = fill}};
        im_node button = {.kind = IM_ELEM_BUTTON,
                          .res_overrides = resources,
                          .res_override_count = sizeof resources / sizeof resources[0]};
        im_draw_button_for_node(s, &button, &s->palette, b, IM_BUTTON, state);
        if (!locked) {
            im_fixed unit = v->scale;
            im_rect outer = im_inset(b, -unit);
            if (style->palette.theme == IM_LIGHT)
                im_stroke_argb(s, outer, radii, unit, style->colour[KEY_EDGE]);
            else
                im_stroke_edges_argb(s, b, radii, 0, unit, 0, 0, style->colour[KEY_EDGE]);
            im_stroke_edges_argb(s, outer, radii, 0, 0, 0, unit, style->colour[KEY_SHADOW]);
            outer.bottom += unit;
            im_stroke_edges_argb(s, outer, radii, 0, 0, 0, unit / 4, style->colour[KEY_SHADOW]);
        }
    }
    if (locked)
        im_stroke_argb(s, b, radii, 2 * v->scale, style->colour[CYAN]);
}

#define HOLD_MS 470u

static bool digit(Command c) { return c >= DIGIT_1 && c <= DIGIT_9; }
static void toggle(View *v, Command c) {
    if (v->entering || !digit(c) || !key_enabled(v, c))
        return;
    int n = c - DIGIT_1 + 1;
    v->lock = v->lock == n ? 0 : n;
}

uint32_t hold_delay(const View *v) {
    if (v->key || v->held || v->entering || !digit(v->pressed) || !key_enabled(v, v->pressed))
        return 0;
    uint32_t elapsed = v->now_ms - v->down_ms;
    return elapsed >= HOLD_MS ? 1 : HOLD_MS - elapsed;
}

void hold_step(View *v) {
    if (hold_delay(v) && v->now_ms - v->down_ms >= HOLD_MS) {
        v->lock_before = v->lock;
        toggle(v, v->pressed);
        v->held = true;
        v->hold_locked = v->lock != v->lock_before;
        v->lock_held = v->lock;
    }
}
/* The finger that held the key moves the page after all. */
void hold_undo(View *v) {
    if (v->hold_locked && v->lock == v->lock_held)
        v->lock = v->lock_before;
    v->hold_locked = false;
}
/* How long the second click on a digit may still take. Until then its key stays where it is. */
uint32_t second_click(const View *v) {
    uint32_t since = v->now_ms - v->down_ms;
    return digit(v->last_tap) && !v->keyboard && !v->grid_keyboard && since < 500 ? 500 - since : 0;
}
/* While something is pressed, or a digit may be clicked again, the page does not move away from under the
   pointer. */
bool page_waits(const View *v) { return (v->pressed && !v->key) || second_click(v); }

bool lock_shortcut(View *v, const im_event *e) {
    if (e->key == 27) { // it ends one thing at a time: a press or a pause comes before the lock
        if (!v->pressed && !v->game->paused)
            v->lock = 0;
        return false;
    }
    // Num Lock turns Shift and a keypad digit into navigation without Shift. The SDK says which key it was.
    if (!e->physical_shift || e->mods & ~(uint32_t)IM_MOD_SHIFT)
        return false;
    int n = e->keypad_digit ? e->keypad_digit : e->key - '0';
    if (n < 1 || n > 9)
        return false;
    if (!e->key_repeat && !v->pressed)
        toggle(v, DIGIT_1 + n - 1);
    return true;
}
Command key_release(View *v, Command c) {
    if (!key_enabled(v, c))
        return NONE;
    hold_step(v);
    if (v->held) {
        v->last_tap = NONE;
        return NONE;
    }
    if (v->device == IM_POINTER_KIND_MOUSE && digit(c) && !v->double_click) {
        v->last_tap = c;
        v->last_device = v->device;
    }
    if (v->double_click && digit(c) && !v->entering) {
        toggle(v, c);
        return NONE;
    }
    return c;
}

// Windows reports a mouse double click on the second down. For a pen
// or touch contact let the SDK match the two taps on the same button.
void key_contact(View *v, const im_event *e, bool down) {
    if (down) {
        v->double_click = e->is_double_click && v->device == IM_POINTER_KIND_MOUSE &&
                          v->last_device == v->device && v->last_tap == v->pressed;
        if (v->last_tap != v->pressed || v->last_device != v->device)
            im_gesture_init(&v->taps, 0);
        v->last_tap = NONE;
    }
    if (v->device == IM_POINTER_KIND_MOUSE || !digit(v->pressed) || v->held)
        return;
    im_input_event input = {.kind = down ? IM_INPUT_POINTER_DOWN : IM_INPUT_POINTER_UP,
                            .device = v->device == IM_POINTER_KIND_TOUCH ? IM_DEVICE_TOUCH : IM_DEVICE_PEN,
                            .pointer_id = e->pointer_id,
                            .timestamp_ms = e->timestamp_ms ? e->timestamp_ms : v->now_ms,
                            .dev_x = DIP(e->x),
                            .dev_y = DIP(e->y)};
    im_gesture_event out = {0};
    im_gesture_process(&v->taps, &input, v->scale, &out);
    if (!down) {
        v->double_click = out.kind == IM_GESTURE_DOUBLE_TAP;
        if (out.kind == IM_GESTURE_TAP) {
            v->last_tap = v->pressed;
            v->last_device = v->device;
        }
    }
}
