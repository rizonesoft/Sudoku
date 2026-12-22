/* The calendar of the puzzle of the day: Monday first, today filled, the chosen day ringed. */
#include "window.h"
#include <impossible/text.h>

#define DIP(x) ((x) * IM_ONE)
enum { WIDTH = 296, HEIGHT = 326, BACK = 0, ON = 1, FIRST = 2, CELLS = FIRST + 42 };
static const char *const month_names[] = {"January",   "February", "March",    "April",
                                          "May",       "June",     "July",     "August",
                                          "September", "October",  "November", "December"};
static const char *const week[] = {"Monday", "Tuesday",  "Wednesday", "Thursday",
                                   "Friday", "Saturday", "Sunday"};

static int month_length(int year, int month) {
    int d = 31;
    while (!ordinal((Date){year, month, d}))
        d--;
    return d;
}
/* The day of an ordinal, or no date outside the years the engine knows. */
Date civil(uint32_t n) {
    Date d = {(int)(n / 366) + 1, 1, 1};
    if (!n || n > ordinal((Date){9999, 12, 31}))
        return (Date){0};
    while (d.year < 9999 && ordinal((Date){d.year + 1, 1, 1}) <= n)
        d.year++;
    while (d.month < 12 && ordinal((Date){d.year, d.month + 1, 1}) <= n)
        d.month++;
    d.day = (int)(n - ordinal(d)) + 1;
    return d;
}
/* The day of one of the 42 squares, which may be of the month before or after. */
Date calendar_day(const Calendar *c, int square) {
    uint32_t first = ordinal((Date){c->year, c->month, 1});
    int64_t n = (int64_t)first - (first - 1) % 7 + square;
    return n < 1 ? (Date){0} : civil((uint32_t)n);
}
/* "Tuesday 22 December 2026" */
void calendar_name(Date d, char out[32]) {
    char *s = out;
    for (const char *p = week[(ordinal(d) - 1) % 7]; *p;)
        *s++ = *p++;
    *s++ = ' ';
    s = clock_number(s, d.day, 1);
    *s++ = ' ';
    for (const char *p = month_names[d.month - 1]; *p;)
        *s++ = *p++;
    *s++ = ' ';
    clock_number(s, d.year, 1);
}

static bool read_day(View *v) {
    Calendar *c = &v->calendar;
    Date now = {0};
    if (!v->menus.today || !v->menus.today(&now) || !ordinal(now)) {
        menu_leave(v, c->keyboard);
        return false;
    }
    c->today = now;
    c->chosen = ordinal(v->day) && ordinal(v->day) <= ordinal(now) ? v->day : (Date){0};
    return true;
}
static void look_at(Calendar *c, uint32_t n) {
    uint32_t last = ordinal(c->today);
    c->focus = civil(n < 1 ? 1 : n > last ? last : n);
    c->year = c->focus.year;
    c->month = c->focus.month;
}
/* A clock that was set back takes the days after it away, also the one that has the focus. */
void calendar_refresh(View *v) {
    if (read_day(v) && ordinal(v->calendar.focus) > ordinal(v->calendar.today))
        look_at(&v->calendar, ordinal(v->calendar.focus));
}
static bool can_turn(const Calendar *c, int by) {
    return by < 0 ? c->year > 1 || c->month > 1
                  : c->year < c->today.year || (c->year == c->today.year && c->month < c->today.month);
}
static void turn(Calendar *c, int by) {
    if (!can_turn(c, by))
        return;
    int month = c->month - 1 + by, year = c->year + (month < 0 ? -1 : month > 11);
    month = (month + 12) % 12 + 1;
    int day = c->focus.day, most = month_length(year, month);
    look_at(c, ordinal((Date){year, month, day < most ? day : most}));
}

bool calendar_open(View *v) {
    Calendar *c = &v->calendar;
    im_fixed left = v->menus.box.left, top = v->menus.box.top;
    bool keyboard = v->menus.menu.keyboard;
    menu_close(v);
    *c = (Calendar){.hover = -1, .pressed = -1, .keyboard = keyboard};
    c->open = true;
    if (!read_day(v))
        return true;
    look_at(c, ordinal(c->chosen.day ? c->chosen : c->today));
    if (left > v->client_width - DIP(WIDTH + 4))
        left = v->client_width - DIP(WIDTH + 4);
    if (top > v->client_height - DIP(HEIGHT + 4))
        top = v->client_height - DIP(HEIGHT + 4);
    left = left < DIP(4) ? DIP(4) : left;
    top = top < DIP(4) ? DIP(4) : top;
    c->box = (im_rect){left, top, left + DIP(WIDTH), top + DIP(HEIGHT)};
    return true;
}
void calendar_close(View *v) { v->calendar.open = false; }

