/* The entries, rectangles, commands and ways to close of the two menus, the calendar and the question. */
#include "window.h"
#include "reading.h"
#include <impossible/text.h>

#define DIP(x) ((x) * IM_ONE)
enum { SHUT = 27, ALT = 0x12, LEFT = 0x25, UP, RIGHT, DOWN };

static View v;
static Game game;
static Date now;
static bool no_date;
static bool today(Date *d) {
    *d = now;
    return !no_date;
}
static const uint8_t *clues(void) {
    static uint8_t grid[81];
    const char *board = "009004012821609040030801000003450078007060400450087900000706050010305284390200700";
    for (int i = 0; i < 81; i++)
        grid[i] = board[i] - '0';
    return grid;
}
static bool reset(void) {
    menu_close(&v);
    calendar_close(&v);
    v.menus.alone = v.menus.bar = v.menus.swallow = v.entering = no_date = false;
    v.keyboard = v.grid_keyboard = false;
    v.text_scale = 100;
    v.client_width = DIP(450);
    v.client_height = DIP(656);
    v.focus = NONE;
    v.title = 0;
    v.day = (Date){0};
    now = (Date){2026, 12, 17};
    bool ok = game_init(&game, clues()) == SOLVE_UNIQUE;
    layout(&v);
    return ok;
}
static Command key(int k) {
    Command c;
    window_event(&v, &(im_event){.kind = IM_KEY_DOWN, .key = k}, &c);
    if (c)
        return c;
    window_event(&v, &(im_event){.kind = IM_KEY_UP, .key = k}, &c);
    return c;
}
/* 0 mouse, 1 touch, 2 pen */
static im_event contact(int device, im_fixed x, im_fixed y, bool down) {
    return (im_event){.kind = device == 1 ? (down ? IM_TOUCH_DOWN : IM_TOUCH_UP)
                              : device    ? (down ? IM_TOUCH_DOWN : IM_TOUCH_UP)
                                          : (down ? IM_POINTER_DOWN : IM_POINTER_UP),
                      .pointer_kind = device == 1 ? IM_POINTER_KIND_TOUCH
                                      : device    ? IM_POINTER_KIND_PEN
                                                  : IM_POINTER_KIND_MOUSE,
                      .mouse_button = device ? 0 : IM_MOUSE_BUTTON_PRIMARY,
                      .pointer_id = device ? 7 : 0,
                      .x = x / IM_ONE,
                      .y = y / IM_ONE};
}
static Command press(int device, im_rect b) {
    Command c;
    im_fixed x = (b.left + b.right) / 2, y = (b.top + b.bottom) / 2;
    im_event e = contact(device, x, y, true);
    window_event(&v, &e, &c);
    if (c)
        return MENU_FAILED;
    e = contact(device, x, y, false);
    window_event(&v, &e, &c);
    return c;
}
static im_rect shown(size_t row, bool hint) {
    im_rect r = hint ? v.menus.rows[row].hint : v.menus.rows[row].bounds;
    im_fixed x = v.menus.box.left, y = v.menus.box.top - v.menus.menu.offset;
    return (im_rect){r.left + x, r.top + y, r.right + x, r.bottom + y};
}
static im_rect button_box(Command c) {
    for (int i = 0; i < v.count; i++)
        if (v.nodes[i].button == c)
            return v.nodes[i].box;
    return (im_rect){0};
}

/* Tops of the entries, and what each says and sends, as the design draws them. */
static const struct {
    Command menu;
    const char *label, *hint;
    int top;
    im_icon_id icon;
    Command sends;
} entries[] = {{DIFFICULTY, "Easy", "singles", 80, IM_ICON_CHECKMARK, PICK_LEVEL},
               {DIFFICULTY, "Medium", "pairs", 114, IM_ICON_NONE, PICK_LEVEL},
               {DIFFICULTY, "Hard", "pointing, boxes", 148, IM_ICON_NONE, PICK_LEVEL},
               {DIFFICULTY, "Expert", "wings, fish", 182, IM_ICON_NONE, PICK_LEVEL},
               {DIFFICULTY, "Master", "chains", 216, IM_ICON_NONE, PICK_LEVEL},
               {DIFFICULTY, NULL, NULL, 252, IM_ICON_NONE, NONE},
               {DIFFICULTY, "Puzzle of the day", "17 Dec", 257, IM_ICON_CALENDAR, PICK_DAY},
               {DIFFICULTY, "Enter your own…", NULL, 291, IM_ICON_EDIT, PICK_OWN},
               {MORE, "Fill in all notes", NULL, 80, IM_ICON_EDIT, FILL_CELLS},
               {MORE, "Colour this square", "C", 114, IM_ICON_COLOR, COLOUR_CELL},
               {MORE, "Start this puzzle again", NULL, 148, IM_ICON_REFRESH, START_AGAIN},
               {MORE, NULL, NULL, 184, IM_ICON_NONE, NONE},
               {MORE, "Statistics", NULL, 189, IM_ICON_LIST, PICK_STATISTICS},
               {MORE, "How to play", NULL, 223, IM_ICON_HELP, PICK_HELP},
               {MORE, "Settings", NULL, 257, IM_ICON_SETTINGS, PICK_SETTINGS}};
enum { ENTRIES = sizeof entries / sizeof entries[0], LEVEL_ROWS = 8 };

static bool drawn_as_designed(void) {
    static const im_rect boxes[] = {{DIP(6), DIP(74), DIP(214), DIP(329)},
                                    {DIP(242), DIP(74), DIP(442), DIP(295)}};
    for (int menu = 0; menu < 2; menu++) {
        if (!reset() || !menu_open(&v, menu ? MORE : DIFFICULTY, false, false) ||
            memcmp(&v.menus.box, &boxes[menu], sizeof(im_rect)) || v.menus.menu.count != (menu ? 7u : 8u))
            return false;
        for (size_t i = 0; i < v.menus.menu.count; i++) {
            int k = (int)i + menu * LEVEL_ROWS;
            const im_menu_item *item = &v.menus.items[i];
            im_rect r = shown(i, false);
            if (!entries[k].label) {
                if (item->kind != IM_MENU_SEPARATOR || r.top != DIP(entries[k].top) ||
                    r.bottom - r.top != IM_ONE)
                    return false;
                continue;
            }
            if (!im_equal(item->label, entries[k].label) || item->icon != entries[k].icon ||
                (entries[k].hint ? !item->hint || !im_equal(item->hint, entries[k].hint)
                                 : item->hint != NULL) ||
                r.top != DIP(entries[k].top) || r.bottom - r.top != DIP(32) ||
                r.left != boxes[menu].left + DIP(4) || r.right != boxes[menu].right - DIP(4))
                return false;
            for (const char *p = item->label; *p; p += utf8_length(p)) { // the font has every letter
                uint32_t c;
                im_utf8_decode(p, im_length(p), &c);
                if (!im_font_glyph_index(&v.fonts.face[REGULAR], c))
                    return false;
            }
        }
    }
    return true;
}
static bool closed(void) { return !menu_shown(&v) && !v.calendar.open; }
/* What has the focus, and whether its ring is to be seen: on a button of the page or on the grid. */
static bool focused(Command c, bool ring) {
    return v.focus == c && v.keyboard == ring && v.grid_keyboard == (ring && !c);
}
static void hold_alt(bool down) {
    Command c;
    window_event(
        &v, &(im_event){.kind = down ? IM_KEY_DOWN : IM_KEY_UP, .key = ALT, .mods = down ? IM_MOD_ALT : 0},
        &c);
}
static void alt(void) {
    hold_alt(true);
    hold_alt(false);
}

/* Every entry by every device sends its own command and value once, and the focus is back where it was: on
   the button that was pressed, or on the grid when Alt took it from there. */
