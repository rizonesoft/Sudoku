/* The seven settings: what each is called, where it is kept, what it changes, and its card in the dialog.
   The SDK's switches own their presses, their drag and their movement. The drawing is that of the design. */
#include "window.h"
#include <input.h>
#include <impossible/text.h>

#define DIP(x) ((x) * IM_ONE)
enum {
    SIDE = 14,
    INNER = 12,
    TALL = 56,
    APART = 4,
    WIDTH = IM_TOGGLE_TRACK_WIDTH_DIP,
    HEIGHT = IM_TOGGLE_TRACK_HEIGHT_DIP,
    TRAVEL = IM_TOGGLE_KNOB_TRAVEL_DIP,
    SYMBOL = 14,
    SETTLED = 1000
};
static const char *const names[] = {"App theme",
                                    "Mark clashes",
                                    "Check as I go",
                                    "Highlight the same digit",
                                    "Highlight row, column and box",
                                    "Count digits left",
                                    "Show the timer"};
static const char *const about[] = {"Follows Windows unless you choose one",
                                    "Underline two alike in a row, column or box",
                                    "Say at once when a number is wrong",
                                    "And its notes",
                                    "Of the chosen square",
                                    "Under each key",
                                    "It still counts for statistics"};
const char *const theme_names[] = {"Use system setting", "Light", "Dark"};

static uint8_t *field(Save *s, Setting which) {
    switch (which) {
    case SET_THEME:
        return &s->prefs.theme;
    case SET_CLASHES:
        return &s->prefs.clashes;
    case SET_CHECK:
        return &s->game.auto_check;
    case SET_SAME:
        return &s->prefs.same;
    case SET_PEERS:
        return &s->prefs.peers;
    case SET_LEFT:
        return &s->prefs.remaining;
    default:
        return &s->prefs.timer;
    }
}
unsigned setting_get(const Save *s, Setting which) { return *field((Save *)s, which); }
void setting_put(Save *s, Setting which, unsigned value) { *field(s, which) = (uint8_t)value; }
void settings_apply(View *v, const Save *s) {
    v->clashes = s->prefs.clashes;
    v->same = s->prefs.same;
    v->peers = s->prefs.peers;
    v->hide_counts = !s->prefs.remaining;
    v->hide_timer = !s->prefs.timer;
}

void settings_open(View *v, const Save *s) {
    Cards *c = &v->cards;
    *c = (Cards){.held = -1, .theme = s->prefs.theme};
    for (int i = SET_CLASHES; i < SETTINGS; i++) {
        im_toggle_init(&c->switches[i], &v->palette);
        im_toggle_set_on(&c->switches[i], setting_get(s, i), v->now_ms - SETTLED);
    }
}
static im_fixed wide(const View *v, const char *text, int size) {
    im_fixed w = 0;
    for (const char *p = text; *p; p += utf8_length(p))
        w += text_step(&v->fonts.face[REGULAR], p, grown(v, size), false);
    return w;
}
static im_fixed high(const View *v, const char *text, const TextStyle *style, im_fixed width) {
    im_rect room = {0, 0, scaled(width, v->scale), 0};
    im_fixed h = dialog_text(v, NULL, text, 0, REGULAR, style, room, 0);
    return h < 0 ? h : (im_fixed)((int64_t)h * IM_ONE / v->scale);
}
/* Put each card under the one before it. Returns the height of them all, or -1. */
im_fixed settings_place(View *v, im_fixed width) {
    Cards *c = &v->cards;
    im_fixed y = 0, inner = width - DIP(2 * SIDE);
    for (int i = 0; i < SETTINGS; i++) {
        im_fixed w = DIP(WIDTH), h = DIP(HEIGHT);
        if (i == SET_THEME) {
            enum { AROUND = 2 * INNER + 8 + SYMBOL };
            w = DIP(AROUND) + wide(v, theme_names[c->theme], body.size);
            w = w > inner ? inner : w;
            if ((h = high(v, theme_names[c->theme], &body, w - DIP(AROUND) + 1)) < 0)
                return -1;
            h += DIP(12);
        }
        im_fixed room = inner - DIP(INNER) - w;
        bool below = room < inner / 3; // the words need a line of their own
        if (below)
            room = inner;
        im_fixed name = high(v, names[i], &body, room), more = high(v, about[i], &small, room);
        if (name < 0 || more < 0)
            return -1;
        im_fixed words = name + more, all = words + (below ? DIP(8) + h : 0);
        im_fixed tall = (all > h ? all : h) + DIP(16);
        if (tall < DIP(TALL))
            tall = DIP(TALL);
        im_fixed top = y + (tall - all) / 2, one = wide(v, names[i], body.size);
        c->card[i] = (im_rect){0, y, width, y + tall};
        c->name[i] = (im_rect){DIP(SIDE), top, DIP(SIDE) + (one < room ? one : room), top + name};
        c->about[i] = (im_rect){DIP(SIDE), top + name, DIP(SIDE) + room, top + words};
        im_fixed at = below ? top + words + DIP(8) : y + (tall - h) / 2;
        c->control[i] = (im_rect){width - DIP(SIDE) - w, at, width - DIP(SIDE), at + h};
        y += tall + (i + 1 < SETTINGS ? DIP(APART) : 0);
    }
    return y;
}

