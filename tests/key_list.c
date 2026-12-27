/* What each key and gesture does, sent through the window's own events: one line for each that does
   something, as `place<tab>key<tab>effect`. A key is `16 65` for the virtual key 65 with Shift.
   docs/guide/playing.md is held against it. */
#include "window.h"
#include <impossible/text.h>

#define DIP(x) ((x) * IM_ONE)
enum { SHIFT = 0x10, CTRL, ALT };
typedef enum {
    PAGE,
    BUTTON,
    HELD,
    LOCKED,
    PAUSED,
    TYPING,
    BAR,
    MENU,
    MORE_MENU,
    CALENDAR,
    QUESTION,
    WAITING,
    FAILED,
    RESTART,
    PLACES
} Place;
static const char *const names[] = {"page",     "button",  "held",   "locked",    "paused",
                                    "typing",   "alt",     "menu",   "more menu", "calendar",
                                    "question", "waiting", "failed", "restart"};
static_assert(sizeof names / sizeof *names == PLACES);
static View v, was;
static Game game, start;

static bool today(Date *d) {
    *d = (Date){2026, 12, 17};
    return true;
}
static Command send(im_event e) {
    Command c;
    window_event(&v, &e, &c);
    return c;
}
static Command contact(im_pointer_kind device, im_rect b, bool down, bool twice) {
    bool mouse = device == IM_POINTER_KIND_MOUSE;
    return send((im_event){.kind = mouse ? (down ? IM_POINTER_DOWN : IM_POINTER_UP)
                                         : (down ? IM_TOUCH_DOWN : IM_TOUCH_UP),
                           .pointer_kind = device,
                           .pointer_id = mouse ? 0 : 7,
                           .mouse_button = mouse ? IM_MOUSE_BUTTON_PRIMARY : 0,
                           .is_double_click = twice && mouse && down,
                           .timestamp_ms = v.now_ms,
                           .x = (b.left + b.right) / 2 / IM_ONE,
                           .y = (b.top + b.bottom) / 2 / IM_ONE});
}
static im_rect button(Command c) {
    for (int i = 0; i < v.count + v.key_count; i++)
        if (element(&v, i)->button == c)
            return element(&v, i)->box;
    return (im_rect){0};
}
static im_rect square(int i) {
    im_rect r = grid_focus(&v, i);
    return (im_rect){DIP(r.left), DIP(r.top), DIP(r.right), DIP(r.bottom)};
}
enum { FREE = 43 };
/* The chosen square in the middle of the grid has a digit, so that there is something to erase, and one step
   was taken back, so that there is something to undo and to redo. */