static bool sends(void) {
    for (int device = 0; device < 4; device++)
        for (int k = 0; k < ENTRIES; k++) {
            if (!entries[k].label)
                continue;
            if (!reset())
                return false;
            game.board.selected = 0;
            if (game_edit(&game, PLACE, 6, 0) != CHANGED) // so that it can start again
                return false;
            layout(&v);
            int row = k < LEVEL_ROWS ? k : k - LEVEL_ROWS;
            v.picked_level = -1;
            Command c;
            if (device < 3) {
                if (press(device, button_box(entries[k].menu)) || !menu_shown(&v) ||
                    v.menus.owner != (int)entries[k].menu)
                    return false;
                im_rect r = shown(row, false);
                r.right = r.left + DIP(60);
                if (r.bottom - r.top != DIP(device == 1 ? 40 : 32))
                    return false;
                c = press(device, r);
            } else {
                alt();
                if (v.focus != DIFFICULTY || (entries[k].menu == MORE && (key(RIGHT) || v.focus != MORE)) ||
                    key(DOWN) || !menu_shown(&v))
                    return false;
                for (int i = 0; i < row; i++)
                    if (v.menus.items[i].kind != IM_MENU_SEPARATOR && key(DOWN))
                        return false;
                c = key(k % 2 ? 13 : 32);
            }
            if (c != entries[k].sends || !closed() || v.pressed || v.menus.bar ||
                !focused(device < 3 ? entries[k].menu : NONE, device == 3) ||
                (c == PICK_LEVEL && v.picked_level != row) ||
                (c == PICK_DAY && ordinal(v.picked_day) != ordinal(now)))
                return false;
        }
    return true;
}
static bool off(Command menu, Command sends) {
    layout(&v);
    if (!menu_open(&v, menu, false, false))
        return false;
    for (size_t i = 0; i < v.menus.menu.count; i++)
        if (v.menus.sends[i] == (int)sends && v.menus.items[i].kind != IM_MENU_SEPARATOR)
            return v.menus.items[i].disabled && !press(0, shown(i, false)) && menu_shown(&v);
    return false;
}
static bool states(void) {
    // An untouched puzzle has nothing to start again. Undone moves can be redone, so that one has.
    if (!reset() || !off(MORE, START_AGAIN) || off(MORE, FILL_CELLS) || off(MORE, COLOUR_CELL))
        return false;
    game.board.selected = 0;
    if (game_edit(&game, COLOUR, 0, 0) != CHANGED || off(MORE, START_AGAIN) ||
        game_edit(&game, UNDO, 0, 0) != CHANGED || off(MORE, START_AGAIN))
        return false;
    if (!reset() || (game.hint_used = 1, off(MORE, START_AGAIN))) // a hint alone can be started again without
        return false;
    game.board.selected = 0;
    if (!reset() || game_edit(&game, COLOUR, 0, 0) != CHANGED || (v.entering = true, !off(MORE, START_AGAIN)))
        return false;
    if (!reset() || (v.entering = true, !off(MORE, FILL_CELLS)) || !off(MORE, COLOUR_CELL) ||
        !off(MORE, START_AGAIN))
        return false;
    if (!reset() || (game.paused = 1, !off(MORE, FILL_CELLS)) || !off(MORE, COLOUR_CELL))
        return false;
    if (!reset())
        return false;
    memcpy(game.board.grid, game.answer, 81);
    game.board.solved = 1;
    if (!off(MORE, FILL_CELLS) || off(MORE, START_AGAIN))
        return false;
    // Without a date there is no puzzle of the day, also when it goes away behind the open menu.
    if (!reset() || (no_date = true, !off(DIFFICULTY, PICK_DAY)) || v.menus.day[0])
        return false;
    if (!reset() || !menu_open(&v, DIFFICULTY, false, false) || (no_date = true, press(0, shown(6, false))) ||
        !menu_shown(&v) || !v.menus.items[6].disabled)
        return false;
    // The check mark stands on this puzzle's level, and on none for the day's or one's own.
    for (int title = 0; title < LEVELS + 2; title++) {
        if (!reset())
            return false;
        v.title = title;
        if (!menu_open(&v, DIFFICULTY, false, false))
            return false;
        for (int i = 0; i < LEVELS; i++)
            if ((v.menus.items[i].icon == IM_ICON_CHECKMARK) != (i == title))
                return false;
    }
    return true;
}

static bool closes(void) {
    static Position before;
    static const im_event ends[] = {{.kind = IM_WINDOW_FOCUS_LOST},
                                    {.kind = IM_WINDOW_ACTIVE_CHANGED},
                                    {.kind = IM_WINDOW_MINIMIZED_CHANGED},
                                    {.kind = IM_DPI_CHANGED},
                                    {.kind = IM_SESSION_LOCK_CHANGED}};
    Command c;
    if (!reset())
        return false;
    before = game.board;
    for (unsigned i = 0; i < sizeof ends / sizeof ends[0]; i++) {
        if (!menu_open(&v, MORE, false, true))
            return false;
        window_event(&v, &ends[i], &c);
        if (c || !closed())
            return false;
    }
    window_event(&v, &(im_event){.kind = IM_WINDOW_ACTIVE_CHANGED, .active = true}, &c);
    // A press outside closes and does nothing else: over a square, a digit, the other button and its own.
    im_rect square = {DIP(300), DIP(400), DIP(310), DIP(410)};
    for (int device = 0; device < 3; device++) {
        const im_rect outside[] = {square, button_box(MORE), button_box(DIFFICULTY), v.digits};
        for (int i = 0; i < 4; i++) {
            if (!menu_open(&v, DIFFICULTY, false, false) || press(device, outside[i]) || !closed() ||
                v.pressed || !focused(DIFFICULTY, false) || memcmp(&before, &game.board, sizeof before))
                return false;
        }
        if (press(device, square) != CELL) // and the next one is the page's
            return false;
    }
    // Its movement lights nothing up, and a press that was held on the page ends when a menu opens.
    im_rect digit = v.digits;
    digit.right = digit.left + DIP(30);
    im_event held = contact(0, DIP(305), DIP(405), true);
    if (!menu_open(&v, DIFFICULTY, false, false))
        return false;
    window_event(&v, &held, &c);
    held = contact(0, digit.left + DIP(15), digit.top + DIP(15), false);
    held.kind = IM_POINTER_MOVE;
    window_event(&v, &held, &c);
    if (!closed() || v.hover)
        return false;
    held.kind = IM_POINTER_UP;
    held.mouse_button = IM_MOUSE_BUTTON_PRIMARY;
    window_event(&v, &held, &c);
    held.kind = IM_POINTER_DOWN;
    window_event(&v, &held, &c);
    if (c || v.pressed != DIGIT_1 || !menu_open(&v, MORE, false, true) || v.pressed)
        return false;
    // Escape gives the button the focus. No key of the page plays behind a menu.
    if (!menu_open(&v, MORE, false, false))
        return false;
    static const int plays[] = {'5', 'N', 'H', 'P', 'C', 46, 'Z', 9};
    for (unsigned i = 0; i < sizeof plays / sizeof plays[0]; i++)
        if (key(plays[i]) || !menu_shown(&v))
            return false;
    if (key(SHUT) || !closed() || !focused(MORE, true) || memcmp(&before, &game.board, sizeof before))
        return false;
    // Left and Right go to the other menu, Down goes round.
    if (!menu_open(&v, MORE, false, true) || key(LEFT) || v.menus.owner != DIFFICULTY || key(LEFT) ||
        v.menus.owner != MORE || key(UP) || v.menus.menu.focus != 6 || key(DOWN) || v.menus.menu.focus == 6)
        return false;
    // Dragged off its entry, nothing is chosen. A second contact has no part in it.
    im_rect r = shown(4, false);
    im_event e = contact(0, r.left + DIP(20), r.top + DIP(10), true);
    window_event(&v, &e, &c);
    im_event other = contact(1, DIP(20), DIP(600), true);
    window_event(&v, &other, &c);
    if (c || !menu_shown(&v))
        return false;
    e = contact(0, r.left + DIP(20), r.top + DIP(44), false);
    window_event(&v, &e, &c);
    if (c || !menu_shown(&v))
        return false;
    // Alt with a key is Windows'. Alt alone gives the buttons the focus and takes it away.
    menu_leave(&v, false);
    v.focus = NONE;
    if (window_event(&v, &(im_event){.kind = IM_KEY_DOWN, .key = ALT, .mods = IM_MOD_ALT}, &c) ||
        window_event(&v, &(im_event){.kind = IM_KEY_DOWN, .key = ' ', .mods = IM_MOD_ALT}, &c) ||
        window_event(&v, &(im_event){.kind = IM_KEY_UP, .key = ALT}, &c) || v.focus)
        return false;
    // The focus goes back to what had it before Alt, the grid or a tool, however the walk ends.
    static const Command before_alt[] = {NONE, TOOL_CHECK};
    for (int from = 0; from < 2; from++)
        for (int end = 0; end < 7; end++) {
            v.focus = before_alt[from];
            v.keyboard = v.grid_keyboard = false;
            alt();
            if (!focused(DIFFICULTY, true) || (end > 1 && (key(DOWN) || !menu_shown(&v))))
                return false;
            c = NONE;
            bool ring = true;
            if (end == 0)
                alt();
            else if (end == 1)
                c = key(SHUT);
            else if (end == 2) { // Escape leaves the menu first and then the two buttons
                if (key(SHUT) || !closed() || !focused(DIFFICULTY, true))
                    return false;
                c = key(SHUT);
            } else if (end == 3) // to the other menu, and an entry of it
                c = key(LEFT) || v.menus.owner != MORE || key(13) != FILL_CELLS;
            else if (end == 4)
                c = key(13) != PICK_LEVEL;
            else if (end == 5) {
                c = press(0, square);
                ring = false;
            } else {
                window_event(&v, &ends[1], &c);
                window_event(&v, &(im_event){.kind = IM_WINDOW_ACTIVE_CHANGED, .active = true}, &c);
            }
            if (c || !closed() || v.menus.bar || !focused(before_alt[from], ring))
                return false;
        }
    // Reached by Tab, the button has it again after an entry, after Escape and after the calendar.
    for (int end = 0; end < 4; end++) {
        v.focus = NONE;
        if (key(9) || !focused(DIFFICULTY, true) || key(end % 2 ? 32 : 13) || !menu_shown(&v))
            return false;
        c = NONE;
        if (end == 0)
            c = key(13) != PICK_LEVEL;
        else if (end == 1)
            c = key(SHUT);
        else {
            for (int i = 0; i < 5; i++)
                key(DOWN);
            c = key(RIGHT);
            if (!v.calendar.open)
                return false;
            if (end == 2)
                c = key(SHUT) || !menu_shown(&v) || key(SHUT);
            else
                c = key(13) != PICK_DAY;
        }
        if (c || !closed() || !focused(DIFFICULTY, true))
            return false;
    }
    return true;
}

