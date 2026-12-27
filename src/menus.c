/* The level menu and the More menu. The SDK's presenter owns their keys, presses, panning and scrolling;
   the entries, the rectangles and the drawing are those of the design. */
#include "window.h"
#include <button.h>
#include <input.h>
#include <layer.h>
#include <impossible/text.h>
#include <impossible/win_host.h>

#define DIP(x) ((x) * IM_ONE)
enum { ALT = 0x12, ESCAPE = 0x1b, LEFT = 0x25, RIGHT = 0x27, DOWN = 0x28 };
static const char *const months[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun",
                                     "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};

bool menu_shown(const View *v) { return v->menus.menu.open; }
static bool read_day(const View *v, Date *day) {
    return v->menus.today && v->menus.today(day) && ordinal(*day);
}

static void entry(Menus *m, const char *label, const char *hint, im_icon_id icon, Command sends, bool off) {
    size_t i = m->menu.count++;
    m->items[i] = (im_menu_item){.label = label, .hint = hint, .icon = icon, .disabled = off};
    m->sends[i] = sends;
}
static void line(Menus *m) { m->items[m->menu.count++] = (im_menu_item){.kind = IM_MENU_SEPARATOR}; }

/* The day of its entry, which midnight and a changed clock can move while the menu is open. */
static bool day_entry(View *v, size_t row) {
    Menus *m = &v->menus;
    bool known = read_day(v, &m->shown);
    m->day[0] = 0;
    if (known) {
        char *s = clock_number(m->day, m->shown.day, 1);
        *s++ = ' ';
        memcpy(s, months[m->shown.month - 1], 4);
    }
    if (m->items[row].disabled == known) {
        m->items[row].disabled = !known;
        if (menu_shown(v))
            im_menu_restore_selection(&m->menu);
    }
    return known;
}
/* What is open follows the clock, before it is drawn and before anything is chosen in it. */
void menu_refresh(View *v) {
    Menus *m = &v->menus;
    if (v->calendar.open)
        calendar_refresh(v);
    for (size_t i = 0; menu_shown(v) && i < m->menu.count; i++)
        if (m->sends[i] == PICK_DAY && m->items[i].kind != IM_MENU_SEPARATOR)
            day_entry(v, i);
}
/* The focus goes back to where it was before the menu, and its ring is there for the keyboard only. */
void menu_leave(View *v, bool keyboard) {
    menu_close(v);
    calendar_close(v);
    v->menus.bar = false;
    v->focus = (Command)v->menus.back;
    v->keyboard = keyboard;
    v->grid_keyboard = keyboard && !v->focus;
}

static void level_entries(View *v) {
    Menus *m = &v->menus;
    static const char *const reasoning[] = {"singles", "pairs", "pointing, boxes", "wings, fish", "chains"};
    for (int i = 0; i < LEVELS; i++) {
        m->levels[i] = i;
        entry(m, level_names[i], reasoning[i], v->title == i ? IM_ICON_CHECKMARK : IM_ICON_NONE, PICK_LEVEL,
              false);
    }
    line(m);
    entry(m, "Puzzle of the day", m->day, IM_ICON_CALENDAR, PICK_DAY, false);
    day_entry(v, m->menu.count - 1);
    entry(m, "Enter your own…", NULL, IM_ICON_EDIT, PICK_OWN, v->entering);
}
static void more_entries(View *v) {
    Menus *m = &v->menus;
    const Game *g = v->game;
    bool room = false;
    for (int i = 0; i < 81; i++)
        room |= !g->board.grid[i];
    entry(m, "Fill in all notes", NULL, IM_ICON_EDIT, FILL_CELLS, !room || g->paused || v->entering);
    entry(m, "Colour this square", "C", IM_ICON_COLOR, COLOUR_CELL, !key_enabled(v, COLOUR_CELL));
    entry(m, "Start this puzzle again", NULL, IM_ICON_REFRESH, START_AGAIN, !game_begun(g) || v->entering);
    line(m);
    entry(m, "Statistics", NULL, IM_ICON_LIST, PICK_STATISTICS, false);
    entry(m, "How to play", NULL, IM_ICON_HELP, PICK_HELP, false);
    entry(m, "Settings", NULL, IM_ICON_SETTINGS, PICK_SETTINGS, false);
}

static void theme_entries(View *v) {
    Menus *m = &v->menus;
    for (int i = 0; i < 3; i++) {
        bool on = v->cards.theme == (unsigned)i;
        m->levels[i] = i;
        entry(m, theme_names[i], NULL, on ? IM_ICON_CHECKMARK : IM_ICON_NONE, SETTING, false);
        m->items[i].kind = IM_MENU_RADIO;
        m->items[i].checked = on;
    }
}

static bool act(im_menu *menu, im_menu_action action, size_t index, void *ctx) {
    (void)menu;
    Menus *m = ctx;
    if (action == IM_MENU_EXECUTE)
        m->chosen = (int)index;
    else if (action == IM_MENU_DISMISS)
        m->dismissed = true;
    return action != IM_MENU_EXPAND;
}

static im_fixed width(const View *v, const char *s, int size) {
    im_fixed w = 0;
    for (; s && *s; s += utf8_length(s))
        w += text_step(&v->fonts.face[REGULAR], s, grown(v, size), false);
    return w;
}
/* 7 before the symbol of 16 in its column of 24, 6 between the columns and 11 after the hint. */
enum { EDGE = 4, SYMBOL = 11, TEXT = 41, GAP = 6, END = 15 };
/* Words that are too wide for the window go on to a new line, and a hint that has no room beside them stands
   under them. False when the lines cannot be laid out. */
static bool place(View *v, bool touch) {
    Menus *m = &v->menus;
    im_fixed one = grown(v, body.line_height), h = one + DIP(12), w = DIP(170), y = DIP(6),
             room = v->client_width - DIP(2 * EDGE);
    if (h < DIP(touch ? IM_TOUCH_MIN_DIP : 32))
        h = DIP(touch ? IM_TOUCH_MIN_DIP : 32);
    im_fixed hints[MENU_ROWS];
    for (size_t i = 0; i < m->menu.count; i++) {
        hints[i] = width(v, m->items[i].hint, small.size);
        im_fixed row = DIP(TEXT + END + GAP) + width(v, m->items[i].label, body.size) + hints[i];
        if (m->items[i].kind != IM_MENU_SEPARATOR && row > w)
            w = row;
    }
    w = (w + DIP(8) - 1) / DIP(8) * DIP(8);
    if (w > room)
        w = room;
    for (size_t i = 0; i < m->menu.count; i++) {
        im_menu_row *r = &m->rows[i];
        *r = (im_menu_row){0};
        if (m->items[i].kind == IM_MENU_SEPARATOR) {
            r->bounds = (im_rect){DIP(EDGE), y + DIP(2), w - DIP(EDGE), y + DIP(3)};
            y += DIP(7);
            continue;
        }
        im_fixed end = w - DIP(END), name = width(v, m->items[i].label, body.size), tall = one;
        bool under = hints[i] && DIP(TEXT + GAP) + name + hints[i] > end;
        im_fixed hint = under ? grown(v, small.line_height) : 0;
        if (DIP(TEXT) + name > end) {
            im_rect line = {0, 0, scaled(end - DIP(TEXT), v->scale), 0};
            im_fixed lines = text_lines(v, NULL, m->items[i].label, &body, line, 0);
            if (lines < 0)
                return false;
            tall = (im_fixed)((int64_t)lines * IM_ONE / v->scale);
        }
        im_fixed high = tall + hint + DIP(12) > h ? tall + hint + DIP(12) : h;
        im_fixed mid = y + high / 2, top = mid - (tall + hint) / 2;
        r->bounds = r->primary = (im_rect){DIP(EDGE), y, w - DIP(EDGE), y + high};
        r->icon = (im_rect){DIP(SYMBOL), mid - DIP(8), DIP(SYMBOL + 16), mid + DIP(8)};
        r->hint = under ? (im_rect){DIP(TEXT), top + tall, DIP(TEXT) + hints[i], top + tall + hint}
                        : (im_rect){end - hints[i], top, end, top + tall};
        r->label = (im_rect){DIP(TEXT), top, under ? end : r->hint.left - DIP(GAP), top + tall};
        y += high + DIP(2);
    }
    im_fixed extent = y + DIP(4), tall = v->client_height - DIP(12);
    if (tall > extent)
        tall = extent;
    im_rect at = {0};
    for (int i = 0; i < v->count; i++)
        if (v->nodes[i].button == (Command)m->owner)
            at = v->nodes[i].box;
    if (m->owner == THEME_BUTTON)
        at = settings_button(v);
    im_fixed left = m->owner == DIFFICULTY ? at.left : at.right - w, top = at.bottom + DIP(4);
    if (left > v->client_width - w - DIP(EDGE))
        left = v->client_width - w - DIP(EDGE);
    if (left < DIP(EDGE))
        left = DIP(EDGE);
    if (top > v->client_height - tall - DIP(EDGE))
        top = v->client_height - tall - DIP(EDGE);
    if (top < DIP(EDGE))
        top = DIP(EDGE);
    m->box = (im_rect){left, top, left + w, top + tall};
    m->menu.layout = (im_menu_layout){
        .width = w, .height = tall, .extent = extent, .viewport = {0, DIP(EDGE), w, tall - DIP(EDGE)}};
    return true;
}
/* The row is in sight beside the arrows at the ends. */
static void scroll_row(View *v, size_t row) {
    im_menu *m = &v->menus.menu;
    im_rect r = v->menus.rows[row].bounds, view = m->layout.viewport;
    im_fixed last = m->layout.extent - m->layout.height;
    if (r.bottom - m->offset > view.bottom - DIP(16))
        m->offset = r.bottom - view.bottom + DIP(16);
    if (r.top - m->offset < view.top + DIP(16))
        m->offset = r.top - view.top - DIP(16);
    m->offset = m->offset > last ? last : m->offset;
    m->offset = m->offset < 0 ? 0 : m->offset;
}
void menu_reveal(View *v, size_t row) {
    im_menu *m = &v->menus.menu;
    im_fixed before = m->offset;
    scroll_row(v, row);
    if (m->offset != before) {
        m->scrolled = true;
        im_menu_restore_selection(m);
    }
}
/* The keyboard is on this row. */
void menu_focus(View *v, size_t row) {
    scroll_row(v, row);
    v->menus.menu.focus = row;
    v->menus.menu.keyboard = true;
    v->menus.menu.scrolled = false;
}

bool menu_open(View *v, Command owner, bool touch, bool keyboard) {
    Menus *m = &v->menus;
    menu_close(v);
    cancel_press(v);
    m->menu.count = 0;
    owner == MORE ? more_entries(v) : owner == THEME_BUTTON ? theme_entries(v) : level_entries(v);
    size_t count = m->menu.count;
    im_menu_options options = {.alloc = v->allocator,
                               .font = &v->fonts.face[REGULAR],
                               .palette = v->palette,
                               .max_width = DIP(4096),
                               .max_height = DIP(4096),
                               .text_scale = v->text_scale,
                               .touch = touch};
    if (!im_menu_show(&m->menu, &options, m->items, count, m->rows, act, m))
        return false;
    m->owner = owner;
    m->opening = ++v->openings;
    if (!place(v, touch)) {
        im_menu_close(&m->menu);
        return false;
    }
    m->chosen = -1;
    m->dismissed = false;
    m->menu.keyboard = keyboard;
    v->keyboard = keyboard;
    if (!m->bar) // Alt has kept what had the focus before it, and a dialog leaves it alone
        m->back = owner == THEME_BUTTON ? v->focus : owner;
    if (owner != THEME_BUTTON)
        v->focus = owner;
    hover_end(v);
    return true;
}
void menu_close(View *v) {
    if (menu_shown(v))
        im_menu_close(&v->menus.menu);
}

static im_rect moved(im_rect r, im_fixed x, im_fixed y) {
    return (im_rect){r.left + x, r.top + y, r.right + x, r.bottom + y};
}
static bool inside(im_rect r, im_fixed x, im_fixed y) {
    return x >= r.left && x < r.right && y >= r.top && y < r.bottom;
}
/* What was chosen, or the calendar for the date of the day's entry. */
static Command choose(View *v, bool date) {
    Menus *m = &v->menus;
    int i = m->chosen;
    Command c = m->sends[i];
    m->chosen = -1;
    if (c == PICK_DAY) { // the date may have gone, or be another than the one that was pressed
        if (!day_entry(v, i) || (!date && ordinal(m->shown) != ordinal(m->held))) {
            im_menu_restore_selection(&m->menu);
            return NONE;
        }
        v->picked_day = m->shown;
    }
    if (date)
        return calendar_open(v) ? NONE : MENU_FAILED;
    if (c == SETTING) {
        v->setting = SET_THEME;
        v->setting_to = (unsigned)m->levels[i];
    } else
        v->picked_level = m->levels[i];
    menu_leave(v, m->menu.keyboard);
    return c;
}
static Command keys(View *v, const im_input_event *in) {
    Menus *m = &v->menus;
    bool day = m->menu.focus < m->menu.count && m->sends[m->menu.focus] == PICK_DAY;
    if (in->kind == IM_INPUT_KEY_DOWN && (in->key == LEFT || in->key == RIGHT)) {
        if (in->key == RIGHT && day) {
            m->chosen = (int)m->menu.focus;
            return choose(v, true);
        }
        if (m->owner == THEME_BUTTON)
            return NONE;
        return menu_open(v, m->owner == MORE ? DIFFICULTY : MORE, false, true) ? NONE : MENU_FAILED;
    }
    if (in->kind == IM_INPUT_KEY_DOWN && !in->key_repeat)
        m->held = m->shown;
    im_menu_input(&m->menu, in, v->scale);
    if (m->chosen >= 0)
        return choose(v, false);
    if (m->dismissed && !m->bar)
        menu_leave(v, true);
    else if (m->dismissed)
        menu_close(v); // as in Windows, the focus stays on the menu's button until Escape or Alt
    return NONE;
}
static Command pointer(View *v, const im_event *e, im_input_event *in) {
    Menus *m = &v->menus;
    in->dev_x -= scaled(m->box.left, v->scale);
    in->dev_y -= scaled(m->box.top, v->scale);
    im_fixed x = (im_fixed)((int64_t)in->dev_x * IM_ONE / v->scale);
    im_fixed y = (im_fixed)((int64_t)in->dev_y * IM_ONE / v->scale);
    bool down = in->kind == IM_INPUT_POINTER_DOWN || in->kind == IM_INPUT_SECONDARY_DOWN;
    if (down && !m->menu.captured &&
        !inside((im_rect){0, 0, m->menu.layout.width, m->menu.layout.height}, x, y)) {
        menu_leave(v, false);
        m->swallow = true;
        m->contact = e->pointer_id;
        m->device = in->device;
        return NONE;
    }
    if (down && !m->menu.captured)
        m->held = m->shown;
    im_menu_input(&m->menu, in, v->scale);
    if (m->chosen < 0)
        return NONE;
    im_rect date = m->rows[m->chosen].hint;
    bool beside = date.top < m->rows[m->chosen].label.bottom;
    return choose(v, m->sends[m->chosen] == PICK_DAY && x >= date.left - DIP(GAP) &&
                         (beside || y + m->menu.offset >= date.top));
}

/* Alt alone gives the two buttons the focus and takes it away, as in Windows' own menus. */
static bool bar(View *v, const im_event *e, Command *out) {
    Menus *m = &v->menus;
    if (v->focus != DIFFICULTY && v->focus != MORE)
        m->bar = false;
    if (e->kind == IM_KEY_DOWN && e->key == ALT) {
        if (!e->key_repeat)
            m->alone = !v->pressed && !(e->mods & (IM_MOD_CTRL | IM_MOD_SHIFT));
        return false;
    }
    if (e->kind == IM_KEY_UP && e->key == ALT) {
        bool alone = m->alone;
        m->alone = false;
        if (!alone)
            return false;
        if (m->bar) {
            menu_leave(v, true);
            return true;
        }
        m->bar = v->keyboard = true;
        v->grid_keyboard = false;
        m->back = v->focus;
        v->focus = DIFFICULTY;
        return true;
    }
    if (e->kind != IM_POINTER_MOVE && e->kind != IM_POINTER_LEAVE)
        m->alone = false;
    if (e->kind == IM_POINTER_DOWN || e->kind == IM_TOUCH_DOWN || e->kind == IM_WINDOW_FOCUS_LOST)
        m->bar = false;
    if (!m->bar || e->kind != IM_KEY_DOWN || (e->mods & (IM_MOD_ALT | IM_MOD_CTRL)))
        return false;
    if (e->key == LEFT || e->key == RIGHT)
        v->focus = v->focus == MORE ? DIFFICULTY : MORE;
    else if (e->key == DOWN)
        *out = menu_open(v, v->focus, false, true) ? NONE : MENU_FAILED;
    else if (e->key == ESCAPE)
        menu_leave(v, true);
    else
        return false;
    return true;
}

/* The events of a menu, of its calendar and of Alt. True when the page has no part in the event. */
bool menu_event(View *v, const im_event *e, Command *out) {
    Menus *m = &v->menus;
    *out = NONE;
    im_input_event in;
    bool known = im_win_event_to_menu_input(e, &in);
    in.timestamp_ms = v->now_ms;
    bool left = known && in.kind == IM_INPUT_POINTER_LEAVE;
    bool points = known && (left || in.kind <= IM_INPUT_POINTER_WHEEL || in.kind == IM_INPUT_SECONDARY_DOWN ||
                            in.kind == IM_INPUT_SECONDARY_UP);
    if (m->swallow && points && !left && in.device == m->device && e->pointer_id == m->contact) {
        if (in.kind != IM_INPUT_POINTER_MOVE)
            m->swallow = false;
        if (in.kind != IM_INPUT_POINTER_DOWN && in.kind != IM_INPUT_SECONDARY_DOWN)
            return true;
    }
    if (!menu_shown(v) && !v->calendar.open)
        return !question_shown(v) && bar(v, e, out);
    m->alone = false;
    if (e->kind == IM_WINDOW_FOCUS_LOST || (e->kind == IM_WINDOW_ACTIVE_CHANGED && !e->active) ||
        e->kind == IM_WINDOW_MINIMIZED_CHANGED || e->kind == IM_SESSION_LOCK_CHANGED ||
        e->kind == IM_DPI_CHANGED) {
        menu_leave(v, v->calendar.open ? v->calendar.keyboard : m->menu.keyboard);
        return false;
    }
    if (points)
        *out = v->calendar.open ? calendar_pointer(v, e, &in) : pointer(v, e, &in);
    else if (known &&
             (in.kind == IM_INPUT_KEY_DOWN || in.kind == IM_INPUT_KEY_UP || in.kind == IM_INPUT_TEXT)) {
        bool alt = (e->mods & IM_MOD_ALT) && e->key != ALT;
        if (alt) // Alt with a key is Windows'
            return false;
        *out = v->calendar.open ? calendar_keys(v, &in) : keys(v, &in);
    } else
        return false;
    return true;
}
/* The next moment a menu has something to do, or 0. */
uint32_t menu_frame(const View *v) {
    const im_menu *m = &v->menus.menu;
    if (!m->open || !m->edge)
        return 0;
    return m->due > v->now_ms ? m->due - v->now_ms : 1;
}

/* The parts of the open menu as the design names them, for the drawing and for the check against it. */
int menu_elements(const View *v, Element *out) {
    const Menus *m = &v->menus;
    if (!menu_shown(v))
        return 0;
    int n = 0;
    out[n++] = (Element){.name = "fly", .box = m->box, .radius = 8, .ink = PRIMARY, .fill = FLYOUT};
    for (size_t i = 0; i < m->menu.count; i++) {
        const im_menu_item *item = &m->items[i];
        const im_menu_row *r = &m->rows[i];
        if (item->kind == IM_MENU_SEPARATOR)
            continue;
        im_fixed x = m->box.left, y = m->box.top - m->menu.offset;
        Role ink = item->disabled ? DISABLED : PRIMARY;
        out[n++] = (Element){.name = "button",
                             .box = moved(r->bounds, x, y),
                             .radius = 4,
                             .ink = ink,
                             .fill = ROLE_COUNT,
                             .button = (Command)m->sends[i]};
        if (item->icon)
            out[n++] = (Element){.name = "symbol",
                                 .box = moved(r->icon, x, y),
                                 .icon = item->icon,
                                 .ink = ink,
                                 .fill = ROLE_COUNT};
        out[n++] = (Element){.name = item->label,
                             .box = moved(r->label, x, y),
                             .size = body.size,
                             .face = body.face,
                             .ink = ink,
                             .fill = ROLE_COUNT};
        if (item->hint && *item->hint)
            out[n++] = (Element){.name = item->hint,
                                 .box = moved(r->hint, x, y),
                                 .size = small.size,
                                 .face = small.face,
                                 .ink = item->disabled ? DISABLED : SECONDARY,
                                 .fill = ROLE_COUNT};
    }
    return n;
}
/* One line at a text size in 16.16 DIPs, in the middle of its box's height. */
bool element_text(const View *v, im_surface *s, const Element *e, im_fixed size, uint32_t ink) {
    const im_font *font = &v->fonts.face[e->face];
    size = scaled(size, s->scale);
    im_fixed x = scaled(e->box.left, s->scale);
    im_fixed y = text_foot(font, size, scaled(e->box.top, s->scale), scaled(e->box.bottom, s->scale));
    for (const char *p = e->name; *p; p += utf8_length(p)) {
        uint32_t c;
        im_utf8_decode(p, im_length(p), &c);
        if (!im_font_draw_glyph(s, v->allocator, font, im_font_glyph_index(font, c), x, y, size, ink))
            return false;
        x += text_step(font, p, size, false);
    }
    return true;
}
void flyout_draw(im_surface *s, const Style *style, im_rect box) {
    im_rect b = device_box(box, s->scale);
    im_fixed r = 8 * s->scale, edge = s->scale < IM_ONE ? IM_ONE : rounded(s->scale);
    im_radii radii = {r, r, r, r}, outer = {r + edge, r + edge, r + edge, r + edge};
    if (style->palette.theme != IM_CONTRAST)
        shadow_draw(s, b, r, 8 * s->scale, 8 * s->scale, menu_shadow);
    im_fill_argb(s, (im_rect){b.left - edge, b.top - edge, b.right + edge, b.bottom + edge}, outer,
                 style->colour[FLYOUT_STROKE]);
    // The SDK's acrylic in a window tints and does not blur, so the page would show through: a plain fill.
    im_fill_argb(s, b, radii, opaque(style->colour[FLYOUT]));
}
static bool arrow(View *v, im_surface *s, const Style *style, bool down) {
    im_rect b = v->menus.box;
    b.left += DIP(EDGE);
    b.right -= DIP(EDGE);
    if (down)
        b.top = b.bottom - DIP(EDGE + 16);
    else
        b.bottom = b.top + DIP(EDGE + 16);
    b.top += down ? 0 : DIP(EDGE);
    b.bottom -= down ? DIP(EDGE) : 0;
    im_fill_argb(s, device_box(b, s->scale), (im_radii){0}, opaque(style->colour[FLYOUT]));
    im_fixed mid = (b.left + b.right) / 2;
    b.left = mid - DIP(8);
    b.right = mid + DIP(8);
    return im_icon_draw(s, v->allocator, down ? IM_ICON_CHEVRON_DOWN_SMALL : IM_ICON_CHEVRON_UP_SMALL,
                        IM_ICON_REGULAR, b, style->colour[PRIMARY], style->colour[PRIMARY], false);
}
bool menu_step(View *v) {
    Menus *m = &v->menus;
    if (question_shown(v) && !question_place(v))
        return false;
    if (v->calendar.open)
        calendar_place(v);
    if (!menu_shown(v))
        return true;
    im_menu_tick(&m->menu, m->menu.generation, v->now_ms);
    if (!place(v, m->menu.options.touch))
        return false;
    im_fixed limit = m->menu.layout.extent - m->menu.layout.height;
    if (m->menu.offset > limit)
        m->menu.offset = limit;
    return true;
}
bool menu_draw(View *v, im_surface *s, const Style *style) {
    Menus *m = &v->menus;
    if (!menu_shown(v))
        return !v->calendar.open || calendar_draw(v, s, style);
    im_fixed limit = m->menu.layout.extent - m->menu.layout.height;
    flyout_draw(s, style, m->box);
    im_rect view = moved(m->menu.layout.viewport, m->box.left, m->box.top);
    if (!im_layer_push_clip_rect(s->layers, device_box(view, s->scale)))
        return false;
    bool ok = true;
    im_button_state states[MENU_ROWS];
    for (size_t i = 0; i < m->menu.count && ok; i++) {
        im_rect r = device_box(moved(m->rows[i].bounds, m->box.left, m->box.top - m->menu.offset), s->scale);
        if (m->items[i].kind == IM_MENU_SEPARATOR) {
            if (r.bottom <= r.top)
                r.bottom = r.top + IM_ONE;
            im_fill_argb(s, r, (im_radii){0}, style->colour[DIVIDER]);
            continue;
        }
        bool held = m->menu.pressed == i && (m->menu.pressed_key || m->menu.hover == i);
        im_button_state state = m->items[i].disabled ? IM_DISABLED
                                : held               ? IM_PRESSED
                                : m->menu.hover == i ? IM_HOVER
                                                     : IM_REST;
        im_draw_button(s, r, IM_BUTTON_SUBTLE, state);
        states[i] = state;
        if (m->menu.keyboard && m->menu.focus == i && v->active) {
            im_rect f = moved(m->rows[i].bounds, m->box.left, m->box.top - m->menu.offset);
            im_node focus = {.kind = IM_ELEM_BUTTON,
                             .absolute_rect = f,
                             .use_system_focus_visuals = true,
                             .focus_state = IM_FOCUS_KEYBOARD,
                             .focus_visual_primary_thickness = {DIP(2), DIP(2), DIP(2), DIP(2)}};
            ok = im_input_draw_focus_visual(s, &focus);
        }
    }
    Element parts[MENU_NODES + 1];
    int n = menu_elements(v, parts);
    for (int i = 1, row = -1; i < n && ok; i++) {
        const Element *e = &parts[i];
        if (e->button) // the first of each row
            do
                row++;
            while (m->items[row].kind == IM_MENU_SEPARATOR);
        uint32_t ink = button_ink(style, states[row], style->colour[e->ink]);
        im_surface pixel = *s;
        pixel.scale = IM_ONE; // the approved symbols use the 20 grid in a pixel-aligned box
        if (e->icon)
            ok = im_icon_draw_grid(&pixel, v->allocator, e->icon, IM_ICON_REGULAR, IM_ICON_GRID_20,
                                   symbol_box(e->box, s->scale), ink, style->colour[CYAN], false);
        else if (e->size == body.size && e->box.bottom - e->box.top > grown(v, body.line_height))
            ok = text_lines(v, s, e->name, &body, text_box(e->box, s->scale), ink) >= 0;
        else if (e->size)
            ok = element_text(v, s, e, grown(v, e->size), ink);
    }
    if (ok && m->menu.offset > 0)
        ok = arrow(v, s, style, false);
    if (ok && m->menu.offset < limit)
        ok = arrow(v, s, style, true);
    im_layer_pop_clip(s->layers);
    return ok;
}

bool window_event(View *v, const im_event *e, Command *out) {
    if ((e->kind == IM_TOUCH_DOWN || e->kind == IM_POINTER_DOWN) && e->pointer_kind == IM_POINTER_KIND_PEN &&
        !pen_writes(e->pointer_valid_mask, e->pen_flags)) {
        *out = NONE;
        return true;
    }
    // The menu of the theme lies over the dialog, and has the rest of the press that closed it.
    if (question_shown(v) && (menu_shown(v) || v->menus.swallow) && menu_event(v, e, out))
        return true;
    if (question_event(v, e, out) || (!question_shown(v) && !v->game->paused && menu_event(v, e, out)))
        return true;
    bool key = e->kind == IM_KEY_DOWN || e->kind == IM_KEY_UP;
    if (e->kind == IM_TEXT_INPUT || (key && question_shown(v)))
        return false; // no text is typed here, and Windows opens its menu for the one of Alt+Space
    if (key && (e->key == ALT || (e->mods & IM_MOD_ALT)) && (e->kind == IM_KEY_DOWN || e->key != v->key))
        return false;
    im_pointer_kind device = v->device;
    if (page_event(v, e))
        return true;
    *out = handle(v, e);
    if (*out == DIFFICULTY || *out == MORE) {
        bool touch = e->kind != IM_KEY_UP && device == IM_POINTER_KIND_TOUCH;
        *out = menu_open(v, *out, touch, e->kind == IM_KEY_UP) ? NONE : MENU_FAILED;
    }
    return true;
}