static bool begin(void) {
    const char *board = "009004012821609040030801000003450078007060400450087900000706050010305284390200700";
    uint8_t clues[81];
    for (int i = 0; i < 81; i++)
        clues[i] = board[i] - '0';
    if (game_init(&game, clues) != SOLVE_UNIQUE)
        return false;
    int edits[] = {41, FREE};
    for (int i = 0; i < 2; i++) {
        game.board.selected = edits[i];
        if (game_edit(&game, PLACE, game.answer[edits[i]], 0) != CHANGED)
            return false;
    }
    if (game_edit(&game, UNDO, 0, 0) != CHANGED)
        return false;
    game.board.selected = edits[0];
    start = game;
    return true;
}
/* The page with that puzzle, and what was opened on it. */
static bool stand(Place at, im_surface *dest, const Style *style) {
    menu_close(&v);
    calendar_close(&v);
    question_close(&v);
    cancel_press(&v);
    v.menus.alone = v.menus.bar = v.menus.swallow = false;
    v.keyboard = v.grid_keyboard = false;
    v.focus = NONE;
    v.lock = 0;
    v.last_tap = NONE;
    v.now_ms += 5000;
    v.day = (Date){2026, 11, 18};
    v.text_scale = at >= QUESTION ? 225 : 100;
    game = start;
    v.entering = at == TYPING;
    message_clear(&v);
    if (at == TYPING) { // some numbers of one's own puzzle, and the chosen square has one
        memcpy(game.clues, game.board.grid, sizeof game.clues);
        memset(game.answer, 0, sizeof game.answer);
        game.head = game.cursor = game.used = game.started = 0;
        message_say(&v, "Type");
    }
    game_pause(&game, at == PAUSED, 0);
    layout(&v);
    bool ok = true;
    if (at == BUTTON)
        v.focus = NEW_GAME, v.keyboard = true;
    else if (at == PAUSED)
        v.focus = RESUME; // as the program does it
    else if (at == HELD)
        contact(IM_POINTER_KIND_MOUSE, button(DIGIT_1), true, false);
    else if (at == LOCKED)
        v.lock = 3;
    else if (at == BAR)
        v.menus.bar = v.keyboard = true, v.focus = DIFFICULTY, v.menus.back = NONE;
    else if (at == MENU || at == MORE_MENU || at == CALENDAR)
        ok = menu_open(&v, at == MORE_MENU ? MORE : DIFFICULTY, false, true);
    else if (at == QUESTION)
        ok = question_show(&v, &(Ask){.title = "Start this puzzle again?",
                                      .text = "This clears your entries, notes and time.",
                                      .yes = "Start"});
    else if (at == WAITING)
        ok = question_show(
            &v, &(Ask){.title = "Start a new puzzle?", .text = "Making a Medium puzzle…", .moving = true});
    else if (at == FAILED)
        ok = question_show(&v, &(Ask){.title = "Start a new puzzle?",
                                      .warning = "This could not be saved. Try again.",
                                      .yes = "Try again"});
    else if (at == RESTART) { // agreed to by keyboard, and it could not be saved
        ok = question_show(&v, &(Ask){.title = "Start this puzzle again?",
                                      .text = "This clears your entries, notes and time.",
                                      .yes = "Start"});
        send((im_event){.kind = IM_KEY_DOWN, .key = 9});
        ok = ok && send((im_event){.kind = IM_KEY_DOWN, .key = 13}) == QUESTION_YES;
        send((im_event){.kind = IM_KEY_UP, .key = 13});
        question_warn(&v, "This could not be saved. Try again.");
    }
    if (ok && at == MORE_MENU)
        menu_focus(&v, 2); // the third, so that the first, the last and both beside it are others
    if (ok && (at == MENU || at == CALENDAR)) {
        size_t day = 0;
        while (v.menus.sends[day] != PICK_DAY)
            day++;
        menu_focus(&v, at == MENU ? 2 : day);
        if (at == CALENDAR)
            send((im_event){.kind = IM_KEY_DOWN, .key = 0x27});
        ok = at == MENU || v.calendar.open;
    }
    if (!ok || at < QUESTION)
        return ok;
    // It is laid out as it is drawn, has more words than this window has room for, and is in the middle of
    // them.
    ok = render(&v, dest, style, true, false);
    v.question.dialog.offset = v.question.dialog.layout.limit / 2;
    return ok;
}

static const char *command(Command c) {
    static char digit[] = "enter 1";
    static const char *const words[] = {[DIFFICULTY] = "levels",     [PAUSE] = "pause",
                                        [NEW_GAME] = "new",          [MORE] = "more",
                                        [TOOL_UNDO] = "undo",        [TOOL_REDO] = "redo",
                                        [TOOL_ERASE] = "erase",      [TOOL_NOTES] = "notes",
                                        [TOOL_CHECK] = "check",      [TOOL_HINT] = "hint",
                                        [LOCK_CELL] = "place",       [CELL] = "choose",
                                        [COLOUR_CELL] = "colour",    [PICK_LEVEL] = "pick",
                                        [PICK_DAY] = "pick day",     [START_AGAIN] = "again",
                                        [OWN_PASTE] = "paste",       [QUESTION_YES] = "start",
                                        [QUESTION_CLOSED] = "cancel"};
    if (c >= DIGIT_1 && c <= DIGIT_9) {
        digit[6] = '1' + c - DIGIT_1;
        return digit;
    }
    return (size_t)c < sizeof words / sizeof *words && words[c] ? words[c] : "?";
}
/* Whether one entry comes right after the other, with at most a line between them. */
static bool after(const im_menu *m, size_t first, size_t second) {
    if (second <= first)
        return false;
    for (size_t i = first + 1; i < second; i++)
        if (m->items[i].kind != IM_MENU_SEPARATOR)
            return false;
    return true;
}
static const char *step(int from, int to, int down) {
    return to == from + 1 ? "right" : to == from - 1 ? "left" : to == from + down ? "down" : "up";
}
/* What became of the page, or NULL. */
static const char *effect(Command c, bool key) {
    static char lock[] = "lock 1";
    if (c == RESUME)
        return "resume";
    if (c && c == was.focus && key)
        return "press";
    if (c == CELL && key)
        return step(game.board.selected, v.target, 9);
    if (c)
        return command(c);
    if (v.lock != was.lock) {
        lock[5] = '0' + v.lock;
        return v.lock ? lock : "unlock";
    }
    const im_menu *m = &v.menus.menu, *n = &was.menus.menu;
    if (was.calendar.open) {
        if (menu_shown(&v))
            return "back";
        if (!v.calendar.open)
            return "close";
        const Calendar *a = &was.calendar, *b = &v.calendar;
        int days = (int)ordinal(b->focus) - (int)ordinal(a->focus);
        if (!days)
            return NULL;
        return days == 1    ? "next day"
               : days == -1 ? "day before"
               : days == 7  ? "next week"
               : days == -7 ? "week before"
               : days > 7   ? "next month"
               : days < -7  ? "month before"
               : days < 0   ? "monday"
                            : "sunday";
    }
    if (menu_shown(&was)) {
        if (v.calendar.open)
            return "calendar";
        if (!menu_shown(&v))
            return "close";
        if (v.menus.owner != was.menus.owner)
            return "other menu";
        return m->focus == n->focus           ? NULL
               : after(m, n->focus, m->focus) ? "next"
               : after(m, m->focus, n->focus) ? "before"
               : m->focus + 1 == m->count     ? "last"
               : !m->focus                    ? "first"
                                              : "?";
    }
    if (was.question.open) {
        const im_content_dialog *a = &was.question.dialog, *b = &v.question.dialog;
        if (a->focus != b->focus)
            return "other button";
        return b->offset == a->offset         ? NULL
               : !b->offset                   ? "start of words"
               : b->offset == b->layout.limit ? "end of words"
               : b->offset < a->offset        ? "words up"
                                              : "words down";
    }
    if (menu_shown(&v))
        return v.menus.owner == MORE ? "more" : "levels";
    if (v.menus.bar != was.menus.bar)
        return v.menus.bar ? "alt" : "leave";
    if (was.menus.bar && v.focus != was.focus)
        return "other menu";
    if (was.pressed && !v.pressed && key)
        return "let go";
    if (v.focus != was.focus && key)
        return v.focus == was.focus + 1 ? "next control" : "control before";
    return NULL;
}
static bool line(Place at, const char *key, const char *what) {
    return im_print(names[at]) && im_print("\t") && im_print(key) && im_print("\t") && im_print(what) &&
           im_print("\n");
}