static bool days(void) {
    static const struct {
        int year, month, lead, length;
    } months[] = {{2026, 12, 1, 31}, {2026, 2, 6, 28}, {2024, 2, 3, 29},
                  {2026, 6, 0, 30},  {2000, 2, 1, 29}, {1900, 2, 3, 28}};
    for (unsigned i = 0; i < sizeof months / sizeof months[0]; i++) {
        Calendar c = {.year = months[i].year, .month = months[i].month};
        int n = 0;
        for (int k = 0; k < 42; k++) {
            Date d = calendar_day(&c, k);
            if (ordinal(d) != ordinal(calendar_day(&c, 0)) + k ||
                (d.month == c.month) != (k >= months[i].lead && k < months[i].lead + months[i].length))
                return false;
            n += d.month == c.month;
        }
        if (n != months[i].length)
            return false;
    }
    static const uint32_t edges[] = {1, 365, 366, 3652059};
    for (unsigned i = 0; i < 4; i++)
        if (ordinal(civil(edges[i])) != edges[i])
            return false;
    char name[32];
    calendar_name((Date){2026, 12, 22}, name);
    return im_equal(name, "Tuesday 22 December 2026") && !civil(0).day && !civil(3652060).day;
}
static bool at(int year, int month, int day) {
    return ordinal(v.calendar.focus) == ordinal((Date){year, month, day}) && v.calendar.year == year &&
           v.calendar.month == month;
}
static bool open_days(int device) {
    if (device == 3) {
        if (!menu_open(&v, DIFFICULTY, false, true))
            return false;
        while (v.menus.sends[v.menus.menu.focus] != PICK_DAY)
            key(DOWN);
        return !key(RIGHT) && v.calendar.open && !menu_shown(&v);
    }
    return !press(device, button_box(DIFFICULTY)) && !press(device, shown(6, true)) && v.calendar.open;
}
static bool calendar(void) {
    for (int device = 0; device < 4;
         device++) { // over a month and a year, to 31 December 2025 and 4 December 2024
        if (!reset() || !open_days(device) || !at(2026, 12, 17))
            return false;
        Command c = NONE;
        if (device < 3) {
            for (int i = 0; i < 12; i++)
                if (press(device, calendar_box(&v.calendar, 0)))
                    return false;
            if (!at(2025, 12, 17))
                return false;
            c = press(device, calendar_box(&v.calendar, 2 + 30));
        } else {
            for (int i = 0; i < 12; i++)
                if (key(0x21))
                    return false;
            if (!at(2025, 12, 17) || key(DOWN) || key(DOWN) || !at(2025, 12, 31) || key(RIGHT) ||
                !at(2026, 1, 1) || key(LEFT))
                return false;
            c = key(13);
        }
        if (c != PICK_DAY || ordinal(v.picked_day) != ordinal((Date){2025, 12, 31}) || !closed() ||
            !focused(DIFFICULTY, device == 3))
            return false;
    }
    // It opens on the day played. No day after today can be reached or pressed.
    if (!reset())
        return false;
    v.day = (Date){2026, 11, 30};
    if (!open_days(3) || !at(2026, 11, 30) || key(0x22) || !at(2026, 12, 17) || key(RIGHT) ||
        !at(2026, 12, 17) || key(0x22) || !at(2026, 12, 17) || key(0x24) || !at(2026, 12, 14) || key(0x23) ||
        !at(2026, 12, 17) || key(UP) || !at(2026, 12, 10) || calendar_enabled(&v.calendar, 1) ||
        calendar_enabled(&v.calendar, 2 + 18) || !calendar_enabled(&v.calendar, 2 + 17) ||
        press(0, calendar_box(&v.calendar, 2 + 18)) || !v.calendar.open)
        return false;
    // The clock is set back while it is open: the day that is no longer there is refused.
    v.calendar.focus = (Date){2026, 12, 17};
    now = (Date){2026, 12, 16};
    if (press(1, calendar_box(&v.calendar, 2 + 17)) || !v.calendar.open)
        return false;
    // Escape goes back to its entry, and a lost date closes it.
    if (key(SHUT) || !menu_shown(&v) || v.menus.sends[v.menus.menu.focus] != PICK_DAY || key(RIGHT) ||
        !v.calendar.open)
        return false;
    no_date = true;
    if (key(13) || !closed())
        return false;
    // The first day the engine knows.
    if (!reset() || (now = (Date){1, 1, 3}, !open_days(3)) || key(0x26) || !at(1, 1, 1) || key(LEFT) ||
        !at(1, 1, 1) || key(0x21))
        return false;
    Command c;
    // A press that ends on another day chooses none.
    if (!reset() || !open_days(0))
        return false;
    im_rect from = calendar_box(&v.calendar, 2 + 3), to = calendar_box(&v.calendar, 2 + 4);
    im_event e = contact(0, (from.left + from.right) / 2, (from.top + from.bottom) / 2, true);
    window_event(&v, &e, &c);
    e = contact(0, (to.left + to.right) / 2, (to.top + to.bottom) / 2, false);
    window_event(&v, &e, &c);
    if (c || !v.calendar.open)
        return false;
    now = (Date){1, 1, 3};
    if (!reset() || (now = (Date){1, 1, 3}, !open_days(3)) || key(0x26))
        return false;
    // The last day of a long month goes to the last one of a shorter month.
    if (!reset() || (now = (Date){2026, 12, 31}, !open_days(3)) || key(0x21) || !at(2026, 11, 30))
        return false;
    if (!reset() || (now = (Date){1, 1, 3}, !open_days(3)) || key(0x26))
        return false;
    // A press outside is taken whole.
    return at(1, 1, 1) && !press(0, (im_rect){DIP(400), DIP(620), DIP(410), DIP(630)}) && closed() &&
           focused(DIFFICULTY, false);
}

/* Up and Down go round and leave out what is off and the lines, Home and End go to the ends, a letter to the
   next entry that begins with it. An entry is sent when its key comes up, once, and one that is off never. */
static bool walks(void) {
    Command c;
    if (!reset() || !menu_open(&v, MORE, false, true) || !v.menus.items[2].disabled)
        return false;
    const im_menu *m = &v.menus.menu;
    if (m->focus != 0 || key(DOWN) || m->focus != 1 || key(DOWN) || m->focus != 4 || key(UP) ||
        m->focus != 1 || key(UP) || key(UP) || m->focus != 6 || key(DOWN) || m->focus != 0 || key(0x23) ||
        m->focus != 6 || key(0x24) || m->focus != 0)
        return false;
    static const char letters[] = "CSSSHF"; // Start this puzzle again is off, so S has two
    static const int found[] = {1, 4, 6, 4, 5, 0};
    for (int i = 0; letters[i]; i++) {
        key(letters[i]); // its key first, which plays nothing
        window_event(&v, &(im_event){.kind = IM_TEXT_INPUT, .codepoint = (uint32_t)letters[i]}, &c);
        if (c || m->focus != (size_t)found[i])
            return false;
    }
    // What is off cannot be sent by any press, and the menu stays.
    for (int device = 0; device < 3; device++)
        if (press(device, shown(2, false)) || !menu_shown(&v))
            return false;
    for (int way = 0; way < 2; way++) {
        int k = way ? 32 : 13, sent = 0;
        if (!menu_open(&v, MORE, false, true))
            return false;
        for (int i = 0; i < 4; i++) { // held down it says nothing
            window_event(&v, &(im_event){.kind = IM_KEY_DOWN, .key = k, .key_repeat = i > 0}, &c);
            sent += c != NONE;
        }
        if (sent || !menu_shown(&v))
            return false;
        window_event(&v, &(im_event){.kind = IM_KEY_UP, .key = k}, &c);
        if (c != FILL_CELLS || !closed())
            return false;
        window_event(&v, &(im_event){.kind = IM_KEY_UP, .key = k}, &c);
        if (c)
            return false;
        v.focus = NONE;
    }
    // A row under the pointer does not go along to the other menu.
    if (!menu_open(&v, MORE, false, true))
        return false;
    im_rect r = shown(5, false);
    im_event over = contact(0, r.left + DIP(20), r.top + DIP(10), false);
    over.kind = IM_POINTER_MOVE;
    over.mouse_button = 0;
    window_event(&v, &over, &c);
    if (c || m->hover != 5 || key(LEFT) || v.menus.owner != DIFFICULTY || m->hover != SIZE_MAX ||
        m->focus != 0)
        return false;
    menu_leave(&v, false);
    return true;
}