/* The two buttons of 36 at the right of the head, then seven columns of a seventh under it. */
im_rect calendar_box(const Calendar *c, int part) {
    im_fixed x = c->box.left, y = c->box.top;
    if (part < FIRST) {
        x += DIP(WIDTH - 8 - 36 * (2 - part));
        return (im_rect){x, y + DIP(8), x + DIP(36), y + DIP(44)};
    }
    int k = part - FIRST;
    im_fixed column = DIP(WIDTH - 16) / 7;
    x += DIP(8) + k % 7 * column;
    y += DIP(4 + 44 + 30 + k / 7 * 40);
    return (im_rect){x, y, x + DIP(40), y + DIP(40)};
}
bool calendar_enabled(const Calendar *c, int part) {
    if (part < FIRST)
        return can_turn(c, part == BACK ? -1 : 1);
    uint32_t n = ordinal(calendar_day(c, part - FIRST));
    return n && n <= ordinal(c->today);
}
static int hit(const View *v, const im_input_event *in) {
    const Calendar *c = &v->calendar;
    int64_t x = (int64_t)in->dev_x * IM_ONE / v->scale, y = (int64_t)in->dev_y * IM_ONE / v->scale;
    for (int i = 0; i < CELLS; i++) {
        im_rect b = calendar_box(c, i);
        if (x >= b.left && x < b.right && y >= b.top && y < b.bottom)
            return calendar_enabled(c, i) ? i : -1;
    }
    return x >= c->box.left && x < c->box.right && y >= c->box.top && y < c->box.bottom ? -1 : -2;
}
/* Today can have changed since the calendar was drawn, so the day is held against the clock again. */
static Command choose(View *v, Date day) {
    Calendar *c = &v->calendar;
    calendar_refresh(v);
    if (!c->open || !ordinal(day) || ordinal(day) > ordinal(c->today))
        return NONE;
    v->picked_day = day;
    menu_leave(v, c->keyboard);
    return PICK_DAY;
}
Command calendar_pointer(View *v, const im_event *e, const im_input_event *in) {
    Calendar *c = &v->calendar;
    bool down = in->kind == IM_INPUT_POINTER_DOWN || in->kind == IM_INPUT_SECONDARY_DOWN;
    int at = hit(v, in);
    if (in->kind == IM_INPUT_POINTER_LEAVE ||
        (c->held && (e->pointer_id != c->contact || in->device != c->device)))
        c->hover = c->held ? c->hover : -1;
    else if (down && at == -2) {
        menu_leave(v, false);
        v->menus.swallow = true;
        v->menus.contact = e->pointer_id;
        v->menus.device = in->device;
    } else if (in->kind == IM_INPUT_POINTER_DOWN) {
        c->held = true;
        c->contact = e->pointer_id;
        c->device = in->device;
        c->pressed = c->hover = at;
        c->keyboard = false;
    } else if (in->kind == IM_INPUT_POINTER_MOVE)
        c->hover = in->device == IM_DEVICE_TOUCH && !c->held ? -1 : at;
    else if (in->kind == IM_INPUT_POINTER_CANCEL)
        c->held = false, c->pressed = c->hover = -1;
    else if (in->kind == IM_INPUT_POINTER_WHEEL && !c->held)
        turn(c, in->wheel_dy > 0 ? -1 : 1);
    else if (in->kind == IM_INPUT_POINTER_UP && c->held) {
        int pressed = c->pressed;
        c->held = false;
        c->pressed = -1;
        c->hover = in->device == IM_DEVICE_TOUCH ? -1 : at;
        if (pressed < 0 || pressed != at)
            return NONE;
        if (at >= FIRST)
            return choose(v, calendar_day(c, at - FIRST));
        turn(c, at == BACK ? -1 : 1);
    }
    return NONE;
}
Command calendar_keys(View *v, const im_input_event *in) {
    Calendar *c = &v->calendar;
    if (in->kind != IM_INPUT_KEY_DOWN)
        return NONE;
    if (in->key == 0x1b) { // back to the entry it came from
        calendar_close(v);
        if (!menu_open(v, DIFFICULTY, false, true))
            return MENU_FAILED;
        for (size_t i = 0; i < v->menus.menu.count; i++)
            if (v->menus.sends[i] == PICK_DAY && !v->menus.items[i].disabled)
                v->menus.menu.focus = i;
        return NONE;
    }
    uint32_t was = ordinal(c->focus);
    c->keyboard = true;
    calendar_refresh(v);
    if (!c->open || ordinal(c->focus) != was) // the day that the key was for is no longer there
        return NONE;
    uint32_t n = ordinal(c->focus), at = (n - 1) % 7;
    switch (in->key) {
    case 0x25: // Left, Up, Right, Down
        look_at(c, n - 1);
        break;
    case 0x26:
        look_at(c, n > 7 ? n - 7 : 1);
        break;
    case 0x27:
        look_at(c, n + 1);
        break;
    case 0x28:
        look_at(c, n + 7);
        break;
    case 0x21: // Page Up, Page Down
        turn(c, -1);
        break;
    case 0x22:
        turn(c, 1);
        break;
    case 0x24: // Home, End
        look_at(c, n - at);
        break;
    case 0x23:
        look_at(c, n + 6 - at);
        break;
    case 13:
    case 32:
        return in->key_repeat ? NONE : choose(v, c->focus);
    default:
        break;
    }
    return NONE;
}