static im_rect moved(im_rect r, im_fixed x, im_fixed y) {
    return (im_rect){r.left + x, r.top + y, r.right + x, r.bottom + y};
}
/* In the dialog's own DIPs, which begin under the title bar. */
static im_rect shown(const View *v, im_rect r) {
    const im_content_dialog *d = &v->question.dialog;
    return moved(r, d->layout.content.left, d->layout.content.top - d->offset);
}
im_rect settings_button(const View *v) {
    return moved(shown(v, v->cards.control[SET_THEME]), 0, title_height(v));
}
int settings_elements(const View *v, Element *out) {
    const Cards *c = &v->cards;
    int n = 0;
    for (int i = 0; i < SETTINGS; i++) {
        im_rect name = moved(shown(v, c->name[i]), 0, title_height(v));
        name.bottom -= IM_ONE;
        const Element e = {.ink = PRIMARY, .fill = ROLE_COUNT, .face = REGULAR, .wrapped = true};
        out[n] = e;
        out[n].name = "card";
        out[n].box = moved(shown(v, c->card[i]), 0, title_height(v));
        out[n].radius = 4;
        out[n++].fill = CARD;
        out[n] = e;
        out[n].name = names[i];
        out[n].box = name;
        out[n++].size = 14;
        out[n] = e;
        out[n].name = about[i];
        out[n].box = moved(shown(v, c->about[i]), 0, title_height(v));
        out[n].ink = SECONDARY;
        out[n++].size = 12;
        im_rect b = moved(shown(v, c->control[i]), 0, title_height(v));
        out[n] = e;
        out[n].box = b;
        if (i != SET_THEME) {
            out[n].name = names[i];
            out[n].radius = 10;
            out[n++].fill = c->switches[i].is_on ? CYAN : ALT_FILL;
            continue;
        }
        out[n].name = "btn";
        out[n].radius = 4;
        out[n++].fill = CONTROL;
        out[n] = e;
        out[n].name = theme_names[c->theme];
        out[n].size = 14;
        out[n++].box = (im_rect){b.left + DIP(INNER), b.top + DIP(6), b.right - DIP(INNER + SYMBOL + 8),
                                 b.bottom - DIP(6)};
        out[n] = e;
        out[n].name = "symbol";
        out[n].icon = IM_ICON_CHEVRON_DOWN_SMALL;
        im_fixed mid = (b.top + b.bottom) / 2, x = b.right - DIP(INNER);
        out[n++].box = (im_rect){x - DIP(SYMBOL), mid - DIP(SYMBOL / 2), x, mid + DIP(SYMBOL / 2)};
    }
    return n;
}