/* Midnight, a clock that is set back and a date that goes and comes again, with the menu or the calendar
 * open. */
static bool refresh(void) {
    layout(&v);
    menu_refresh(&v);
    return true;
}
static bool clocks(void) {
    for (int device = 0; device < 3; device++) {
        if (!reset() || !menu_open(&v, DIFFICULTY, false, false))
            return false;
        // Drawn before midnight and pressed after it: the entry changes, and the next press starts that day.
        now = (Date){2026, 12, 18};
        if (press(device, shown(6, false)) || !menu_shown(&v) || !im_equal(v.menus.day, "18 Dec") ||
            press(device, shown(6, false)) != PICK_DAY || ordinal(v.picked_day) != ordinal(now))
            return false;
    }
    if (!reset() || !menu_open(&v, DIFFICULTY, false, true) || key(DOWN) || key(DOWN) || key(DOWN) ||
        key(DOWN) || key(DOWN) || v.menus.menu.focus != 6)
        return false;
    now = (Date){2027, 1, 1};
    refresh();
    if (!im_equal(v.menus.day, "1 Jan"))
        return false;
    no_date = true; // without a date the entry is off and gives the focus on, and it comes back with the date
    refresh();
    if (!v.menus.items[6].disabled || v.menus.day[0] || v.menus.menu.focus == 6 || !menu_shown(&v))
        return false;
    no_date = false;
    refresh();
    if (v.menus.items[6].disabled || !im_equal(v.menus.day, "1 Jan") || press(0, shown(6, false)) != PICK_DAY)
        return false;
    // The calendar over midnight: the new day can be reached, and is today's.
    if (!reset() || !open_days(3) || calendar_enabled(&v.calendar, 2 + 18))
        return false;
    now = (Date){2026, 12, 18};
    refresh();
    if (!at(2026, 12, 17) || !calendar_enabled(&v.calendar, 2 + 18) || key(RIGHT) || !at(2026, 12, 18) ||
        key(13) != PICK_DAY || ordinal(v.picked_day) != ordinal(now))
        return false;
    // Set back past the day that has the focus and the one played: neither can be chosen, and the focus is on
    // today.
    if (!reset())
        return false;
    v.day = (Date){2026, 12, 17};
    if (!open_days(3) || !v.calendar.chosen.day)
        return false;
    now = (Date){2026, 11, 30};
    if (key(13) || !v.calendar.open || !at(2026, 11, 30) || v.calendar.chosen.day ||
        calendar_enabled(&v.calendar, 1) || key(RIGHT) || !at(2026, 11, 30) || key(13) != PICK_DAY ||
        ordinal(v.picked_day) != ordinal(now))
        return false;
    // Lost while it is open: it closes, the focus is where it was, and the calendar opens again with the
    // date.
    if (!reset() || press(0, button_box(DIFFICULTY)) || press(0, shown(6, true)) || !v.calendar.open)
        return false;
    no_date = true;
    refresh();
    if (!closed() || !focused(DIFFICULTY, false))
        return false;
    no_date = false;
    return open_days(0) && at(2026, 12, 17);
}

/* A small window with large text: every entry can be reached, and is hit where it is drawn. */
static bool scrolls(void) {
    for (int touch = 0; touch < 2; touch++) {
        if (!reset())
            return false;
        v.text_scale = 200;
        v.client_height = DIP(240);
        if (!menu_open(&v, MORE, touch, false) || v.menus.box.bottom > DIP(236) || v.menus.box.top < DIP(4) ||
            v.menus.rows[0].bounds.bottom - v.menus.rows[0].bounds.top != DIP(52))
            return false;
        for (size_t i = 0; i < v.menus.menu.count; i++)
            if (v.menus.items[i].label &&
                v.menus.rows[i].label.right > v.menus.box.right - v.menus.box.left - DIP(15))
                return false;
        Command c;
        im_fixed x = v.menus.box.left + DIP(60), y = v.menus.box.top + DIP(100);
        if (touch) { // a pan chooses nothing
            im_event e = contact(1, x, y, true);
            window_event(&v, &e, &c);
            for (int i = 1; i <= 60; i++) {
                e.kind = IM_TOUCH_MOVE;
                e.y = y / IM_ONE - 10 * i;
                window_event(&v, &e, &c);
            }
            e.kind = IM_TOUCH_UP;
            window_event(&v, &e, &c);
            if (c || !menu_shown(&v))
                return false;
        } else
            for (int i = 0; i < 12; i++)
                window_event(
                    &v, &(im_event){.kind = IM_POINTER_WHEEL, .dy = -120, .x = x / IM_ONE, .y = y / IM_ONE},
                    &c);
        im_rect last = shown(6, false);
        if (last.bottom > v.menus.box.bottom || last.top < v.menus.box.top ||
            press(touch, last) != PICK_SETTINGS)
            return false;
        if (!menu_open(&v, MORE, false, true) || key(UP) ||
            (last = shown(6, false), last.bottom > v.menus.box.bottom) || key(13) != PICK_SETTINGS)
            return false;
    }
    return true;
}

static im_rect answer_box(im_dialog_button b) {
    im_rect r = v.question.dialog.layout.buttons[b];
    r.top += DIP(TITLE_HEIGHT);
    r.bottom += DIP(TITLE_HEIGHT);
    return r;
}
static bool ask(void) { // through the menu, as a person does, with the key still down
    Command c;
    if (!menu_open(&v, MORE, false, true) || key(DOWN) || key(DOWN) || v.menus.menu.focus != 2)
        return false;
    window_event(&v, &(im_event){.kind = IM_KEY_DOWN, .key = 13}, &c);
    window_event(&v, &(im_event){.kind = IM_KEY_UP, .key = 13}, &c);
    return c == START_AGAIN && question_show(&v, &(Ask){.title = "Start this puzzle again?",
                                                        .text = "This clears your entries, notes and time.",
                                                        .yes = "Start"});
}
static bool faces_shown(void) {
    Ask ask = {.title = "a", .text = "b", .yes = "Start"};
    // While a puzzle is made only Cancel is there, and a key that began before does nothing.
    Command c;
    if (!question_show(&v, &ask) || v.question.ask.warning || question_frame(&v))
        return false;
    window_event(&v, &(im_event){.kind = IM_KEY_DOWN, .key = ' '}, &c);
    ask = (Ask){.title = "a", .text = "b", .moving = true};
    if (c || !question_show(&v, &ask) || question_frame(&v) != 16 || next_frame(&v) != 16)
        return false;
    window_event(&v, &(im_event){.kind = IM_KEY_UP, .key = ' '}, &c);
    v.reduced = true;
    if (c || !question_shown(&v) || question_frame(&v) != 100 || key(9) || key(13) != QUESTION_CLOSED)
        return false;
    v.reduced = false;
    ask = (Ask){.title = "a", .warning = "b", .yes = "Try again"};
    // Each face has all its text and its buttons in the window, at every scale and text size of Windows.
    static uint32_t pixels[1350 * 1968];
    static const Ask faces[] = {
        {.title = "Start a new puzzle?",
         .text = "This replaces your current puzzle and its time.",
         .yes = "Start"},
        {.title = "Start a new puzzle?", .text = "Making the puzzle of the day…", .moving = true},
        {.title = "Start a new puzzle?",
         .warning = "Windows gave no date for this puzzle. Try again.",
         .yes = "Try again"},
        {.title = "Reset statistics?",
         .text = "This clears all times and counts, also the days in a row.",
         .yes = "Reset",
         .careful = true},
        {.title = "Reset statistics?",
         .text = "This clears all times and counts, also the days in a row.",
         .warning = "This could not be saved. Try again.",
         .yes = "Reset",
         .careful = true},
        {.title = "Sudoku", .text = "Opening your puzzle…", .moving = true, .no = "Close"},
        {.title = "Sudoku",
         .text = "Your puzzle could not be read. Another program may be using it.",
         .yes = "Try again",
         .no = "Close",
         .again = true},
        {.title = "Sudoku",
         .text = "This puzzle was saved by a newer Sudoku. It is kept as it is. Update Sudoku to open it.",
         .no = "Close"},
        {.title = "Close without saving?",
         .text = "Your last changes could not be saved.",
         .yes = "Close",
         .careful = true}};
    enum { FACES = sizeof faces / sizeof faces[0] };
    static const int scales[] = {IM_ONE, IM_ONE * 3 / 2, IM_ONE * 3};
    static const unsigned sizes[] = {100, 225};
    for (int n = 0; n < 18 * FACES; n++) {
        im_appearance system;
        Style style;
        im_appearance_defaults(&system);
        int look = n / FACES % 3;
        if (look == 2)
            system.palette.theme = IM_CONTRAST;
        appearance(&style, &system, look == 2 ? FOLLOW_WINDOWS : look ? USE_LIGHT : USE_DARK);
        int scale = scales[n / FACES / 6];
        im_surface s = {
            .pixels = pixels, .width = scaled(450, scale), .height = scaled(656, scale), .scale = scale};
        s.stride = s.width;
        v.text_scale = sizes[n / FACES / 3 % 2];
        if (!question_show(&v, &faces[n % FACES]) || !render(&v, &s, &style, true, false))
            return false;
        Element parts[QUESTION_NODES];
        int count = question_elements(&v, parts), buttons = 0;
        im_rect d = parts[1].box, end = {0};
        if (d.left < DIP(12) || d.right > DIP(438) || d.top < DIP(32) || d.bottom > DIP(656))
            return false;
        for (int i = 3; i < count; i++) {
            im_rect r = parts[i].box;
            if (r.left < d.left + DIP(24) || r.right > d.right - DIP(24) ||
                (r.top < end.bottom - DIP(1) && parts[i].fill != CYAN) || r.bottom > d.bottom - DIP(24))
                return false;
            if (!parts[i].button) {
                end = parts[i].size || parts[i].fill == LINE ? r : end;
                continue;
            }
            im_fixed w = 0;
            for (const char *p = parts[i].name; *p; p += utf8_length(p))
                w += text_step(&v.fonts.face[parts[i].face], p, DIP(14) * (int)v.text_scale / 100, false);
            if (w + DIP(8) > r.right - r.left || (int64_t)DIP(20) * v.text_scale / 100 > r.bottom - r.top)
                return false;
            buttons++;
        }
        if (buttons != (faces[n % FACES].yes ? 2 : 1))
            return false;
        question_close(&v);
    }
    if (!reset())
        return false;
    v.scale = IM_ONE;
    // What was agreed to and failed begins on Try again, and every question that has not been answered on
    // Cancel.
    if (!question_show(&v, &ask) || v.question.dialog.focus != IM_DIALOG_PRIMARY ||
        !question_show(&v, &faces[0]) || v.question.dialog.focus != IM_DIALOG_CLOSE)
        return false;
    return question_show(&v, &ask) && !question_frame(&v) && key(' ') == QUESTION_YES && !key(9) &&
           key(' ') == QUESTION_CLOSED && !question_shown(&v);
}
/* The design has no frame of the questions about the kept file. It has Settings, with one button, and
   Statistics, with two, and tools/check_native.py compares this program with both. So each question has to be
   those pixel for pixel, but for its words and its height: ground, line, corners of the buttons and Close
   itself. */
