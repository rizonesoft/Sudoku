/* A page that is too tall for its window, moved by each device and by what is new on it. */
#include "window.h"
#include <impossible/text.h>

#define DIP(n) ((n) * IM_ONE)
#define PIXEL(n) ((int)((n) * v.scale / IM_ONE))
#define CHECK(x)                                                                                             \
    do {                                                                                                     \
        if (!(x)) {                                                                                          \
            tell(__LINE__);                                                                                  \
            return 1;                                                                                        \
        }                                                                                                    \
    } while (0)

static View v;
static Game game, before;
static Command command;
static uint32_t clock_ms;
static void tell(int line) {
    im_text t = {0};
    im_add(&t, "tests/scroll_tests.c line ");
    im_add_number(&t, line, 1);
    im_add(&t, "\n");
    im_print(t.data);
    im_text_free(&t);
}
/* A puzzle with one square chosen, in a window where the last 190 of the page have no room. */
static void fresh(void) {
    memset(&game, 0, sizeof game);
    for (int i = 0; i < 81; i++)
        game.answer[i] = (i / 9 * 3 + i / 27 + i % 9) % 9 + 1;
    game.board.grid[0] = game.clues[0] = game.answer[0];
    game.board.grid[80] = game.answer[80] % 9 + 1; // a wrong one
    menu_close(&v);
    question_close(&v);
    message_clear(&v);
    cancel_press(&v);
    v.calendar.open = false;
    v.entering = v.notes = v.reduced = v.keyboard = v.grid_keyboard = v.own_size = false;
    v.focus = NONE;
    v.lock = 0;
    v.client_width = v.client_height = DIP(320);
    v.page = (Scroll){0};
    clock_ms += 10000;
    v.now_ms = clock_ms;
    layout(&v);
    before = game;
}
static bool send(im_event e) {
    e.timestamp_ms = v.now_ms = clock_ms;
    bool taken = window_event(&v, &e, &command);
    layout(&v);
    return taken;
}
static bool key(int k, int mods) {
    send((im_event){.kind = IM_KEY_DOWN, .key = k, .mods = mods});
    Command got = command;
    send((im_event){.kind = IM_KEY_UP, .key = k, .mods = mods});
    return !got && !command;
}
static void wheel(int dy, int mods) {
    send((im_event){.kind = IM_POINTER_WHEEL, .dy = dy, .mods = mods, .x = PIXEL(160), .y = PIXEL(150)});
}
enum { DOWN, MOVE, UP, LOST };
static void contact(im_pointer_kind device, int what, int id, int x, int y) {
    static const im_event_kind kinds[2][4] = {
        {IM_POINTER_DOWN, IM_POINTER_MOVE, IM_POINTER_UP, IM_POINTER_CANCEL},
        {IM_TOUCH_DOWN, IM_TOUCH_MOVE, IM_TOUCH_UP, IM_TOUCH_CANCEL}};
    send((im_event){.kind = kinds[device == IM_POINTER_KIND_TOUCH][what],
                    .pointer_kind = device,
                    .pointer_id = id,
                    .mouse_button = device == IM_POINTER_KIND_MOUSE && (what == DOWN || what == UP)
                                        ? IM_MOUSE_BUTTON_PRIMARY
                                        : IM_MOUSE_BUTTON_NONE,
                    .x = PIXEL(x),
                    .y = PIXEL(y)});
}
/* Within a device pixel, and the part of one that the division leaves. */
static bool near(im_fixed a, int dips) {
    im_fixed pixel = (im_fixed)((int64_t)IM_ONE * IM_ONE / v.scale) + 2;
    return a >= DIP(dips) - pixel && a <= DIP(dips) + pixel;
}
static bool untouched(void) {
    return !memcmp(&game, &before, sizeof game) && !v.lock && !v.notes && !v.pressed && !command;
}
static const im_rect *place_of(Command c) {
    for (int i = 0; i < v.count + v.key_count; i++)
        if (element(&v, i)->button == c)
            return &element(&v, i)->box;
    return NULL;
}
static bool in_view(im_rect r) {
    im_rect room = v.page.room;
    return r.top >= room.top && r.bottom <= room.bottom;
}

static int by_wheel(void) {
    // Six notches in one event, which a 32-bit product cannot hold. The build stops at one that overflows.
    fresh();
    wheel(-720, 0);
    CHECK(v.page.offset == v.page.limit);
    wheel(720, 0);
    CHECK(!v.page.offset);
    fresh();
    im_fixed end = v.page.limit;
    CHECK(end > DIP(150) && end < DIP(200) && !v.page.offset);
    wheel(-120, 0);
    CHECK(near(v.page.offset, 48));
    wheel(-120, IM_MOD_CTRL);
    CHECK(near(v.page.offset, 48));
    wheel(120, 0);
    CHECK(!v.page.offset);
    for (int i = 0; i < 24; i++) // the parts of a notch from a touch pad, each a part of a pixel off
        wheel(-5, 0);
    CHECK(near(v.page.offset, 48));
    wheel(120, 0);
    wheel(60, 0); // above the beginning there is nothing, and nothing to catch up on
    CHECK(!v.page.offset);
    wheel(-120, 0);
    CHECK(near(v.page.offset, 48));
    wheel(-12000, 0);
    CHECK(v.page.offset == end);
    wheel(120, 0);
    CHECK(near(v.page.offset, (end - DIP(48)) / IM_ONE) || near(v.page.offset, (end - DIP(48)) / IM_ONE + 1));
    CHECK(untouched());
    return 0;
}
static int by_key(void) {
    enum { PAGE_UP = 0x21, PAGE_DOWN, END, HOME };
    fresh();
    v.client_height = DIP(312);
    layout(&v);
    CHECK(key(PAGE_DOWN, 0) && near(v.page.offset, 152)); // the room of 200 without a notch
    CHECK(key(PAGE_UP, 0) && !v.page.offset);
    for (int mods = IM_MOD_SHIFT; mods; mods = mods == IM_MOD_SHIFT  ? IM_MOD_CTRL
                                               : mods == IM_MOD_CTRL ? IM_MOD_ALT
                                                                     : 0) {
        key(END, mods);
        CHECK(!v.page.offset);
    }
    CHECK(key(END, 0) && v.page.offset == v.page.limit);
    CHECK(key(PAGE_DOWN, 0) && v.page.offset == v.page.limit);
    CHECK(key(HOME, 0) && !v.page.offset && untouched());
    // Shift and a digit of the keypad comes as one of these keys without Shift, and locks its digit.
    static const int navigation[] = {END, 40, PAGE_DOWN, 37, 12, 39, HOME, 38, PAGE_UP};
    wheel(-60, 0);
    im_fixed at = v.page.offset;
    for (int d = 1; d <= 9; d++) {
        send((im_event){
            .kind = IM_KEY_DOWN, .key = navigation[d - 1], .physical_shift = true, .keypad_digit = d});
        CHECK(v.lock == d && at && v.page.offset == at);
    }
    // Without Shift it is the key that it says.
    send((im_event){.kind = IM_KEY_DOWN, .key = HOME, .keypad_digit = 7});
    CHECK(!v.page.offset && v.lock == 9);
    return 0;
}
static int by_bar(void) {
    fresh();
    im_rect bar = page_bar(&v), room = v.page.room;
    CHECK(bar.top == room.top && bar.right <= DIP(320) && bar.bottom < room.bottom);
    int y = bar.top / IM_ONE + 5;
    contact(IM_POINTER_KIND_MOUSE, DOWN, 1, 316, y);
    CHECK(!v.page.offset); // held where it was taken
    contact(IM_POINTER_KIND_MOUSE, MOVE, 1, 10, y + 20);
    im_rect now = page_bar(&v);
    CHECK(now.top >= bar.top + DIP(18) && now.top <= bar.top + DIP(22) && v.page.offset > DIP(20));
    contact(IM_POINTER_KIND_MOUSE, MOVE, 1, 10, 5000);
    CHECK(v.page.offset == v.page.limit && page_bar(&v).bottom == room.bottom);
    contact(IM_POINTER_KIND_MOUSE, UP, 1, 200, 150); // over a square
    CHECK(untouched() && !v.page.dragged);
    contact(IM_POINTER_KIND_MOUSE, MOVE, 1, 316, y);
    CHECK(v.page.offset == v.page.limit);
    contact(IM_POINTER_KIND_MOUSE, DOWN, 1, 316, 150); // beside it: its middle comes there
    now = page_bar(&v);
    CHECK((now.top + now.bottom) / 2 >= DIP(148) && (now.top + now.bottom) / 2 <= DIP(152));
    send((im_event){.kind = IM_WINDOW_FOCUS_LOST});
    im_fixed at = v.page.offset;
    contact(IM_POINTER_KIND_MOUSE, MOVE, 1, 316, 80);
    CHECK(v.page.offset == at);
    send((im_event){.kind = IM_POINTER_DOWN,
                    .pointer_kind = IM_POINTER_KIND_MOUSE,
                    .mouse_button = IM_MOUSE_BUTTON_SECONDARY,
                    .x = PIXEL(316),
                    .y = PIXEL(80)});
    CHECK(v.page.offset == at && !v.page.dragged && untouched());
    return 0;
}