static bool switch_draw(const View *v, im_surface *s, const Style *style, int i, im_rect b) {
    const im_toggle *t = &v->cards.switches[i];
    bool still = !t->dragging && v->reduced;
    im_fixed along = still ? (t->is_on ? DIP(TRAVEL) : 0) : im_toggle_knob_offset(t, v->now_ms);
    bool on = t->dragging ? along >= DIP(IM_TOGGLE_MIDPOINT_DIP) : t->is_on;
    im_fixed r = (b.bottom - b.top) / 2, line = rounded(s->scale) < IM_ONE ? IM_ONE : rounded(s->scale);
    im_fill_argb(s, b, (im_radii){r, r, r, r}, style->colour[on ? CYAN : ALT_FILL]);
    if (!on)
        im_stroke_argb(s, b, (im_radii){r, r, r, r}, line, style->colour[STRONG_STROKE]);
    bool pressed = t->pointer_pressed || t->space_pressed;
    im_fixed w = pressed ? DIP(17) : t->pointer_over ? DIP(14) : DIP(12), h = w > DIP(12) ? DIP(14) : DIP(12);
    // It grows from its middle, and when it is pressed to the side that is free.
    im_fixed x = pressed ? DIP(3) + along * (WIDTH - 6 - 17) / TRAVEL : DIP(HEIGHT / 2) + along - w / 2;
    im_rect k = {b.left + scaled(x, s->scale), b.top + r - scaled(h / 2, s->scale), 0, 0};
    k.right = k.left + scaled(w, s->scale);
    k.bottom = k.top + scaled(h, s->scale);
    im_fixed kr = scaled(h / 2, s->scale);
    im_fill_argb(s, k, (im_radii){kr, kr, kr, kr}, style->colour[on ? SWITCH_KNOB : SECONDARY]);
    return true;
}
bool settings_draw(View *v, im_surface *s, const Style *style) {
    const Cards *c = &v->cards;
    Element parts[QUESTION_NODES];
    int n = settings_elements(v, parts), i = -1;
    im_fixed line = rounded(s->scale) < IM_ONE ? IM_ONE : rounded(s->scale);
    bool down = (c->held == SET_THEME && c->over) || c->key, on_button = false;
    im_button_state state = down ? IM_PRESSED : c->hover ? IM_HOVER : IM_REST;
    for (int k = 0; k < n; k++) {
        const Element *e = &parts[k];
        im_rect b = device_box(e->box, s->scale);
        im_fixed r = e->radius * s->scale;
        if (e->fill == CARD) {
            i++;
            on_button = false;
            im_fill_argb(s, b, (im_radii){r, r, r, r}, style->colour[CARD]);
            im_stroke_argb(s, b, (im_radii){r, r, r, r}, line, style->colour[CARD_STROKE]);
        } else if (e->icon) {
            im_surface pixel = *s;
            pixel.scale = IM_ONE; // the approved symbols use the 20 grid in a pixel-aligned box
            uint32_t ink = style->colour[PRIMARY];
            ink = button_ink(style, state, quieter(ink));
            if (!im_icon_draw_grid(&pixel, v->allocator, e->icon, IM_ICON_REGULAR, IM_ICON_GRID_20,
                                   symbol_box(e->box, s->scale), ink, style->colour[CYAN], false))
                return false;
        } else if (e->size) {
            const TextStyle *type = e->size == 12 ? &small : &body;
            b = text_box(e->box, s->scale);
            b.right += IM_ONE; // the last letter does not wrap for a part of a pixel
            uint32_t ink =
                on_button ? button_ink(style, state, style->colour[e->ink]) : style->colour[e->ink];
            if (dialog_text(v, s, e->name, 0, REGULAR, type, b, ink) < 0)
                return false;
        } else if (e->fill == CONTROL) {
            message_button(s, style, e, b, state);
            on_button = true; // the words and the symbol after it stand on it
        } else if (!switch_draw(v, s, style, i, b))
            return false;
    }
    if (!v->question.keyboard || !v->active || v->question.dialog.focus != IM_DIALOG_CONTENT)
        return true;
    im_node focus = {.kind = IM_ELEM_BUTTON,
                     .absolute_rect = moved(shown(v, c->control[c->at]), 0, title_height(v)),
                     .use_system_focus_visuals = true,
                     .focus_state = IM_FOCUS_KEYBOARD,
                     .focus_visual_margin = {-DIP(3), -DIP(3), -DIP(3), -DIP(3)},
                     .focus_visual_primary_thickness = {DIP(2), DIP(2), DIP(2), DIP(2)}};
    return im_input_draw_focus_visual(s, &focus);
}
uint32_t settings_frame(const View *v) {
    uint32_t delay;
    for (int i = SET_CLASHES; i < SETTINGS && !v->reduced; i++)
        if (im_toggle_next_delay_ms(&v->cards.switches[i], v->now_ms, &delay))
            return delay;
    return 0;
}