static bool block(const uint32_t *a, int ax, int ay, const uint32_t *b, int bx, int by, int wide, int high) {
    for (int y = 0; y < high; y++)
        if (memcmp(a + (ay + y) * 450 + ax, b + (by + y) * 450 + bx, (size_t)wide * 4))
            return false;
    return true;
}
static int px(im_fixed x) { return (x + IM_ONE / 2) >> 16; }
static bool like(const Element *a, const Element *b) {
    return a->ink == b->ink && a->fill == b->fill && a->radius == b->radius && a->size == b->size &&
           a->face == b->face && a->box.left == b->box.left && a->box.right == b->box.right;
}
static bool approved(void) {
    static uint32_t want[450 * 656], got[450 * 656];
    static Save save;
    static Reading reading;
    im_appearance system;
    Style style;
    im_appearance_defaults(&system);
    im_surface s = {.stride = 450, .width = 450, .height = 656, .scale = IM_ONE};
    static const Ask asks[] = {
        {.title = "Sudoku", .text = "Opening your puzzle…", .moving = true, .no = "Close"},
        {.title = "Sudoku",
         .text = "This puzzle was saved by a newer Sudoku. It is kept as it is. Update Sudoku to open it.",
         .no = "Close"},
        {.title = "Sudoku",
         .text = "Your puzzle could not be read. Another program may be using it.",
         .yes = "Try again",
         .no = "Close",
         .again = true},
        {.title = "Close without saving?",
         .text = "Your last changes could not be saved.",
         .yes = "Close",
         .careful = true}};
    v.scale = IM_ONE;
    v.text_scale = 100;
    for (int n = 0; n < 8; n++) {
        const Ask *ask = &asks[n % 4];
        Element ref[QUESTION_NODES], one[QUESTION_NODES];
        appearance(&style, &system, n < 4 ? USE_DARK : USE_LIGHT);
        settings_open(&v, &save);
        reading_statistics(&reading, &save, NULL);
        Ask known = ask->yes ? (Ask){.title = "Statistics", .reading = &reading, .yes = "Reset…", .no = "Close"}
                             : (Ask){.title = "Settings", .settings = true, .no = "Close"};
        s.pixels = want;
        if (!question_show(&v, &known) || !render(&v, &s, &style, true, false))
            return false;
        int last = question_elements(&v, ref) - 1;
        s.pixels = got;
        if (!question_show(&v, ask))
            return false;
        v.question.dialog.focus = IM_DIALOG_CLOSE; // as in Statistics: the ring goes with the focus
        if (!render(&v, &s, &style, true, false))
            return false;
        int end = question_elements(&v, one) - 1;
        // Smoke, surface, upper part and title, then the button on the right or the only one.
        if (!like(&one[0], &ref[0]) || !like(&one[1], &ref[1]) || !like(&one[2], &ref[2]) ||
            !like(&one[3], &ref[3]) || !like(&one[end], &ref[last]) || one[4].size != 14 ||
            one[4].box.left != one[3].box.left || one[4].box.right != one[3].box.right ||
            one[3].box.top - one[1].box.top != ref[3].box.top - ref[1].box.top)
            return false;
        // The command area has the same height, and is the same to the last pixel between the round corners.
        int x = px(one[1].box.left) + 9, wide = px(one[1].box.right) - 9 - x;
        int foot = px(one[2].box.bottom), foot2 = px(ref[2].box.bottom), high = px(one[1].box.bottom) - foot;
        if (high != px(ref[1].box.bottom) - foot2)
            return false;
        im_rect right = one[end].box;
        int to = px(right.left) - x; // left of the last button another word can stand
        if (!block(got, x, foot, want, x, foot2, ask->yes ? 12 : wide, high) ||
            (ask->yes && !block(got, x + to - 4, foot, want, x + to - 4, foot2, wide - to + 4,
                                ask->careful ? px(right.top) - foot : high)))
            return false;
        if (ask->yes) { // the other button: a plain one stands as Reset does, and the first one is the accent's
            const Element *yes = &one[end - 1], *reset_ = &ref[last - 1];
            if (yes->box.left != reset_->box.left || yes->box.right != reset_->box.right ||
                yes->radius != 4 || yes->size != 14 ||
                (ask->careful ? !like(yes, reset_)
                              : yes->fill != ACTION_TOP || yes->ink != ACTION_TEXT || yes->face != SEMIBOLD))
                return false;
            if (ask->careful && !block(got, px(yes->box.left) - 4, foot, want, px(yes->box.left) - 4, foot2, 12,
                                       high))
                return false;
        }
        // The upper part is one colour but for what is written there, and all of that is there.
        uint32_t ground = want[(px(ref[1].box.top) + 12) * 450 + x];
        for (int y = px(one[1].box.top) + 9; y < foot; y++)
            for (int at = x; at < x + wide; at++) {
                bool written = false;
                for (int i = 3; one[i].button == NONE && i < end; i++)
                    written |= y >= px(one[i].box.top) - 1 && y <= px(one[i].box.bottom) + 1 &&
                               at >= px(one[i].box.left) - 1 && at <= px(one[i].box.right) + 1;
                if (!written && got[y * 450 + at] != ground)
                    return false;
            }
        for (int i = 3; i < 5; i++) {
            int drawn = 0;
            for (int y = px(one[i].box.top); y < px(one[i].box.bottom); y++)
                for (int at = px(one[i].box.left); at < px(one[i].box.right); at++)
                    drawn += got[y * 450 + at] != ground;
            int letters = 0;
            for (const char *c = one[i].name; *c; c += utf8_length(c))
                letters += *c != ' ';
            if (drawn < letters * 12) // a letter of this size has more ink than that
                return false;
        }
    }
    question_close(&v);
    return true;
}
static bool question(void) {
    static uint32_t frame[450 * 656];
    im_appearance system;
    Style style;
    im_appearance_defaults(&system);
    appearance(&style, &system, USE_DARK);
    im_surface s = {.pixels = frame, .stride = 450, .width = 450, .height = 656, .scale = IM_ONE};
    Command c;
    Ask ask_again = {.title = "Start this puzzle again?",
                     .text = "This clears your entries, notes and time.",
                     .yes = "Start"};
    if (!reset() || !question_show(&v, &ask_again))
        return false;
    // Without a drawing nothing has a place yet; the keys work. No key reaches the page or a menu.
    if (key('5') || key('P') || key(ALT) || !question_shown(&v) || key(9) || key(13) != QUESTION_YES ||
        !question_shown(&v))
        return false;
    question_warn(&v, "This could not be saved. Try again.");
    if (key(9) || key(SHUT) != QUESTION_CLOSED || question_shown(&v))
        return false;
    if (!question_show(&v, &ask_again) || v.question.ask.warning || key(SHUT) != QUESTION_CLOSED)
        return false;
    // It begins on Cancel, so Enter and Space lose nothing. Tab goes round the two, both ways.
    for (int k = 0; k < 2; k++) {
        if (!reset())
            return false;
        game.board.selected = 0;
        if (game_edit(&game, PLACE, 6, 0) != CHANGED || !ask() ||
            v.question.dialog.focus != IM_DIALOG_CLOSE || !v.question.keyboard)
            return false;
        for (int i = 0; i < 3; i++) { // the key that opened it, still held or let go late
            window_event(&v, &(im_event){.kind = IM_KEY_DOWN, .key = k ? 32 : 13, .key_repeat = true}, &c);
            if (c || !question_shown(&v))
                return false;
        }
        window_event(&v, &(im_event){.kind = IM_KEY_UP, .key = k ? 32 : 13}, &c);
        if (c || !question_shown(&v) || key(k ? 32 : 13) != QUESTION_CLOSED || !focused(MORE, true) || !ask())
            return false;
        for (int i = 0; i < 4; i++) {
            window_event(&v, &(im_event){.kind = IM_KEY_DOWN, .key = 9, .mods = i > 1 ? IM_MOD_SHIFT : 0},
                         &c);
            if (c || v.question.dialog.focus != (i % 2 ? IM_DIALOG_CLOSE : IM_DIALOG_PRIMARY))
                return false;
        }
        // Start by key, once for a press; a failure leaves it open, and the key still held does not try
        // again.
        key(9);
        window_event(&v, &(im_event){.kind = IM_KEY_DOWN, .key = k ? 32 : 13}, &c);
        Command up;
        window_event(&v, &(im_event){.kind = IM_KEY_UP, .key = k ? 32 : 13}, &up);
        if ((c == QUESTION_YES) + (up == QUESTION_YES) != 1)
            return false;
        question_warn(&v, "This could not be saved. Try again.");
        window_event(&v, &(im_event){.kind = IM_KEY_DOWN, .key = k ? 32 : 13, .key_repeat = true}, &c);
        window_event(&v, &(im_event){.kind = IM_KEY_UP, .key = k ? 32 : 13}, &up);
        if (c || up || !question_shown(&v) || key(k ? 32 : 13) != QUESTION_YES)
            return false;
        question_close(&v);
        if (!focused(MORE, true))
            return false;
    }
    // A contact that began before it, the second half of a double click, and one that leaves the button.
    for (int device = 0; device < 3; device++) {
        if (!reset())
            return false;
        game.board.selected = 0;
        if (game_edit(&game, PLACE, 6, 0) != CHANGED || !ask() || !render(&v, &s, &style, true, false))
            return false;
        im_rect r = answer_box(IM_DIALOG_PRIMARY), no = answer_box(IM_DIALOG_CLOSE);
        im_event e = contact(device, r.left + DIP(20), r.top + DIP(10), false);
        window_event(&v, &e, &c);
        if (c || !question_shown(&v))
            return false;
        if (!device) {
            e = contact(0, r.left + DIP(20), r.top + DIP(10), true);
            e.is_double_click = true;
            window_event(&v, &e, &c);
            e = contact(0, r.left + DIP(20), r.top + DIP(10), false);
            window_event(&v, &e, &c);
            if (c || !question_shown(&v))
                return false;
        }
        e = contact(device, r.left + DIP(20), r.top + DIP(10), true);
        window_event(&v, &e, &c);
        e = contact(device, r.left + DIP(20), r.top - DIP(30), false);
        window_event(&v, &e, &c);
        if (c || press(device, r) != QUESTION_YES || press(device, r) != QUESTION_YES ||
            press(device, no) != QUESTION_CLOSED || !focused(MORE, false))
            return false;
        // Reached by Alt from the grid, the focus is there again, and its ring only after a key.
        for (int keyed = 0; keyed < 2; keyed++) {
            v.focus = NONE;
            v.keyboard = v.grid_keyboard = false;
            alt();
            if (key(RIGHT) || key(DOWN) || key(DOWN) || key(DOWN) || key(13) != START_AGAIN ||
                !question_show(&v, &ask_again) || !render(&v, &s, &style, true, false) ||
                (keyed ? key(SHUT) : press(device, answer_box(IM_DIALOG_CLOSE))) != QUESTION_CLOSED ||
                !focused(NONE, keyed))
                return false;
        }
    }
    return faces_shown();
}