/* A drag from each kind of place, ended in each way, plays nothing and scrolls. A short one is a press. */
static int by_finger(void) {
    enum { LIFTED, CAPTURE, FOCUS, SCALE, SESSION, SECOND, BACK, WAYS };
    static const im_pointer_kind devices[] = {IM_POINTER_KIND_TOUCH, IM_POINTER_KIND_PEN};
    for (int d = 0; d < 2; d++)
        for (int from = 0; from < 5; from++)
            for (int way = 0; way < WAYS; way++) {
                fresh();
                im_pointer_kind device = devices[d];
                v.reduced = true; // it stands still when the finger goes
                if (from == 3) {
                    message_say(&v, "Everything is right so far.");
                    v.hint_cell = -1;
                    layout(&v);
                }
                if (from) // the tools, the keys and the message are at the end
                    key(0x23, 0);
                im_rect r = from == 0   ? grid_cell(v.grid, 0)
                            : from == 1 ? *place_of(TOOL_NOTES)
                            : from == 2 ? *place_of(DIGIT_1 + 4)
                            : from == 3 ? *place_of(SAY_CLOSE)
                                        : grid_cell(v.grid, 80);
                int x = (r.left + r.right) / (2 * IM_ONE), y = (r.top + r.bottom) / (2 * IM_ONE);
                CHECK(in_view(r));
                im_fixed start = v.page.offset;
                before = game;
                contact(device, DOWN, 7, x, y);
                int step = from ? 10 : -10; // away from the end that it is at
                contact(device, MOVE, 7, x, y + step);
                CHECK(v.page.moving && !v.pressed);
                contact(device, MOVE, 7, x, y + 4 * step);
                CHECK(near(v.page.offset - start, from ? -40 : 40));
                im_fixed at = v.page.offset;
                if (way == CAPTURE)
                    contact(device, LOST, 7, x, y);
                else if (way == FOCUS)
                    send((im_event){.kind = IM_WINDOW_FOCUS_LOST});
                else if (way == SCALE)
                    send((im_event){.kind = IM_DPI_CHANGED});
                else if (way == SESSION)
                    send((im_event){.kind = IM_SESSION_LOCK_CHANGED});
                else if (way == SECOND) {
                    contact(device, DOWN, 8, 160, 100);
                    contact(device, MOVE, 8, 160, 180);
                    CHECK(v.page.offset == at && untouched());
                    contact(device, UP, 8, 160, 180);
                } else if (way == BACK) {
                    contact(device, MOVE, 7, x, y);
                    CHECK(v.page.offset == start);
                    at = start;
                }
                CHECK(untouched());
                if (way == FOCUS || way == SCALE || way == SESSION) {
                    contact(device, MOVE, 7, x, y);
                    CHECK(v.page.offset == at && untouched());
                }
                if (way != CAPTURE)
                    contact(device, UP, 7, x, way == BACK || way > CAPTURE ? y : y + 4 * step);
                CHECK(v.page.offset == at && untouched() && !v.page.moving && !v.page.run.active);
                CHECK(message_shown(&v) == (from == 3));
                // The next one is a new one.
                fresh();
                contact(device, DOWN, 9, 160, 100);
                contact(device, MOVE, 9, 163, 105);
                CHECK(!v.page.offset && v.pressed);
                contact(device, UP, 9, 163, 105);
                CHECK(command == CELL && !v.page.offset);
            }
    return 0;
}
static int running_on(void) {
    for (int way = 0; way < 6; way++) {
        fresh();
        v.reduced = way == 1;
        for (int i = 0; i <= 5; i++) {
            contact(IM_POINTER_KIND_TOUCH, i ? MOVE : DOWN, 3, 160, 230 - 8 * i);
            clock_ms += 8;
        }
        clock_ms -= 8;
        contact(IM_POINTER_KIND_TOUCH, UP, 3, 160, 190);
        im_fixed at = v.page.offset, last = at;
        CHECK(near(at, 40) && v.page.run.active == (way != 1) && untouched());
        CHECK(way == 1 || next_frame(&v) == 16);
        if (way == 2)
            CHECK(menu_open(&v, MORE, false, false));
        else if (way == 3)
            game_pause(&game, true, 0);
        else if (way == 4)
            contact(IM_POINTER_KIND_TOUCH, DOWN, 4, 160, 150);
        else if (way == 5)
            send((im_event){.kind = IM_WINDOW_FOCUS_LOST});
        layout(&v);
        last = v.page.offset;
        CHECK(v.page.run.active == !way);
        for (int i = 0; i < 400; i++) {
            v.now_ms = clock_ms += 16;
            page_step(&v);
            layout(&v);
            CHECK(v.page.offset >= last && v.page.offset <= v.page.limit);
            CHECK(!way || v.page.offset == last);
            last = v.page.offset;
        }
        CHECK(!v.page.run.active && (way || last > at + DIP(20)));
        menu_close(&v);
        game.paused = false;
    }
    return 0;
}
/* What is new comes into view, and only then. */
static int following(void) {
    fresh();
    for (int k = 37; k <= 40; k++)
        for (int i = 0; i < 9; i++) {
            send((im_event){.kind = IM_KEY_DOWN, .key = k});
            CHECK(command == CELL);
            game.board.selected = v.target;
            layout(&v);
            CHECK(in_view(grid_cell(v.grid, v.target)));
        }
    for (int back = 0; back < 2; back++) {
        fresh();
        message_say(&v, "Everything is right so far.");
        layout(&v);
        int stops = 0;
        do {
            send((im_event){.kind = IM_KEY_DOWN, .key = 9, .mods = back ? IM_MOD_SHIFT : 0});
            const im_rect *r = place_of(v.focus);
            CHECK(r && (v.focus <= MORE || in_view(*r)));
            stops++;
        } while (v.focus != SAY_CLOSE && stops < 40);
        CHECK(v.focus == SAY_CLOSE);
    }
    fresh();
    wheel(-120, 0);
    im_fixed at = v.page.offset;
    layout(&v);
    CHECK(at && v.page.offset == at); // nothing pulls it back
    message_say(&v, "Everything is right so far.");
    layout(&v);
    CHECK(in_view(v.notice) && v.page.offset > at);
    wheel(12000, 0);
    CHECK(!v.page.offset); // nor to a message that has been seen
    message_say(&v, "Everything is right so far.");
    layout(&v);
    CHECK(in_view(v.notice)); // the same words again are new
    message_clear(&v);
    layout(&v);
    CHECK(in_view(grid_cell(v.grid, 0)));
    im_text longest = {0};
    for (int i = 0; i < 16; i++)
        im_add(&longest, "In row 6 every other empty square rules out 4. ");
    message_say(&v, longest.data);
    im_text_free(&longest);
    layout(&v);
    CHECK(v.notice.bottom - v.notice.top > DIP(200) && v.notice.top >= DIP(72) && v.notice.top <= DIP(81));
    message_clear(&v);
    layout(&v);
    CHECK(in_view(grid_cell(v.grid, 0)));
    // The focus first, and then the square.
    v.focus = DIGIT_1 + 3;
    v.keyboard = true;
    layout(&v);
    CHECK(in_view(*place_of(v.focus)) && !in_view(grid_cell(v.grid, 0)));
    message_say(&v, "Everything is right so far.");
    layout(&v);
    CHECK(in_view(v.notice));
    message_clear(&v);
    layout(&v);
    CHECK(in_view(*place_of(v.focus)));
    // A pause brings its button, and its end the square.
    fresh();
    key(0x23, 0);
    CHECK(!in_view(grid_cell(v.grid, 0)));
    game_pause(&game, true, 0);
    layout(&v);
    CHECK(in_view(*place_of(RESUME)));
    at = v.page.offset;
    wheel(-120, 0);
    key(0x23, 0);
    contact(IM_POINTER_KIND_TOUCH, DOWN, 1, 30, 200);
    contact(IM_POINTER_KIND_TOUCH, MOVE, 1, 30, 100);
    contact(IM_POINTER_KIND_TOUCH, UP, 1, 30, 100);
    CHECK(v.page.offset == at && !command);
    game_pause(&game, false, 0);
    layout(&v);
    CHECK(in_view(grid_cell(v.grid, 0)));
    // A key that plays shows its square, and a press on a digit's key does not move the page.
    key(0x23, 0);
    at = v.page.offset;
    im_rect five = *place_of(DIGIT_1 + 4);
    contact(IM_POINTER_KIND_MOUSE, DOWN, 1, (five.left + five.right) / (2 * IM_ONE), five.top / IM_ONE + 9);
    contact(IM_POINTER_KIND_MOUSE, UP, 1, (five.left + five.right) / (2 * IM_ONE), five.top / IM_ONE + 9);
    CHECK(command == DIGIT_1 + 4 && v.page.offset == at);
    send((im_event){.kind = IM_KEY_DOWN, .key = '5'});
    CHECK(command == DIGIT_1 + 4 && in_view(grid_cell(v.grid, 0)));
    // A shorter page ends where it ends, and one with room for all of it never moves.
    fresh();
    key(0x23, 0);
    v.client_height = DIP(400);
    layout(&v);
    CHECK(v.page.offset == v.page.limit && v.page.limit > 0);
    v.client_height = DIP(510);
    layout(&v);
    CHECK(!v.page.offset && !v.page.limit && v.grid.top == DIP(76));
    wheel(-120, 0);
    key(0x23, 0);
    v.focus = DIGIT_9;
    v.keyboard = true;
    layout(&v);
    CHECK(!v.page.offset && v.grid.top == DIP(76));
    return 0;
}