/* The end of a press that must turn nothing. */
void settings_cancel(View *v) {
    Cards *c = &v->cards;
    im_input_event lost = {.kind = IM_INPUT_FOCUS_LOST};
    for (int i = SET_CLASHES; i < SETTINGS; i++)
        im_toggle_handle_event(&c->switches[i], &lost, (im_rect){0}, IM_ONE, NULL, v->now_ms, NULL);
    c->held = -1;
    c->key = 0;
    c->hover = c->over = false;
}
static bool inside(im_rect r, im_fixed x, im_fixed y) {
    return x >= r.left && x < r.right && y >= r.top && y < r.bottom;
}
static im_rect target(const View *v, int i, bool touch) {
    im_rect r = shown(v, v->cards.control[i]);
    im_fixed more = DIP(IM_TOUCH_MIN_DIP) - (r.bottom - r.top);
    if (touch && more > 0) {
        r.top -= more / 2;
        r.bottom += more / 2;
    }
    return r;
}
/* What has the focus is in view. */
void settings_reveal(View *v) {
    im_content_dialog *d = &v->question.dialog;
    im_rect card = v->cards.card[v->cards.at];
    im_fixed room = d->layout.commands.top - d->layout.content.top;
    if (d->offset < card.bottom + DIP(APART) - room)
        d->offset = card.bottom + DIP(APART) - room;
    if (d->offset > card.top)
        d->offset = card.top;
}
void settings_choose(View *v, int which) {
    settings_cancel(v);
    v->question.dialog.focus = IM_DIALOG_CONTENT;
    v->cards.at = which;
    settings_reveal(v);
}
static void turned(View *v, int i, bool was, Command *out) {
    if (v->cards.switches[i].is_on == was)
        return;
    v->setting = i;
    v->setting_to = !was;
    *out = SETTING;
}
static bool open_themes(View *v, bool touch, bool keyboard, Command *out) {
    settings_cancel(v);
    *out = menu_open(v, THEME_BUTTON, touch, keyboard) ? NONE : MENU_FAILED;
    return true;
}
static bool keys(View *v, const im_input_event *in, Command *out) {
    Cards *c = &v->cards;
    im_content_dialog *d = &v->question.dialog;
    bool down = in->kind == IM_INPUT_KEY_DOWN, own = d->focus == IM_DIALOG_CONTENT;
    if (in->mods & (IM_INPUT_MOD_CTRL | IM_INPUT_MOD_ALT))
        return false;
    if (down && in->key == 9) {
        bool back = in->mods & IM_INPUT_MOD_SHIFT;
        settings_cancel(v);
        if (own && (back ? c->at > 0 : c->at < SETTINGS - 1)) {
            c->at += back ? -1 : 1;
            settings_reveal(v);
            return true;
        }
        if (!own) { // the round goes into the cards at the end that it comes from
            c->at = back ? SETTINGS - 1 : 0;
            settings_reveal(v);
        }
        return false;
    }
    if (!own)
        return false;
    im_toggle *t = &c->switches[c->at];
    if (c->at != SET_THEME) {
        bool was = t->is_on;
        bool took = !(down && in->key_repeat) &&
                    im_toggle_handle_event(t, in, (im_rect){0}, v->scale, NULL, v->now_ms, NULL);
        turned(v, c->at, was, out);
        return took || in->key == 13 || in->key == 32;
    }
    if (down && in->key == 0x28)
        return open_themes(v, false, true, out);
    if (down && in->key == 27 && c->key) {
        c->key = 0;
        return true;
    }
    if (in->key != 13 && in->key != 32)
        return false;
    if (down && !in->key_repeat)
        c->key = in->key;
    else if (!down && c->key == in->key)
        return open_themes(v, false, true, out);
    return true;
}
/* The cards have the first refusal. True when the dialog's own buttons and scrolling have no part in it. */
bool settings_event(View *v, const im_input_event *in, Command *out) {
    Cards *c = &v->cards;
    im_content_dialog *d = &v->question.dialog;
    if (in->kind == IM_INPUT_KEY_DOWN || in->kind == IM_INPUT_KEY_UP)
        return keys(v, in, out);
    if (in->kind == IM_INPUT_FOCUS_LOST)
        settings_cancel(v);
    if (in->kind == IM_INPUT_POINTER_LEAVE)
        c->hover = false;
    if (in->kind != IM_INPUT_POINTER_DOWN && in->kind != IM_INPUT_POINTER_MOVE &&
        in->kind != IM_INPUT_POINTER_UP && in->kind != IM_INPUT_POINTER_CANCEL &&
        in->kind != IM_INPUT_POINTER_LEAVE)
        return false;
    im_fixed x = (im_fixed)((int64_t)in->dev_x * IM_ONE / v->scale);
    im_fixed y = (im_fixed)((int64_t)in->dev_y * IM_ONE / v->scale);
    im_rect room = d->layout.content;
    room.bottom = d->layout.commands.top;
    bool touch = in->device == IM_DEVICE_TOUCH, seen = inside(room, x, y);
    bool owns = c->held >= 0 && in->pointer_id == c->contact && in->device == c->device;
    if (c->held >= 0 && !owns)
        return in->kind == IM_INPUT_POINTER_DOWN; // a second contact presses nothing
    if (owns && (in->kind == IM_INPUT_POINTER_CANCEL || !pen_writes(in->pointer_valid_mask, in->pen_flags))) {
        settings_cancel(v);
        return true;
    }
    if (owns) {
        int i = c->held;
        bool ends = in->kind == IM_INPUT_POINTER_UP;
        if (ends)
            c->held = -1;
        if (i == SET_THEME) {
            c->over = seen && inside(target(v, i, touch), x, y);
            c->hover = c->over && !touch;
            return ends && c->over ? open_themes(v, touch, false, out) : true;
        }
        bool was = c->switches[i].is_on;
        im_toggle_handle_event(&c->switches[i], in, target(v, i, touch), v->scale, NULL, v->now_ms, NULL);
        turned(v, i, was, out);
        if (ends && touch) // a finger that has gone is over nothing
            im_toggle_set_hover(&c->switches[i], false, v->now_ms);
        return true;
    }
    if (in->kind == IM_INPUT_POINTER_UP || in->kind == IM_INPUT_POINTER_CANCEL || d->captured)
        return false;
    for (int i = 0; i < SETTINGS; i++) {
        im_rect r = target(v, i, touch);
        bool hit = seen && in->kind != IM_INPUT_POINTER_LEAVE && inside(r, x, y);
        if (in->kind != IM_INPUT_POINTER_DOWN) { // what the pointer is over
            if (i == SET_THEME)
                c->hover = hit;
            else
                im_toggle_set_hover(&c->switches[i], hit, v->now_ms);
            continue;
        }
        if (!hit)
            continue;
        c->held = c->at = i;
        c->key = 0;
        c->contact = in->pointer_id;
        c->device = in->device;
        c->over = i == SET_THEME;
        d->focus = IM_DIALOG_CONTENT;
        if (i != SET_THEME)
            im_toggle_handle_event(&c->switches[i], in, r, v->scale, NULL, v->now_ms, NULL);
        return true;
    }
    return false;
}
int settings_look(const View *v) {
    const Cards *c = &v->cards;
    unsigned n = c->hover + 2u * c->over;
    for (int i = SET_CLASHES; i < SETTINGS; i++) {
        const im_toggle *t = &c->switches[i];
        n = n * 31 + t->pointer_over + 2u * t->pointer_pressed + 4u * (unsigned)t->drag_offset;
    }
    return (int)(n & ((1 << 26) - 1));
}