static bool centred(const View *v, im_surface *s, const char *text, Face face, int size, im_rect b,
                    uint32_t ink) {
    const im_font *font = &v->fonts.face[face];
    Element e = {.name = text, .size = size, .face = face, .box = b};
    im_fixed w = 0;
    for (const char *p = text; *p; p += utf8_length(p))
        w += text_step(font, p, DIP(size), false);
    e.box.left = (b.left + b.right - w) / 2;
    return element_text(v, s, &e, DIP(size), ink);
}
bool calendar_draw(View *v, im_surface *s, const Style *style) {
    Calendar *c = &v->calendar;
    flyout_draw(s, style, c->box);
    char text[32];
    char *end = text;
    for (const char *p = month_names[c->month - 1]; *p;)
        *end++ = *p++;
    *end++ = ' ';
    clock_number(end, c->year, 1);
    im_fixed x = c->box.left, y = c->box.top;
    Element head = {.name = text, .face = SEMIBOLD, .size = 14};
    head.box = (im_rect){x + DIP(16), y + DIP(4), x + DIP(200), y + DIP(48)};
    if (!element_text(v, s, &head, DIP(14), style->colour[PRIMARY]))
        return false;
    for (int i = 0; i < 7; i++) {
        im_rect b = calendar_box(c, FIRST + i);
        char two[3] = {week[i][0], week[i][1], 0};
        b.bottom = b.top;
        b.top -= DIP(30);
        if (!centred(v, s, two, SEMIBOLD, 12, b, style->colour[PRIMARY]))
            return false;
    }
    for (int i = 0; i < CELLS; i++) {
        im_rect b = calendar_box(c, i), px = device_box(b, s->scale);
        bool enabled = calendar_enabled(c, i), held = c->pressed == i && c->hover == i;
        im_fixed r = (i < FIRST ? 4 : 20) * s->scale;
        im_radii radii = {r, r, r, r};
        Date d = i < FIRST ? (Date){0} : calendar_day(c, i - FIRST);
        if (i >= FIRST && !d.day)
            continue;
        bool today = i >= FIRST && ordinal(d) == ordinal(c->today);
        uint32_t ink = style->colour[!enabled                            ? DISABLED
                                     : i >= FIRST && d.month != c->month ? SECONDARY
                                                                         : PRIMARY];
        if (today) {
            im_fill_argb(s, px, radii, style->colour[CYAN]);
            ink = style->colour[SWITCH_KNOB];
        } else if (enabled && (c->hover == i || held))
            im_fill_argb(s, px, radii, style->colour[held ? SUBTLE_TERTIARY : SUBTLE_SECONDARY]);
        if (i >= FIRST && c->chosen.day && ordinal(d) == ordinal(c->chosen)) {
            im_stroke_argb(s, px, radii, s->scale, style->colour[CYAN]);
            ink = today ? ink : style->colour[CYAN];
        }
        if (i < FIRST) {
            im_fixed mx = (b.left + b.right) / 2, my = (b.top + b.bottom) / 2;
            im_surface pixel = *s;
            pixel.scale = IM_ONE;
            im_rect at = device_box((im_rect){mx - DIP(8), my - DIP(8), mx + DIP(8), my + DIP(8)}, s->scale);
            if (!im_icon_draw_grid(&pixel, v->allocator,
                                   i == BACK ? IM_ICON_CHEVRON_UP_SMALL : IM_ICON_CHEVRON_DOWN_SMALL,
                                   IM_ICON_REGULAR, IM_ICON_GRID_20, at, ink, ink, false))
                return false;
            continue;
        }
        clock_number(text, d.day, 1);
        if (!centred(v, s, text, REGULAR, 14, b, ink))
            return false;
        if (c->keyboard && v->active && ordinal(d) == ordinal(c->focus)) {
            im_node focus = {.kind = IM_ELEM_BUTTON,
                             .absolute_rect = b,
                             .use_system_focus_visuals = true,
                             .focus_state = IM_FOCUS_KEYBOARD,
                             .focus_visual_primary_thickness = {DIP(2), DIP(2), DIP(2), DIP(2)}};
            if (!im_input_draw_focus_visual(s, &focus))
                return false;
        }
    }
    return true;
}