/* Lets a finger go in the middle of a drag, so that the page runs on. */
static void fling(void) {
    for (int i = 0; i <= 5; i++) {
        contact(IM_POINTER_KIND_TOUCH, i ? MOVE : DOWN, 3, 160, 230 - 8 * i);
        clock_ms += 8;
    }
    clock_ms -= 8;
    contact(IM_POINTER_KIND_TOUCH, UP, 3, 160, 190);
}
/* What the page has at a place of the window, from the boxes alone. */
static bool under(int x, int y, Command on, int square) {
    int found = -1;
    Command control = NONE;
    im_fixed at_x = dip(&v, PIXEL(x)), at_y = dip(&v, PIXEL(y));
    im_rect room = v.page.room;
    bool inside = at_y >= room.top && at_y < room.bottom;
    for (int i = 0; inside && i < 81; i++) {
        im_rect r = grid_cell(v.grid, i);
        if (at_x >= r.left && at_x < r.right && at_y >= r.top && at_y < r.bottom)
            found = i;
    }
    for (int i = 0; i < v.count + v.key_count; i++) {
        const Element *e = element(&v, i);
        if (e->button && (inside || e->pinned) && at_x >= e->box.left && at_x < e->box.right &&
            at_y >= e->box.top && at_y < e->box.bottom)
            control = e->button;
    }
    return found == square && (control ? control : found >= 0 ? CELL : NONE) == on;
}
/* A page that moves takes the pointer's place from under it, and what moves it ends what moved it before. */
static int letting_go(void) {
    enum { WHEEL, KEY, FINGER, THUMBDRAG };
    for (int way = 0; way < 4; way++)
        for (int over = 0; over < 2; over++) {
            fresh();
            wheel(-1200, 0); // so far that the tools are seen too
            im_rect r = over ? *place_of(TOOL_NOTES) : grid_cell(v.grid, 80);
            int x = (r.left + r.right) / (2 * IM_ONE), y = r.top / IM_ONE + 9;
            contact(IM_POINTER_KIND_MOUSE, MOVE, 1, x, y);
            CHECK(over ? v.hover == TOOL_NOTES : v.hovered_cell == 80);
            im_event e = {.kind = IM_POINTER_WHEEL, .dy = 120, .timestamp_ms = clock_ms, .y = PIXEL(150)};
            if (way == KEY)
                e = (im_event){.kind = IM_KEY_DOWN, .key = 0x24};
            else if (way == FINGER) {
                contact(IM_POINTER_KIND_TOUCH, DOWN, 3, 160, 100);
                e = (im_event){.kind = IM_TOUCH_MOVE,
                               .pointer_kind = IM_POINTER_KIND_TOUCH,
                               .pointer_id = 3,
                               .x = PIXEL(160),
                               .y = PIXEL(140)};
                v.hovered_cell = over ? -1 : 80;
                v.hover = over ? TOOL_NOTES : NONE;
            } else if (way == THUMBDRAG) {
                contact(IM_POINTER_KIND_MOUSE, DOWN, 1, 316, page_bar(&v).top / IM_ONE + 5);
                e = (im_event){.kind = IM_POINTER_MOVE, .pointer_id = 1, .x = PIXEL(316), .y = PIXEL(80)};
                v.hovered_cell = over ? -1 : 80;
                v.hover = over ? TOOL_NOTES : NONE;
            }
            im_fixed top = v.grid.top, at = v.page.offset;
            Command was = v.hover;
            int square = v.hovered_cell;
            CHECK(window_event(&v, &e, &command) && v.page.offset < at);
            layout(&v);
            CHECK(!v.pressed && v.grid.top == top + at - v.page.offset);
            if (way == WHEEL || way == KEY) { // the pointer stands still, over something else
                CHECK(v.hover != was || v.hovered_cell != square);
                CHECK(under(x, y, v.hover, v.hovered_cell));
            } else
                CHECK(v.hover == NONE && v.hovered_cell == -1);
        }
    // So it is when the keyboard or a frame moves the page. A pointer that has left is over nothing.
    for (int left = 0; left < 2; left++) {
        fresh();
        contact(IM_POINTER_KIND_MOUSE, MOVE, 1, 160, 200);
        CHECK(under(160, 200, v.hover, v.hovered_cell) && v.hovered_cell >= 0);
        int square = v.hovered_cell;
        if (left)
            send((im_event){.kind = IM_POINTER_LEAVE, .pointer_id = 1});
        page_show(&v, (im_rect){0, DIP(300), DIP(320), DIP(432)});
        layout(&v);
        CHECK(v.page.offset && v.hovered_cell != square);
        CHECK(left ? !v.hover && v.hovered_cell < 0 : under(160, 200, v.hover, v.hovered_cell));
    }
    // At its end the page does not move, and the pointer stays where it is.
    fresh();
    key(0x23, 0);
    im_rect notes = *place_of(TOOL_NOTES);
    contact(IM_POINTER_KIND_MOUSE, MOVE, 1, notes.left / IM_ONE + 20, notes.top / IM_ONE + 9);
    wheel(-120, 0);
    CHECK(v.hover == TOOL_NOTES);
    for (int way = 0; way < 4; way++) {
        fresh();
        fling();
        CHECK(v.page.run.active);
        im_fixed at = v.page.offset;
        if (way == WHEEL) { // covered, it stops in the next step
            CHECK(menu_open(&v, MORE, false, false));
            v.now_ms = clock_ms += 16;
            page_step(&v);
            CHECK(v.page.offset == at);
        } else if (way == KEY)
            window_event(&v, &(im_event){.kind = IM_KEY_DOWN, .key = 0x22}, &command);
        else if (way == FINGER)
            page_show(&v, grid_cell(v.grid, 0));
        else
            contact(IM_POINTER_KIND_MOUSE, DOWN, 1, 316, page_bar(&v).top / IM_ONE + 5);
        CHECK(!v.page.run.active);
    }
    // A second finger comes while the first presses a digit. The first still moves the page, and enters
    // nothing.
    for (im_pointer_kind device = IM_POINTER_KIND_TOUCH; device <= IM_POINTER_KIND_PEN; device++) {
        fresh();
        key(0x23, 0);
        before = game;
        im_rect five = *place_of(DIGIT_1 + 4);
        int x = (five.left + five.right) / (2 * IM_ONE), y = five.top / IM_ONE + 5;
        im_fixed was = v.page.offset;
        contact(device, DOWN, 7, x, y);
        CHECK(v.pressed == DIGIT_1 + 4);
        contact(IM_POINTER_KIND_TOUCH, DOWN, 8, 160, 100);
        contact(IM_POINTER_KIND_TOUCH, MOVE, 8, 160, 140);
        CHECK(v.page.offset == was && v.pressed == DIGIT_1 + 4);
        contact(device, MOVE, 7, x, y + 12);
        CHECK(v.page.moving && !v.pressed && near(was - v.page.offset, 12));
        contact(device, UP, 7, x, y + 12);
        contact(IM_POINTER_KIND_TOUCH, UP, 8, 160, 140);
        CHECK(untouched() && !v.page.touched);
        // The next one is a new one.
        was = v.page.offset;
        contact(IM_POINTER_KIND_TOUCH, DOWN, 9, 160, 100);
        contact(IM_POINTER_KIND_TOUCH, MOVE, 9, 160, 120);
        CHECK(near(was - v.page.offset, 20));
    }
    // A menu that opens meanwhile has the rest of the contact, and the one after it is a new one too.
    fresh();
    contact(IM_POINTER_KIND_TOUCH, DOWN, 7, 160, 200);
    CHECK(menu_open(&v, MORE, false, false));
    contact(IM_POINTER_KIND_TOUCH, UP, 7, 160, 200);
    menu_close(&v);
    layout(&v);
    contact(IM_POINTER_KIND_TOUCH, DOWN, 9, 160, 200);
    contact(IM_POINTER_KIND_TOUCH, MOVE, 9, 160, 170);
    CHECK(near(v.page.offset, 30));
    // Windows took the finger away. The next one is a new one, and a third does not disturb it.
    fresh();
    contact(IM_POINTER_KIND_TOUCH, DOWN, 7, 160, 200);
    contact(IM_POINTER_KIND_TOUCH, MOVE, 7, 160, 180);
    send((im_event){.kind = IM_WINDOW_FOCUS_LOST});
    im_fixed at = v.page.offset;
    contact(IM_POINTER_KIND_TOUCH, DOWN, 9, 160, 200);
    contact(IM_POINTER_KIND_TOUCH, MOVE, 9, 160, 170);
    CHECK(near(v.page.offset - at, 30));
    contact(IM_POINTER_KIND_TOUCH, DOWN, 8, 160, 100);
    contact(IM_POINTER_KIND_TOUCH, MOVE, 8, 160, 180);
    CHECK(near(v.page.offset - at, 30));
    contact(IM_POINTER_KIND_TOUCH, MOVE, 9, 160, 160);
    CHECK(near(v.page.offset - at, 40));
    // What a part of a notch has left over is not the finger's, also in the events of old touch screens.
    fresh();
    wheel(-120, 0);
    wheel(-1, 0);
    at = v.page.offset;
    for (int i = 0; i < 4; i++)
        send((im_event){.kind = i ? IM_TOUCH_MOVE : IM_TOUCH_DOWN,
                        .pointer_id = 2,
                        .x = PIXEL(160),
                        .y = PIXEL(200 - 10 * i)});
    CHECK(near(v.page.offset - at, 30));
    // The bar can always be taken.
    fresh();
    v.page.limit = DIP(4000);
    CHECK(page_bar(&v).bottom - page_bar(&v).top == DIP(24));
    return 0;
}
/* The focus moves the page as far as it takes, once, and not for what stands beside the page. */
static int as_far_as_it_takes(void) {
    fresh();
    game_pause(&game, true, 0);
    layout(&v);
    CHECK(!v.page.offset && in_view(*place_of(RESUME)));
    game_pause(&game, false, 0);
    fresh();
    page_show(&v, (im_rect){0, DIP(300), DIP(320), DIP(432)}); // the tools are seen, the keys are not
    v.keyboard = true;
    layout(&v);
    im_fixed at = v.page.offset;
    CHECK(at > DIP(150) && in_view(*place_of(TOOL_NOTES)) && !in_view(*place_of(DIGIT_9)));
    v.focus = TOOL_NOTES;
    layout(&v);
    CHECK(v.page.offset == at);
    v.focus = MORE;
    layout(&v);
    CHECK(v.page.offset == at);
    v.focus = DIGIT_9;
    layout(&v);
    CHECK(v.page.offset > at);
    wheel(12000, 0);
    CHECK(!v.page.offset && v.focus == DIGIT_9);
    return 0;
}