/* What is under a press is what it was for: another day in its place sends nothing. */
static bool pressed_day(void) {
    Command c;
    for (int device = 0; device < 3; device++)
        for (int back = 0; back < 2; back++) { // another page by key, and by a clock that was set back
            if (!reset() || !open_days(device))
                return false;
            im_rect r = calendar_box(&v.calendar, 2 + 10);
            im_event e = contact(device, r.left + DIP(20), r.top + DIP(20), true);
            window_event(&v, &e, &c);
            if (c || v.calendar.pressed != 2 + 10)
                return false;
            if (back) {
                now = (Date){2026, 11, 30};
                refresh();
            } else if (key(0x21))
                return false;
            e = contact(device, r.left + DIP(20), r.top + DIP(20), false);
            window_event(&v, &e, &c);
            if (c || !v.calendar.open || v.calendar.month != 11 || press(device, r) != PICK_DAY ||
                ordinal(v.picked_day) != ordinal((Date){2026, 11, 5}))
                return false;
        }
    for (int way = 0; way < 5; way++) { // the menu's entry, drawn again at midnight while it is held
        if (!reset() || !menu_open(&v, DIFFICULTY, false, way > 2))
            return false;
        while (way > 2 && v.menus.menu.focus != 6)
            key(DOWN);
        im_rect r = shown(6, false);
        im_event e = contact(way, r.left + DIP(60), r.top + DIP(10), true);
        if (way > 2)
            e = (im_event){.kind = IM_KEY_DOWN, .key = way == 3 ? 13 : 32};
        window_event(&v, &e, &c);
        now = (Date){2026, 12, 18};
        refresh();
        if (way > 2) { // a repeat is no new press
            e.key_repeat = true;
            window_event(&v, &e, &c);
            e = (im_event){.kind = IM_KEY_UP, .key = e.key};
        } else
            e = contact(way, r.left + DIP(60), r.top + DIP(10), false);
        window_event(&v, &e, &c);
        if (c || !menu_shown(&v) || !im_equal(v.menus.day, "18 Dec") ||
            (way > 2 ? key(e.key) : press(way, r)) != PICK_DAY || ordinal(v.picked_day) != ordinal(now))
            return false;
    }
    return true;
}
/* The pointer goes out of the window. */
static bool leaves(void) {
    Command c;
    const im_event gone = {.kind = IM_POINTER_LEAVE, .pointer_kind = IM_POINTER_KIND_MOUSE};
    if (!reset())
        return false;
    v.text_scale = 200;
    v.client_height = DIP(240);
    if (!menu_open(&v, MORE, false, false))
        return false;
    im_rect b = v.menus.box;
    im_event over = contact(0, b.left + DIP(60), b.bottom - DIP(8), false);
    over.kind = IM_POINTER_MOVE;
    over.mouse_button = 0;
    window_event(&v, &over, &c);
    if (!menu_frame(&v))
        return false;
    window_event(&v, &gone, &c);
    if (c || menu_frame(&v) || !menu_shown(&v))
        return false;
    over.y -= 60;
    window_event(&v, &over, &c);
    if (v.menus.menu.hover == SIZE_MAX)
        return false;
    window_event(&v, &gone, &c);
    if (c || v.menus.menu.hover != SIZE_MAX)
        return false;
    if (!reset() || !open_days(0))
        return false;
    b = calendar_box(&v.calendar, 2 + 10);
    over.x = (b.left + DIP(20)) / IM_ONE;
    over.y = (b.top + DIP(20)) / IM_ONE;
    window_event(&v, &over, &c);
    if (v.calendar.hover != 2 + 10)
        return false;
    window_event(&v, &gone, &c);
    if (c || v.calendar.hover != -1 || !v.calendar.open)
        return false;
    // The press that closed a menu is still that press when the pointer has been outside.
    if (!reset() || !menu_open(&v, DIFFICULTY, false, false))
        return false;
    b = button_box(MORE);
    im_event e = contact(0, b.left + DIP(10), b.top + DIP(10), true);
    window_event(&v, &e, &c);
    window_event(&v, &gone, &c);
    if (c || menu_shown(&v) || !v.menus.swallow)
        return false;
    e = contact(0, b.left + DIP(10), b.top + DIP(10), false);
    window_event(&v, &e, &c);
    return !c && !v.menus.swallow && !menu_shown(&v);
}