static bool keys(Place at, im_surface *dest, const Style *style) {
    static const struct {
        const char *name;
        uint32_t mods;
    } with[] = {{"", 0},
                {"16 ", IM_MOD_SHIFT},
                {"17 ", IM_MOD_CTRL},
                {"17 16 ", IM_MOD_CTRL | IM_MOD_SHIFT},
                {"18 ", IM_MOD_ALT}};
    bool moved = true;
    for (int k = 1; k < 255; k++)
        for (int w = 0; w < 5; w++) {
            if ((k >= SHIFT && k <= ALT && with[w].mods) || (k >= 0xa0 && k <= 0xa5))
                continue; // a key with itself, and the names of left and right that no message has
            if (moved && !stand(at, dest, style)) // most keys change nothing, and a picture takes its time
                return false;
            memcpy(&was, &v, sizeof v);
            bool shift = with[w].mods & IM_MOD_SHIFT, pad = k > 0x60 && k <= 0x69;
            im_event e = {.kind = IM_KEY_DOWN,
                          .key = k,
                          .mods = with[w].mods | (k == ALT ? IM_MOD_ALT : 0),
                          .physical_shift = shift,
                          .keypad_digit = pad ? (uint8_t)(k - 0x60) : 0};
            Command c = send(e);
            const char *what = effect(c, true);
            if (!what && k != 27) {
                e.kind = IM_KEY_UP;
                if (k == ALT)
                    e.mods = 0;
                what = effect(send(e), true);
            }
            moved = memcmp(&was, &v, sizeof v);
            char name[16], *p = name;
            for (const char *m = with[w].name; *m;)
                *p++ = *m++;
            clock_number(p, (uint64_t)k, 1);
            if (what && !line(at, name, what))
                return false;
        }
    return true;
}