/* With the largest text a small window has too little left between the row and the foot. Then the foot goes
   with the page and is a part of it in everything. */
static int foot_too(void) {
    int seen = 0;
    static im_rect boxes[2][2];
    for (int turn = 0; turn < 2; turn++)
        for (int k = 0; k < 160; k++) {
            int high = 312 + (turn ? 159 - k : k);
            fresh();
            v.text_scale = 225;
            v.client_height = DIP(high);
            layout(&v);
            const Scroll *p = &v.page;
            CHECK(p->room.bottom - p->room.top >= DIP(160) && p->foot_stays == (p->room.bottom < DIP(high)));
            seen |= 1 << p->foot_stays;
            if (!k || k == 159) { // coming back gives what was there
                im_rect *was = boxes[high == 312], now[2] = {*place_of(MORE), v.nodes[v.count - 1].box};
                CHECK(!turn || !memcmp(was, now, sizeof now));
                memcpy(was, now, sizeof now);
            }
        }
    CHECK(seen == 3 && !v.page.foot_stays);
    // It is at the end of the page, whole, and nothing is under it.
    const Element *foot = &v.nodes[v.count - 1];
    CHECK(!foot->pinned && !in_view(foot->box));
    key(0x23, 0);
    foot = &v.nodes[v.count - 1];
    CHECK(in_view(foot->box) && foot->box.bottom > DIP(296) && foot->box.top >= v.digits.bottom);
    // What is seen of the focus or the square stays seen in a window or with a text of another size.
    for (int focus = 0; focus < 2; focus++)
        for (int large = 0; large < 2; large++) {
            fresh();
            v.text_scale = 100;
            v.client_height = DIP(620);
            game.board.selected = 80;
            v.keyboard = focus;
            v.focus = focus ? DIGIT_9 : NONE;
            layout(&v);
            CHECK(!v.page.limit || in_view(focus ? *place_of(DIGIT_9) : grid_cell(v.grid, 80)));
            v.client_height = DIP(320);
            v.text_scale = large ? 225 : 100;
            layout(&v);
            CHECK(v.page.offset && in_view(focus ? *place_of(DIGIT_9) : grid_cell(v.grid, 80)));
            key(0x24, 0); // what was scrolled away stays away
            CHECK(!in_view(focus ? *place_of(DIGIT_9) : grid_cell(v.grid, 80)));
            v.client_height = DIP(330);
            layout(&v);
            CHECK(!v.page.offset);
        }
    v.text_scale = 100;
    return 0;
}