static im_fixed measured(const char *s, size_t n, Face face, int size) {
    im_fixed w = 0;
    for (const char *p = s; p < s + n; p += utf8_length(p))
        w += text_step(&v.fonts.face[face], p, DIP(size) * v.text_scale / 100, false);
    return w;
}
/* The lines that `s` takes in `room`, or 100 when a word is wider than it. */
static int lines_in(const char *s, im_fixed room, int size) {
    int lines = 1;
    im_fixed x = 0, space = measured(" ", 1, REGULAR, size);
    while (*s) {
        size_t n = 0;
        while (s[n] && s[n] != ' ')
            n++;
        im_fixed w = measured(s, n, REGULAR, size);
        if (w > room + DIP(1))
            return 100;
        if (x && x + space + w > room + DIP(1)) {
            lines++;
            x = 0;
        }
        x += (x ? space : 0) + w;
        s += n + (s[n] == ' ');
    }
    return lines;
}
/* The words themselves have room in every window, at every text size of Windows. */
static bool words(void) {
    static const int sizes[] = {100, 125, 150, 200, 225}, wide[] = {320, 450, 900};
    for (int k = 0; k < 5 * 3 * 2 * 2; k++) {
        if (!reset())
            return false;
        v.text_scale = sizes[k % 5];
        v.client_width = DIP(wide[k / 5 % 3]);
        layout(&v);
        if (!menu_open(&v, k / 15 % 2 ? MORE : DIFFICULTY, k / 30, false))
            return false;
        im_fixed foot = 0, w = v.menus.box.right - v.menus.box.left;
        if (v.menus.box.left < DIP(4) || v.menus.box.right > v.client_width - DIP(4))
            return false;
        for (size_t i = 0; i < v.menus.menu.count; i++) {
            const im_menu_row *r = &v.menus.rows[i];
            const im_menu_item *item = &v.menus.items[i];
            if (r->bounds.top < foot)
                return false;
            foot = r->bounds.bottom;
            if (!item->label)
                continue;
            im_fixed line = DIP(20) * v.text_scale / 100, high = r->label.bottom - r->label.top;
            if (r->label.right > w - DIP(8) || r->label.top < r->bounds.top || r->label.bottom > foot ||
                lines_in(item->label, r->label.right - r->label.left, 14) * line > high + DIP(1))
                return false;
            if (!item->hint || !*item->hint)
                continue;
            if (lines_in(item->hint, r->hint.right - r->hint.left + DIP(1), 12) != 1 ||
                r->hint.right > w - DIP(8) || r->hint.top < r->bounds.top || r->hint.bottom > foot ||
                (r->hint.left < r->label.right && r->hint.top < r->label.bottom))
                return false;
        }
    }
    // The date has its own place there too, and the rest of its entry starts the puzzle.
    for (int date = 0; date < 2; date++) {
        if (!reset())
            return false;
        v.text_scale = 225;
        v.client_width = DIP(320);
        layout(&v);
        if (!menu_open(&v, DIFFICULTY, false, false))
            return false;
        im_rect r = shown(6, true), whole = shown(6, false);
        if (r.top <= whole.top + DIP(20))
            return false;
        if (!date)
            r = (im_rect){r.left, whole.top, r.right, whole.top + DIP(20)};
        if (press(0, r) != (date ? NONE : PICK_DAY) || v.calendar.open != date)
            return false;
    }
    return true;
}
/* Back from the calendar, the entry that has the focus is in sight. */
static bool entry_in_sight(void) {
    if (!reset())
        return false;
    v.text_scale = 200;
    v.client_height = DIP(240);
    if (!open_days(3) || key(SHUT) || v.menus.menu.focus != 6)
        return false;
    im_rect r = shown(6, false);
    return r.top >= v.menus.box.top && r.bottom <= v.menus.box.bottom;
}
/* The calendar with large text in the smallest window, also when the window becomes that small under it. */
static bool calendar_fits(void) {
    static uint32_t frames[2][450 * 656];
    im_appearance system;
    Style style;
    im_appearance_defaults(&system);
    appearance(&style, &system, USE_DARK);
    im_surface s = {.pixels = frames[0], .stride = 450, .width = 450, .height = 656, .scale = IM_ONE};
    if (!reset() || !open_days(0) || !render(&v, &s, &style, true, false))
        return false;
    im_rect twelfth = calendar_box(&v.calendar, 2 + 12);
    v.text_scale = 225;
    s.pixels = frames[1];
    if (!render(&v, &s, &style, true, false))
        return false;
    int grew = 0; // the number of the 13th fills more of its square
    for (int i = 0; i < 2; i++)
        for (int y = twelfth.top / IM_ONE; y < twelfth.bottom / IM_ONE; y++)
            for (int x = twelfth.left / IM_ONE; x < twelfth.right / IM_ONE; x++)
                if (frames[i][y * 450 + x] != frames[i][(twelfth.top / IM_ONE) * 450 + twelfth.left / IM_ONE])
                    grew += i ? 1 : -2;
    if (grew <= 0)
        return false;
    v.client_width = v.client_height = DIP(320);
    s.width = s.height = 320;
    if (!render(&v, &s, &style, true, false))
        return false;
    for (int part = 0; part < 44; part++) {
        im_rect r = calendar_box(&v.calendar, part);
        if (r.left < DIP(4) || r.top < DIP(4) || r.right > DIP(316) || r.bottom > DIP(316) ||
            r.bottom - r.top < DIP(32))
            return false;
    }
    if (press(0, calendar_box(&v.calendar, 2 + 10)) != PICK_DAY ||
        ordinal(v.picked_day) != ordinal((Date){2026, 12, 10}))
        return false;
    // The longest month ends before its buttons, and no name of a day touches the next.
    now = (Date){2026, 9, 17};
    if (!menu_open(&v, DIFFICULTY, false, false) || !calendar_open(&v) ||
        !render(&v, &s, &style, true, false))
        return false;
    int x = v.calendar.box.left / IM_ONE, y = v.calendar.box.top / IM_ONE;
    const uint32_t *flat = frames[1];
    uint32_t ground = flat[(y + 40) * 450 + x + 208];
    for (int row = y + 8; row < y + 44; row++)
        for (int i = x + 200; i < x + 214; i++)
            if (flat[row * 450 + i] != ground)
                return false;
    for (int row = y + 50; row < y + 78; row++)
        for (int day = 1; day < 7; day++)
            if (flat[row * 450 + x + 8 + 40 * day] != ground)
                return false;
    return true;
}
/* The question with large text in the smallest window: both answers in sight, and all of its words by
   wheel, finger and key. */
static bool question_fits(void) {
    static uint32_t frame[320 * 320], first[320 * 320];
    im_appearance system;
    Style style;
    im_appearance_defaults(&system);
    appearance(&style, &system, USE_DARK);
    im_surface s = {.pixels = frame, .stride = 320, .width = 320, .height = 320, .scale = IM_ONE};
    Command c;
    for (int way = 0; way < 4; way++) { // wheel, touch, Page Down, End
        if (!reset())
            return false;
        v.text_scale = 225;
        v.client_width = v.client_height = DIP(320);
        if (!question_show(&v, &(Ask){.title = "Start this puzzle again?",
                                      .text = "This clears your entries, notes and time.",
                                      .yes = "Start"}))
            return false;
        if (!render(&v, &s, &style, true, false))
            return false;
        memcpy(first, frame, sizeof frame);
        im_rect yes = answer_box(IM_DIALOG_PRIMARY), no = answer_box(IM_DIALOG_CLOSE);
        if (yes.top < DIP(TITLE_HEIGHT) || yes.bottom > DIP(320) || no.bottom > DIP(320) ||
            yes.right > no.left)
            return false;
        Element parts[QUESTION_NODES];
        int n = question_elements(&v, parts);
        if (n != 7 || parts[3].box.top < DIP(TITLE_HEIGHT) || parts[4].box.bottom <= yes.top)
            return false; // the end is not in sight at first
        for (int i = 0; i < 12; i++) {
            if (!way)
                window_event(&v, &(im_event){.kind = IM_POINTER_WHEEL, .dy = -120, .x = 160, .y = 80}, &c);
            else if (way == 1) {
                im_event e = contact(1, DIP(160), DIP(150), true);
                window_event(&v, &e, &c);
                e.kind = IM_TOUCH_MOVE;
                e.y = 70;
                window_event(&v, &e, &c);
                e.kind = IM_TOUCH_UP;
                window_event(&v, &e, &c);
            } else
                c = key(way == 2 ? 0x22 : 0x23);
            if (c || !question_shown(&v))
                return false;
        }
        if (!render(&v, &s, &style, true, false))
            return false;
        question_elements(&v, parts);
        im_rect still = answer_box(IM_DIALOG_PRIMARY);
        if (parts[4].box.bottom > yes.top || parts[4].box.top < DIP(TITLE_HEIGHT) ||
            memcmp(&still, &yes, sizeof yes) || !memcmp(first, frame, sizeof frame))
            return false;
        // Words that are scrolled away lie over nothing else.
        for (int y = no.top / IM_ONE; way < 2 && y < no.bottom / IM_ONE; y++) // a key brings the ring
            if (memcmp(first + y * 320, frame + y * 320, 320 * 4))
                return false;
        if (press(way ? 1 : 0, still) != QUESTION_YES || key(0x24) || !render(&v, &s, &style, true, false) ||
            memcmp(first + 40 * 320, frame + 40 * 320, 320 * 100 * 4))
            return false;
        // A start that failed says so in sight.
        question_warn(&v, "This could not be saved. Try again.");
        if (!render(&v, &s, &style, true, false))
            return false;
        n = question_elements(&v, parts);
        yes = answer_box(IM_DIALOG_PRIMARY);
        if (n != 8 || parts[5].ink != WARN || parts[5].box.bottom > yes.top ||
            parts[5].box.top < DIP(TITLE_HEIGHT) || yes.bottom > DIP(320))
            return false;
        question_close(&v);
    }
    return true;
}
static bool lone_shadow(im_surface *s, const Style *style, void *context) {
    (void)style;
    (void)context;
    shadow_draw(s, (im_rect){DIP(60), DIP(60), DIP(140), DIP(140)}, DIP(8), DIP(8), DIP(8), 0xff000000);
    return true;
}
/* A shadow is not worked out where what casts it lies. */
static bool under_the_flyout(void) {
    static uint32_t pixels[200 * 200];
    im_appearance system;
    Style style;
    im_appearance_defaults(&system);
    appearance(&style, &system, USE_LIGHT);
    im_surface s = {.pixels = pixels, .stride = 200, .width = 200, .height = 200, .scale = IM_ONE};
    return surface_foreground(&s, &style, v.allocator, lone_shadow, NULL) && !pixels[100 * 200 + 100] &&
           !pixels[62 * 200 + 100] && !pixels[100 * 200 + 61] && pixels[61 * 200 + 61] &&
           pixels[100 * 200 + 57] && pixels[145 * 200 + 100];
}