static bool gestures(im_surface *dest, const Style *style) {
    static const char *const device[] = {"mouse", "touch", "pen"};
    enum {
        SQUARE,
        DIGIT,
        TWICE,
        HOLD,
        AWAY,
        INTO,
        ROW,
        DATE,
        BESIDE,
        MORE_ROW,
        MORE_BESIDE,
        DAY,
        WHEEL,
        YES,
        NO,
        OUTSIDE,
        WORDS,
        DRAG,
        MADE_NO,
        MADE_BESIDE,
        FAILED_YES,
        FAILED_NO,
        FAILED_BESIDE,
        WAYS
    };
    static const char *const way[] = {"square",
                                      "digit",
                                      "digit twice",
                                      "digit held",
                                      "digit away",
                                      "square locked",
                                      "entry",
                                      "date",
                                      "beside menu",
                                      "entry in more",
                                      "beside more",
                                      "day in calendar",
                                      "wheel in calendar",
                                      "start in question",
                                      "cancel in question",
                                      "beside question",
                                      "wheel in question",
                                      "drag in question",
                                      "cancel in waiting",
                                      "beside waiting",
                                      "again in failed",
                                      "cancel in failed",
                                      "beside failed"};
    for (int d = 0; d < 3; d++)
        for (int i = 0; i < WAYS; i++) {
            im_pointer_kind kind = d == 0   ? IM_POINTER_KIND_MOUSE
                                   : d == 1 ? IM_POINTER_KIND_TOUCH
                                            : IM_POINTER_KIND_PEN;
            Place at = i == INTO        ? LOCKED
                       : i < ROW        ? PAGE
                       : i < MORE_ROW   ? MENU
                       : i < DAY        ? MORE_MENU
                       : i < YES        ? CALENDAR
                       : i < MADE_NO    ? QUESTION
                       : i < FAILED_YES ? WAITING
                                        : FAILED;
            dest->height = at >= QUESTION ? 240 : 656;
            v.client_height = DIP(dest->height);
            if (!stand(at, dest, style))
                return false;
            bool beside = i == BESIDE || i == MORE_BESIDE;
            im_rect b = i == SQUARE || i == INTO || beside ? square(i == BESIDE                ? 80
                                                                    : i == INTO || i == SQUARE ? FREE
                                                                                               : 72)
                                                           : button(DIGIT_1 + 2);
            const Menus *m = &v.menus;
            if (i == ROW || i == DATE || i == MORE_ROW) {
                size_t row = 0;
                while (i == DATE && m->sends[row] != PICK_DAY)
                    row++;
                b = i == DATE ? m->rows[row].hint : m->rows[row + 1].label;
                b = (im_rect){b.left + m->box.left, b.top + m->box.top, b.right + m->box.left,
                              b.bottom + m->box.top};
            }
            if (i == DAY)
                b = calendar_box(&v.calendar, 12);
            const im_dialog_layout *l = &v.question.dialog.layout;
            if (i >= YES) {
                b = i == YES || i == FAILED_YES                 ? l->buttons[IM_DIALOG_PRIMARY]
                    : i == NO || i == MADE_NO || i == FAILED_NO ? l->buttons[IM_DIALOG_CLOSE]
                    : i == OUTSIDE || i == MADE_BESIDE || i == FAILED_BESIDE
                        ? (im_rect){DIP(2), DIP(20), DIP(6), DIP(24)}
                        : l->content;
                b.top += title_height(&v);
                b.bottom += title_height(&v);
            }
            if (i == TWICE) {
                contact(kind, b, true, false);
                contact(kind, b, false, false);
                v.now_ms += 100;
            }
            memcpy(&was, &v, sizeof v);
            Command c;
            if (i == WHEEL || i == WORDS) {
                if (d)
                    continue;
                if (i == WHEEL)
                    b = v.calendar.box;
                c = send((im_event){.kind = IM_POINTER_WHEEL,
                                    .dy = i == WHEEL ? 120 : -120,
                                    .x = (b.left + b.right) / 2 / IM_ONE,
                                    .y = (b.top + b.bottom) / 2 / IM_ONE});
            } else {
                contact(kind, b, true, i == TWICE);
                if (i == HOLD) {
                    v.now_ms += 500;
                    hold_step(&v);
                }
                if (i == DRAG) {
                    b.top -= DIP(60);
                    b.bottom -= DIP(60);
                    send((im_event){.kind = d ? IM_TOUCH_MOVE : IM_POINTER_MOVE,
                                    .pointer_kind = kind,
                                    .pointer_id = d ? 7 : 0,
                                    .x = (b.left + b.right) / 2 / IM_ONE,
                                    .y = (b.top + b.bottom) / 2 / IM_ONE});
                }
                c = contact(kind, i == AWAY ? square(FREE) : b, false, false);
            }
            const char *what = effect(c, false);
            char name[40], *p = name;
            for (const char *s = device[d]; *s;)
                *p++ = *s++;
            *p++ = ' ';
            for (const char *s = way[i]; *s;)
                *p++ = *s++;
            *p = 0;
            if (!line(at, name, what ? what : "nothing"))
                return false;
        }
    return true;
}

int key_list(void) {
    static uint32_t pixels[450 * 656];
    im_surface dest = {.pixels = pixels, .width = 450, .height = 656, .stride = 450, .scale = IM_ONE};
    im_appearance system;
    im_appearance_defaults(&system);
    Style style;
    appearance(&style, &system, USE_DARK);
    if (!view_init(&v, &game) || !begin())
        return 1;
    v.menus.today = today;
    v.scale = IM_ONE;
    v.client_width = DIP(450);
    for (Place at = PAGE; at < PLACES; at++) {
        dest.height = at >= QUESTION ? 240 : 656;
        v.client_height = DIP(dest.height);
        if (!keys(at, &dest, &style))
            return 2 + at;
    }
    dest.height = 656;
    v.client_height = DIP(656);
    bool ok = gestures(&dest, &style);
    view_release(&v);
    return ok ? 0 : 20;
}