static Style style;
static uint32_t pixels[2][320 * 320];
static bool paint(int n) {
    im_surface s = {.pixels = pixels[n], .width = 320, .height = 320, .stride = 320, .scale = IM_ONE};
    return render(&v, &s, &style, true, false);
}
/* What changes with nobody moving: the width of the window and the text size of Windows. */
static int moved_alone(void) {
    for (int focus = 0; focus < 2; focus++) { // a wider window has a larger grid, and all under it goes down
        fresh();
        game.board.selected = focus ? 0 : 40;
        v.keyboard = focus;
        v.focus = focus ? DIGIT_9 : NONE;
        layout(&v);
        const im_rect *key = place_of(DIGIT_9);
        if (focus) {
            page_show(&v, *key);
            layout(&v);
        }
        int last = v.page.offset;
        for (int wide = 320; wide <= 460; wide += 10) {
            v.client_width = DIP(wide);
            layout(&v);
            CHECK(in_view(focus ? *place_of(DIGIT_9) : grid_cell(v.grid, 40)));
        }
        CHECK(v.page.offset > last);
        key = place_of(DIGIT_9);
        v.keyboard = false; // to let go of the keyboard moves nothing
        last = v.page.offset;
        layout(&v);
        CHECK(v.page.offset == last);
    }
    // The pointer stands still, the tools go into two lines, and what is under it now is what it points at.
    fresh();
    v.client_height = DIP(1200);
    layout(&v);
    CHECK(!page_scrolls(&v));
    int other = 0;
    for (int tool = TOOL_UNDO; tool <= TOOL_HINT; tool++) {
        v.text_scale = 100;
        layout(&v);
        im_rect r = *place_of((Command)tool);
        int x = (r.left + r.right) / (2 * IM_ONE), y = (r.top + r.bottom) / (2 * IM_ONE);
        contact(IM_POINTER_KIND_MOUSE, MOVE, 1, x, y);
        CHECK(v.hover == (command_enabled(&v, (Command)tool) ? (Command)tool : NONE));
        v.text_scale = 225;
        layout(&v);
        Command on = NONE;
        for (int i = 0; i < v.count + v.key_count; i++) {
            const Element *e = element(&v, i);
            if (e->button && command_enabled(&v, e->button) && x * IM_ONE >= e->box.left &&
                x * IM_ONE < e->box.right && y * IM_ONE >= e->box.top && y * IM_ONE < e->box.bottom)
                on = e->button;
        }
        CHECK(v.hover == (on ? on : v.hovered_cell >= 0 ? CELL : NONE));
        other += on != (Command)tool;
    }
    CHECK(other > 0);
    // Whoever moves the page keeps it: larger text does not take it to the chosen square, and the finger goes
    // on.
    int tried = 0;
    for (int way = 0; way < 3; way++)
        for (int square = 0; square < 81; square++) {
            fresh();
            v.text_scale = 100;
            game.board.selected = square;
            layout(&v);
            im_rect bar = page_bar(&v);
            int x = bar.left / IM_ONE + 1, y = bar.top / IM_ONE + 4;
            if (way == 2) {
                contact(IM_POINTER_KIND_MOUSE, DOWN, 3, x, y);
                contact(IM_POINTER_KIND_MOUSE, MOVE, 3, x, y + 6);
            } else if (way == 1)
                fling();
            else
                for (int i = 0; i <= 3; i++)
                    contact(IM_POINTER_KIND_TOUCH, i ? MOVE : DOWN, 3, 160, 230 - 8 * i);
            im_rect cell = grid_cell(v.grid, square);
            if (!in_view(cell))
                continue;
            im_fixed was = v.page.offset;
            CHECK(was > 0);
            v.text_scale = 225;
            layout(&v);
            tried++;
            CHECK(v.page.offset == was);
            if (way == 1) {
                CHECK(v.page.run.active);
                continue;
            }
            CHECK(way ? v.page.dragged : v.page.moving);
            if (way)
                contact(IM_POINTER_KIND_MOUSE, MOVE, 3, x, 250); // the row above it is higher now
            else
                contact(IM_POINTER_KIND_TOUCH, MOVE, 3, 160, 190);
            CHECK(v.page.offset > was);
        }
    CHECK(tried > 60);
    // The focus of the keyboard stays in view all the same, whoever moves the page.
    int went = 0;
    for (int way = 0; way < 2; way++)
        for (Command c = TOOL_UNDO; c <= DIGIT_9; c++) {
            fresh();
            v.text_scale = 100;
            layout(&v);
            key(0x23, 0); // the tools and the keys are at the end
            for (int i = 0; i <= 5; i++, clock_ms += 8)
                contact(IM_POINTER_KIND_TOUCH, i ? MOVE : DOWN, 3, 160, 130 + 8 * i);
            if (way)
                contact(IM_POINTER_KIND_TOUCH, UP, 3, 160, 170);
            const im_rect *at = place_of(c);
            if (!command_enabled(&v, c) || !in_view(*at))
                continue;
            v.keyboard = true; // as if it had the focus since before the movement
            v.focus = v.page.focus = c;
            page_seen(&v);
            CHECK(way ? v.page.run.active : v.page.moving);
            im_fixed was = v.page.offset;
            v.text_scale = 225;
            layout(&v);
            CHECK(in_view(*place_of(c)));
            went += v.page.offset != was;
        }
    CHECK(went > 0);
    // A key that goes away in the frame in which its hold would be over has locked nothing.
    for (int moves = 0; moves < 2; moves++) {
        fresh();
        v.text_scale = 100;
        CHECK(paint(0));
        key(0x23, 0);
        im_rect r = *place_of(DIGIT_1 + 4);
        contact(IM_POINTER_KIND_PEN, DOWN, 2, (r.left + r.right) / (2 * IM_ONE),
                (r.top + r.bottom) / (2 * IM_ONE));
        CHECK(v.pressed == DIGIT_1 + 4);
        clock_ms += 470;
        v.now_ms = clock_ms;
        v.text_scale = moves ? 225 : 100;
        CHECK(paint(0) && v.lock == (moves ? 0 : 5) && v.pressed == (moves ? NONE : DIGIT_1 + 4));
    }
    v.text_scale = 100;
    return 0;
}
/* The row, the foot and what lies over the page hide it, also from a press. */
static int covered(void) {
    fresh();
    key(0x23, 0);
    im_rect gone = *place_of(TOOL_UNDO);
    key(0x24, 0);
    CHECK(gone.bottom < DIP(320));
    wheel(-120, 0);
    wheel(-60, 0);
    CHECK(!in_view(grid_cell(v.grid, 0)));
    for (int y = 0; y < 320; y++)
        for (int x = 0; x < 320; x += 8) {
            bool page = y >= 72 && y < 280;
            int cell = grid_hit(&v, x, y);
            CHECK(page || cell < 0);
            contact(IM_POINTER_KIND_PEN, DOWN, 2, x, y);
            CHECK(page || v.pressed == NONE || v.pressed <= MORE);
            contact(IM_POINTER_KIND_PEN, LOST, 2, x, y);
        }
    // Nothing of the page shows in the row or the foot, and they stay whole.
    fresh();
    CHECK(paint(0));
    key(0x23, 0);
    CHECK(paint(1) && !memcmp(pixels[0], pixels[1], sizeof pixels[0][0] * 320 * 72) &&
          !memcmp(pixels[0] + 320 * 280, pixels[1] + 320 * 280, sizeof pixels[0][0] * 320 * 40));
    int bright[2] = {0};
    for (int y = 32; y < 320; y++)
        for (int x = 0; x < 320; x++)
            if (y < 72 || y >= 280)
                bright[y >= 280] += (pixels[0][y * 320 + x] >> 8 & 255) > 120;
    CHECK(bright[0] > 100 && bright[1] > 40);
    // A menu is drawn over the foot.
    CHECK(menu_open(&v, DIFFICULTY, false, false) && paint(0) && v.menus.box.bottom > DIP(290));
    int apart = 0;
    for (int x = v.menus.box.left / IM_ONE + 8; x < v.menus.box.right / IM_ONE - 8; x++)
        apart += pixels[0][286 * 320 + x] != pixels[1][286 * 320 + x];
    CHECK(apart > 100);
    for (int over = 0; over < 5; over++) {
        im_rect box = {0};
        for (int n = 0; n < 2; n++) {
            fresh();
            if (n)
                wheel(-120, 0);
            im_fixed at = v.page.offset;
            static Element out[QUESTION_NODES];
            v.reduced = true;
            if (over < 2)
                CHECK(menu_open(&v, over ? MORE : DIFFICULTY, false, false));
            else if (over == 2)
                CHECK(calendar_open(&v));
            else
                CHECK(question_show(&v, &(Ask){.title = "New puzzle?",
                                               .text = "The puzzle you began will be replaced.",
                                               .yes = "Replace",
                                               .no = "Cancel"}));
            layout(&v);
            if (over > 2)
                CHECK(question_elements(&v, out) > 1);
            box = over < 2 ? v.menus.box : over == 2 ? v.calendar.box : out[1].box;
            CHECK(v.page.offset == at && paint(n));
            if (over == 4) { // nothing goes through
                send((im_event){.kind = IM_KEY_DOWN, .key = 0x23});
                wheel(-120, 0);
                contact(IM_POINTER_KIND_TOUCH, DOWN, 1, 20, 270);
                contact(IM_POINTER_KIND_TOUCH, MOVE, 1, 20, 100);
                contact(IM_POINTER_KIND_TOUCH, UP, 1, 20, 100);
                CHECK(v.page.offset == at);
            }
        }
        for (int y = box.top / IM_ONE + 4; y < box.bottom / IM_ONE - 4; y++)
            for (int x = box.left / IM_ONE + 4; x < box.right / IM_ONE - 4; x++)
                CHECK(pixels[0][y * 320 + x] == pixels[1][y * 320 + x]);
    }
    return 0;
}