/* A row at rest, under the pointer, held, off and with the ring of the keyboard, each drawn as such. */
static bool rows_drawn(void) {
    static uint32_t frames[6][450 * 656];
    im_appearance system;
    im_appearance_defaults(&system);
    for (int theme = 0; theme < 3; theme++) {
        Style style;
        system.palette.theme = theme == 2 ? IM_CONTRAST : system.palette.theme;
        appearance(&style, &system, theme == 2 ? FOLLOW_WINDOWS : theme ? USE_LIGHT : USE_DARK);
        im_rect r = {0};
        for (int state = 0; state < 6; state++) { // rest, over, held, off, off and over, ring
            Command c;
            if (!reset() || !menu_open(&v, MORE, false, state == 5))
                return false;
            v.menus.items[4].disabled = state == 3 || state == 4;
            r = shown(4, false);
            im_event e = contact(0, r.left + DIP(100), r.top + DIP(10), true);
            e.kind = IM_POINTER_MOVE;
            if (state == 1 || state == 2 || state == 4)
                window_event(&v, &e, &c);
            e.kind = IM_POINTER_DOWN;
            if (state == 2)
                window_event(&v, &e, &c);
            if (state == 5)
                for (int i = 0; i < 2; i++)
                    key(DOWN);
            im_surface s = {
                .pixels = frames[state], .stride = 450, .width = 450, .height = 656, .scale = IM_ONE};
            if (!render(&v, &s, &style, true, false))
                return false;
        }
        int x = r.right / IM_ONE - 12, y = (r.top + r.bottom) / 2 / IM_ONE; // beside the words
        uint32_t *ground = &frames[0][y * 450 + x];
        size_t at = (size_t)(ground - frames[0]);
        if (frames[1][at] == frames[0][at] || frames[2][at] == frames[0][at] ||
            frames[3][at] != frames[0][at] || frames[4][at] != frames[0][at] ||
            frames[5][at] != frames[0][at] || (theme < 2 && frames[2][at] == frames[1][at]))
            return false;
        // The ring lies on the edge of its own row and on no other, and the words of a row that is off are
        // paler.
        int edge = (r.top / IM_ONE + 1) * 450 + (r.left + r.right) / 2 / IM_ONE, other = edge + 34 * 450;
        if (frames[5][edge] == frames[0][edge] || frames[5][other] != frames[0][other])
            return false;
        int words = 0;
        for (int row = r.top / IM_ONE; row < r.bottom / IM_ONE; row++)
            for (int k = r.left / IM_ONE; k < r.right / IM_ONE; k++)
                words += frames[3][row * 450 + k] != frames[0][row * 450 + k];
        if (words < 100)
            return false;
    }
    return true;
}

/* The page draws its focus only while nothing that has the focus lies over it. */
static bool one_focus(void) {
    static uint32_t frames[2][450 * 656];
    im_appearance system;
    Style style;
    im_appearance_defaults(&system);
    appearance(&style, &system, USE_DARK);
    for (int open = 0; open < 2; open++) {
        if (!reset() || (open && !menu_open(&v, DIFFICULTY, false, true)))
            return false;
        for (int i = 0; i < 2; i++) {
            v.focus = DIFFICULTY;
            v.keyboard = i;
            v.focus_lost = false;
            im_surface s = {.pixels = frames[i], .stride = 450, .width = 450, .height = 656, .scale = IM_ONE};
            if (!render(&v, &s, &style, true, false))
                return false;
        }
        if ((memcmp(frames[0], frames[1], sizeof frames[0]) == 0) != open)
            return false;
    }
    return true;
}

/* Each allocation of what is open, one after the other, is refused: it says so, and draws again after it. */
static im_allocator usual;
static int left, used;
static void *sparing(void *ctx, size_t bytes) {
    used++;
    return left-- == 0 ? NULL : usual.alloc(ctx, bytes);
}
static void *sparing_more(void *ctx, void *p, size_t old, size_t bytes) {
    used++;
    return left-- == 0 ? NULL : usual.realloc(ctx, p, old, bytes);
}
static bool parts(im_surface *s, const Style *style, void *context) {
    (void)context;
    return menu_draw(&v, s, style) && question_draw(&v, s, style);
}
static bool failures(void) {
    // Small, since only the allocations count and there are thousands of drawings.
    static uint32_t pixels[450 * 656];
    im_surface page = {.pixels = pixels, .stride = 450, .width = 450, .height = 656, .scale = IM_ONE};
    im_surface s = {.pixels = pixels, .stride = 112, .width = 112, .height = 164, .scale = IM_ONE / 4};
    im_appearance system;
    Style style;
    im_appearance_defaults(&system);
    system.palette.theme = IM_CONTRAST; // without the shadow, which allocates nothing
    appearance(&style, &system, FOLLOW_WINDOWS);
    usual = v.allocator;
    bool ok = true;
    for (int part = 0; part < 4 && ok; part++) {
        ok = reset() && render(&v, &page, &style, true, false);
        v.scale = s.scale;
        ok = ok &&
             (part == 3 ? question_show(&v, &(Ask){.title = "a", .text = "b", .warning = "c", .moving = true})
              : part == 2 ? (menu_open(&v, DIFFICULTY, false, true) && calendar_open(&v))
                          : menu_open(&v, part ? MORE : DIFFICULTY, false, true));
        v.allocator.alloc = sparing;
        v.allocator.realloc = sparing_more;
        left = -1;
        used = 0;
        ok = ok && surface_foreground(&s, &style, usual, parts, NULL);
        int steps = used;
        ok = ok && steps > 0;
        for (int i = 0; i < steps && ok; i++) {
            left = i;
            ok = !(surface_foreground(&s, &style, usual, parts, NULL));
        }
        left = -1;
        ok = ok && surface_foreground(&s, &style, usual, parts, NULL);
        used = 0;
        if (ok && part < 2) { // and opening it
            ok = menu_open(&v, part ? MORE : DIFFICULTY, false, true);
            steps = used;
            for (int i = 0; i < steps && ok; i++) {
                left = i;
                ok = !menu_open(&v, part ? MORE : DIFFICULTY, false, true) && !menu_shown(&v);
            }
            if (ok && steps) { // the program is told
                Command c;
                left = 0;
                v.menus.bar = true;
                v.focus = part ? MORE : DIFFICULTY;
                window_event(&v, &(im_event){.kind = IM_KEY_DOWN, .key = DOWN}, &c);
                ok = c == MENU_FAILED;
            }
        }
        v.allocator = usual;
        question_close(&v);
    }
    return ok;
}

int menu_tests(void) {
    if (!view_init(&v, &game))
        return 150;
    v.menus.today = today;
    int code = !drawn_as_designed()  ? 151
               : !sends()            ? 152
               : !states()           ? 153
               : !closes()           ? 154
               : !walks()            ? 147
               : !clocks()           ? 146
               : !days()             ? 155
               : !calendar()         ? 156
               : !scrolls()          ? 157
               : !question()         ? 158
               : !approved()         ? 167
               : !rows_drawn()       ? 145
               : !one_focus()        ? 148
               : !pressed_day()      ? 160
               : !leaves()           ? 161
               : !words()            ? 162
               : !entry_in_sight()   ? 163
               : !calendar_fits()    ? 164
               : !question_fits()    ? 165
               : !under_the_flyout() ? 166
               : !failures()         ? 159
                                     : 0;
    view_release(&v);
    return code;
}