/* A finger that rests on a digit's key locks it. When it then moves the page, the lock is as it was. */
static int held_then_moved(void) {
    static const im_pointer_kind devices[] = {IM_POINTER_KIND_TOUCH, IM_POINTER_KIND_PEN};
    for (int d = 0; d < 2; d++)
        for (int lock = 0; lock < 3; lock++) // none, another digit, the same
            for (int late = 0; late < 2; late++)
                for (int moves = 0; moves < 2; moves++) {
                    fresh();
                    v.reduced = true;
                    key(0x23, 0);
                    int had = v.lock = lock == 1 ? 2 : lock == 2 ? 5 : 0;
                    layout(&v);
                    im_rect r = *place_of(DIGIT_1 + 4);
                    int x = (r.left + r.right) / (2 * IM_ONE), y = (r.top + r.bottom) / (2 * IM_ONE);
                    contact(devices[d], DOWN, 7, x, y);
                    uint32_t wait = hold_delay(&v);
                    CHECK(wait > 100);
                    clock_ms += late ? wait : wait - 1;
                    v.now_ms = clock_ms;
                    hold_step(&v);
                    int held = !late ? had : lock == 2 ? 0 : 5;
                    CHECK(v.lock == held);
                    im_fixed at = v.page.offset;
                    if (moves) {
                        contact(devices[d], MOVE, 7, x, y + 10);
                        contact(devices[d], MOVE, 7, x, y + 40);
                        CHECK(v.page.offset < at && v.lock == had && !command);
                    }
                    contact(devices[d], UP, 7, x, moves ? y + 40 : y);
                    CHECK(v.lock == (moves ? had : held));
                    CHECK(command == (moves || late ? NONE : DIGIT_1 + 4) &&
                          !memcmp(&game, &before, sizeof game));
                    // The next finger that moves the page takes nothing back.
                    v.lock = 7;
                    contact(devices[d], DOWN, 8, 160, 200);
                    contact(devices[d], MOVE, 8, 160, 190);
                    CHECK(v.lock == 7);
                }
    return 0;
}
/* A pause has one button, and it is seen in a window of any size, at any scale and by a finger alone. */
static int resumed(void) {
    im_fixed scale = v.scale;
    fresh();
    game_pause(&game, true, 0);
    layout(&v);
    for (int height = 320; height <= 700; height += 20)
        for (int back = 0; back < 2; back++) {
            v.client_height = DIP(back ? 1020 - height : height);
            v.client_width = DIP(back ? 320 : 480);
            layout(&v);
            CHECK(in_view(*place_of(RESUME)));
        }
    v.client_width = v.client_height = DIP(320);
    v.scale = scale * 2;
    layout(&v);
    CHECK(in_view(*place_of(RESUME)));
    v.scale = scale;
    layout(&v);
    im_rect r = *place_of(RESUME);
    CHECK(in_view(r));
    contact(IM_POINTER_KIND_TOUCH, DOWN, 4, (r.left + r.right) / (2 * IM_ONE),
            (r.top + r.bottom) / (2 * IM_ONE));
    contact(IM_POINTER_KIND_TOUCH, UP, 4, (r.left + r.right) / (2 * IM_ONE),
            (r.top + r.bottom) / (2 * IM_ONE));
    CHECK(command == RESUME);
    game_pause(&game, false, 0);
    layout(&v);
    CHECK(in_view(grid_cell(v.grid, 0)));
    return 0;
}
/* A tip belongs to its button. When that goes elsewhere under a pointer that stands still, the tip goes. */
static int tips(void) {
    static const Command owners[] = {NEW_GAME, TOOL_NOTES, TOOL_HINT};
    for (int o = 0; o < 3; o++)
        for (int way = 0; way < 5; way++) {
            fresh();
            v.title = 0;
            layout(&v);
            while (place_of(NEW_GAME)->right - place_of(NEW_GAME)->left > DIP(40)) { // a level so long
                CHECK(++v.title < 7);
                layout(&v);
            }
            if (o)
                key(0x23, 0);
            im_rect r = *place_of(owners[o]);
            int x = (r.left + r.right) / (2 * IM_ONE), y = (r.top + r.bottom) / (2 * IM_ONE);
            contact(IM_POINTER_KIND_MOUSE, MOVE, 1, x, y);
            CHECK(v.hover == owners[o]);
            if (o) { // the tools say their names themselves
                CHECK(!v.tip_owner);
            } else {
                CHECK(v.tip_owner == NEW_GAME && im_equal(v.tip.text, "New puzzle"));
                v.now_ms = clock_ms += 1000;
                im_tooltip_step_timers(&v.tip, v.now_ms);
                CHECK(v.tip.is_open);
            }
            im_fixed at = v.page.offset;
            if (way == 0)
                wheel(o ? 120 : -120, 0);
            else if (way == 1)
                key(o ? 0x24 : 0x23, 0);
            else if (way == 2)
                v.client_width = DIP(520), layout(&v);
            else if (way == 3)
                v.client_width = DIP(400), layout(&v);
            else
                message_say(&v, "Everything is right so far."), layout(&v);
            bool stays = !o && (way == 0 || way == 1 || way == 4); // the row does not scroll
            CHECK(way > 1 || (v.page.offset != at && under(x, y, v.hover, v.hovered_cell)));
            CHECK(v.tip.is_open == stays && (v.tip_owner == NEW_GAME) == stays);
        }
    v.title = 0;
    // A square that is half under the row or the foot is hovered where it is seen, and nowhere else.
    fresh();
    page_show(&v, (im_rect){0, DIP(90), DIP(320), DIP(300)});
    for (int edge = 0; edge < 2; edge++) {
        fresh();
        wheel(-40, 0); // 16 of the page's 48
        im_rect room = v.page.room;
        im_fixed line = edge ? room.bottom : room.top;
        int cell = -1;
        for (int i = 4; i < 81; i += 9) {
            im_rect b = grid_cell(v.grid, i);
            if (b.top < line - DIP(2) && b.bottom > line + DIP(2))
                cell = i;
        }
        CHECK(cell >= 0);
        int x = (grid_cell(v.grid, cell).left / IM_ONE) + 9;
        contact(IM_POINTER_KIND_MOUSE, MOVE, 1, x, line / IM_ONE + (edge ? -1 : 1));
        CHECK(v.hovered_cell == cell && v.hover == CELL);
        contact(IM_POINTER_KIND_MOUSE, MOVE, 1, x, line / IM_ONE + (edge ? 1 : -2));
        CHECK(v.hovered_cell == -1 && v.hover != CELL);
    }
    return 0;
}
/* The keys lead somewhere, and a page that still runs does not carry it away. */
static int keys_stop_it(void) {
    static const int keys[] = {37, 38, 39, 40, 9, 0x24, 0x23, 0x21, 0x22, '5'};
    for (int i = 0; i < (int)(sizeof keys / sizeof *keys); i++) {
        fresh();
        fling();
        CHECK(v.page.run.active);
        send((im_event){.kind = IM_KEY_DOWN, .key = keys[i]});
        if (command == CELL) {
            game.board.selected = v.target;
            layout(&v);
        }
        CHECK(!v.page.run.active);
        im_fixed at = v.page.offset;
        for (int frame = 0; frame < 60; frame++) {
            v.now_ms = clock_ms += 16;
            page_step(&v);
            layout(&v);
        }
        CHECK(v.page.offset == at);
        CHECK(i > 3 || in_view(grid_cell(v.grid, game.board.selected)));
        CHECK(i != 4 || v.focus <= MORE || in_view(*place_of(v.focus)));
        CHECK(i != 5 || !at);
        CHECK(i != 6 || at == v.page.limit);
    }
    return 0;
}
/* The first click on a digit may bring a message or take one away. Its key stays there for the second. */
static int two_clicks(void) {
    for (int closes = 0; closes < 2; closes++)
        for (int second = 0; second < 2; second++) {
            fresh();
            if (closes) {
                message_say(&v, "Everything is right so far.");
                layout(&v);
            }
            key(0x23, 0);
            im_rect r = *place_of(DIGIT_1 + 4);
            int x = (r.left + r.right) / (2 * IM_ONE), y = (r.top + r.bottom) / (2 * IM_ONE);
            contact(IM_POINTER_KIND_MOUSE, DOWN, 1, x, y);
            contact(IM_POINTER_KIND_MOUSE, UP, 1, x, y);
            CHECK(command == DIGIT_1 + 4);
            im_fixed at = v.page.offset;
            if (closes)
                message_clear(&v);
            else
                message_say(&v,
                            "There is already a digit in that square, and it is one of the puzzle's own.");
            clock_ms += 200;
            v.now_ms = clock_ms;
            layout(&v);
            CHECK(v.page.offset == at && place_of(DIGIT_1 + 4)->top == r.top);
            CHECK(next_frame(&v) && next_frame(&v) <= 300);
            if (second) {
                send((im_event){.kind = IM_POINTER_DOWN,
                                .pointer_kind = IM_POINTER_KIND_MOUSE,
                                .pointer_id = 1,
                                .mouse_button = IM_MOUSE_BUTTON_PRIMARY,
                                .is_double_click = true,
                                .x = PIXEL(x),
                                .y = PIXEL(y)});
                contact(IM_POINTER_KIND_MOUSE, UP, 1, x, y);
                CHECK(v.lock == 5 && !command);
            } else
                clock_ms += 300;
            v.now_ms = clock_ms;
            layout(&v);
            CHECK(closes ? v.page.offset <= v.page.limit && in_view(grid_cell(v.grid, 0))
                         : in_view(v.notice));
        }
    return 0;
}
/* While the page waits for a second click, the player goes on: scrolls by any means, or presses a square. */
static int in_between(void) {
    enum { FINGER, WHEEL, THUMB, KEY, PRESS, WAYS };
    for (int way = 0; way < WAYS; way++) {
        fresh();
        key(0x23, 0);
        im_rect r = *place_of(DIGIT_1 + 4);
        int x = (r.left + r.right) / (2 * IM_ONE), y = (r.top + r.bottom) / (2 * IM_ONE);
        contact(IM_POINTER_KIND_TOUCH, DOWN, 1, x, y);
        contact(IM_POINTER_KIND_TOUCH, UP, 1, x, y);
        CHECK(command == DIGIT_1 + 4);
        message_say(&v, "There is already a digit in that square, and it is one of the puzzle's own.");
        clock_ms += 100;
        im_fixed end = v.page.offset;
        if (way == FINGER) {
            for (int i = 0; i <= 5; i++)
                contact(IM_POINTER_KIND_TOUCH, i ? MOVE : DOWN, 1, 160, 100 + 30 * i);
            clock_ms += 90; // it rests before it leaves, so the page stands
            contact(IM_POINTER_KIND_TOUCH, MOVE, 1, 160, 250);
            contact(IM_POINTER_KIND_TOUCH, UP, 1, 160, 250);
        } else if (way == WHEEL)
            wheel(240, 0);
        else if (way == THUMB) {
            im_rect bar = page_bar(&v);
            int bx = (bar.left + bar.right) / (2 * IM_ONE), by = (bar.top + bar.bottom) / (2 * IM_ONE);
            contact(IM_POINTER_KIND_MOUSE, DOWN, 0, bx, by);
            contact(IM_POINTER_KIND_MOUSE, MOVE, 0, bx, by - 60);
            contact(IM_POINTER_KIND_MOUSE, UP, 0, bx, by - 60);
        } else if (way == KEY)
            key(0x24, 0);
        im_fixed at = v.page.offset;
        CHECK(way == PRESS ? at == end : at < end);
        clock_ms += way == PRESS ? 100 : 600;
        v.now_ms = clock_ms;
        layout(&v);
        CHECK(v.page.offset == at);
        int square = 0;
        while (square < 81 && !in_view(grid_cell(v.grid, square)))
            square++;
        CHECK(square < 81);
        r = grid_cell(v.grid, square);
        x = (r.left + r.right) / (2 * IM_ONE);
        y = (r.top + r.bottom) / (2 * IM_ONE);
        contact(IM_POINTER_KIND_TOUCH, DOWN, 1, x, y);
        CHECK(v.page.offset == at && v.pressed == CELL && v.target == square);
        contact(IM_POINTER_KIND_TOUCH, UP, 1, x, y);
        CHECK(command == CELL);
        if (way == PRESS)
            CHECK(in_view(v.notice)); // nobody has scrolled, so it still wants to be seen
        else
            CHECK(v.page.offset == at);
        message_say(&v, "Everything is right so far."); // and one that comes later is
        layout(&v);
        CHECK(in_view(v.notice));
    }
    return 0;
}
int im_main(void) {
    im_appearance system;
    im_appearance_defaults(&system);
    appearance(&style, &system, USE_DARK);
    if (!view_init(&v, &game))
        return 2;
    static int (*const parts[])(void) = {
        by_wheel,           by_key,          by_bar,  by_finger, running_on,   following,  letting_go,
        as_far_as_it_takes, held_then_moved, resumed, tips,      keys_stop_it, two_clicks, in_between,
        foot_too,           moved_alone,     covered};
    enum { PARTS = sizeof parts / sizeof *parts };
    int error = 0;
    for (int scale = 4; scale <= 7 && !error; scale += 3) {
        v.scale = scale * IM_ONE / 4;
        for (int i = 0; i < PARTS && !error; i++) {
            if (i >= PARTS - 2)
                v.scale = IM_ONE;
            error = parts[i]();
        }
    }
    view_release(&v);
    return error;
}
