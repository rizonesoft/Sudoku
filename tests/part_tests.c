/* A window that is drawn in parts has the pixels of one that is drawn whole, whatever happens on it, and a
   part costs little. Takes the scale in percent and 0, 1 for the light theme or "contrast". */
#include "flow_fixture.h"
#include "themes.h"

#define DIP(n) ((n) * IM_ONE)

static im_appearance windows;
static Style style;
static bool active = true, mica;
static im_surface shown, whole; /* what the window has, and all of it drawn anew */
static uint32_t *old;
static Picture drawn;
static Grid other; /* the squares of the whole one, so that neither helps the other */
static int width, height;
static uint32_t chance = 2463534242;
static int events, frames, parts, fulls, step;
static int64_t area;
/* How often a frame had each of what can lie on the page or change all of it. */
enum {
    MENU,
    CALENDAR,
    DIALOG,
    CARDS,
    PAUSED,
    ENTRY_PAGE,
    MESSAGE,
    TIP,
    RING,
    SCROLLED,
    LOCKED,
    HINT_MARK,
    KINDS
};
static int met[KINDS];

static unsigned any(unsigned n) {
    chance ^= chance << 13;
    chance ^= chance >> 17;
    chance ^= chance << 5;
    return chance % n;
}
static void tell(const char *what, int a, int b) {
    im_text t = {0};
    im_add(&t, what);
    im_add(&t, " ");
    im_add_number(&t, a, 1);
    im_add(&t, " ");
    im_add_number(&t, b, 1);
    im_add(&t, "\n");
    im_print(t.data);
    im_text_free(&t);
}
static bool sized(int w, int h) {
    im_free(shown.pixels);
    im_free(whole.pixels);
    im_free(old);
    width = scaled(w * IM_ONE, view.scale) / IM_ONE;
    height = scaled(h * IM_ONE, view.scale) / IM_ONE;
    size_t bytes = (size_t)width * height * 4;
    shown = (im_surface){.width = width, .height = height, .stride = width, .scale = view.scale};
    whole = shown;
    shown.pixels = im_alloc(bytes);
    whole.pixels = im_alloc(bytes);
    old = im_alloc(bytes);
    drawn = (Picture){0};
    return shown.pixels && whole.pixels && old;
}
/* The window as it is at this moment, all of it. */
static bool draw_whole(void) {
    im_dirty_list all;
    im_dirty_init(&all, width, height);
    im_dirty_add(&all, (im_irect){0, 0, width, height});
    Grid mine = view.board;
    view.board = other;
    bool ok = render_pieces(&view, &whole, &style, active, mica, &all);
    other = view.board;
    view.board = mine;
    return ok;
}
static bool same(void) { return !memcmp(shown.pixels, whole.pixels, (size_t)width * height * 4); }
/* What has changed since the last frame. */
static bool look(Picture *is, im_dirty_list *list) {
    view.now_ms = (uint32_t)clock_ms;
    appearance(&style, &windows, file.current.prefs.theme);
    if (!flow_tick(&flow))
        return false;
    game_tick(view.game, clock_ms);
    view_style(&view, &style, active, mica);
    if (!view_step(&view, width, height, view.scale, active))
        return false;
    picture_take(&view, is, width, height);
    im_dirty_init(list, width, height);
    picture_changes(&drawn, is, list);
    return true;
}
/* Draws the parts into a window that has another colour everywhere, so that what is drawn beside them shows,
   and then puts them into the real one. */
enum { UNTOUCHED = 0x01020304 };
static bool frame(void) {
    static Picture is;
    im_dirty_list list;
    size_t n = (size_t)width * height;
    if (!look(&is, &list))
        return false;
    for (size_t i = 0; i < n; i++)
        old[i] = UNTOUCHED;
    im_surface s = shown;
    s.pixels = old;
    if (!render_pieces(&view, &s, &style, active, mica, &list) || !draw_whole())
        return false;
    drawn = is;
    frames++;
    bool now_has[KINDS] = {menu_shown(&view),
                           view.calendar.open,
                           question_shown(&view),
                           question_shown(&view) && view.question.ask.settings,
                           view.game->paused,
                           view.entering,
                           message_shown(&view),
                           view.tip.is_open,
                           grid_ring(&view).right > 0,
                           view.page.offset > 0,
                           view.lock > 0,
                           view.hint_cell >= 0};
    for (int i = 0; i < KINDS; i++)
        met[i] += now_has[i];
    parts += (int)list.count;
    int64_t all = 0;
    for (uint32_t k = 0; k < list.count * 2; k++) { // first all of them are taken, since two can overlap
        im_irect r = list.rects[k % list.count];
        size_t wide = (size_t)(r.right - r.left);
        if (k < list.count)
            all += (int64_t)wide * (r.bottom - r.top);
        for (int y = r.top; y < r.bottom; y++) {
            uint32_t *line = old + (size_t)y * width + r.left;
            if (k < list.count)
                memcpy(shown.pixels + (size_t)y * width + r.left, line, wide * 4);
            for (size_t x = 0; x < wide && k >= list.count; x++)
                line[x] = UNTOUCHED;
        }
    }
    area += all;
    fulls += all == (int64_t)n;
    for (size_t i = 0; i < n; i++)
        if (old[i] != UNTOUCHED) {
            tell("drew beside its parts, step", step, events);
            return false;
        }
    if (same())
        return true;
    for (size_t i = 0; i < n; i++)
        if (shown.pixels[i] != whole.pixels[i]) {
            tell("other pixels, step", step, events);
            tell("at", (int)(i % width * 100 * IM_ONE / view.scale),
                 (int)(i / width * 100 * IM_ONE / view.scale));
            break;
        }
    return false;
}

/* What src/main.c does with the commands that play. */
static void play(Command c) {
    Game *g = view.game;
    if (c < TOOL_UNDO || c >= PICK_LEVEL || !key_enabled(&view, c))
        return;
    view.feedback = c;
    view.move = UNCHANGED;
    if (c == TOOL_NOTES) {
        view.notes = !view.notes;
        return;
    }
    if (c == SAY_CLOSE || c == TOOL_CHECK || c == CELL || c == LOCK_CELL)
        message_clear(&view);
    if (c == TOOL_CHECK) {
        view.check = game_check(g);
        message_check(&view);
    } else if (c == TOOL_HINT) {
        message_clear(&view);
        message_hint(&view, hint_start(g, &view.hint, 1000));
        if (view.hint_cell >= 0)
            g->board.selected = view.hint_cell;
    } else if (c == SAY_NEXT) {
        if (view.hint.stage != HINT_PLACE && view.hint.stage != HINT_REMOVE)
            message_hint(&view, hint_next(g, &view.hint));
        else
            message_clear(&view);
    } else if (c == COLOUR_CELL)
        view.move = game_edit(g, COLOUR, 0, clock_ms);
    else if (c == CELL || c == LOCK_CELL) {
        g->board.selected = view.target;
        if (c == LOCK_CELL && !g->clues[view.target] && !g->board.grid[view.target])
            view.move = game_edit(g, view.notes ? NOTE : PLACE, view.lock, clock_ms);
    } else if (c >= DIGIT_1 && c <= DIGIT_9)
        view.move = game_edit(g, view.notes ? NOTE : PLACE, c - DIGIT_1 + 1, clock_ms);
    else if (c != SAY_CLOSE)
        view.move = game_edit(g, c == TOOL_ERASE ? ERASE : c == TOOL_UNDO ? UNDO : REDO, 0, clock_ms);
    if (view.move != UNCHANGED)
        message_clear(&view);
    message_move(&view);
}
static bool act(Command c) {
    if (c == SAY_NEW)
        c = NEW_GAME;
    if (c == SAY_STATISTICS)
        c = PICK_STATISTICS;
    if (c == FILL_CELLS)
        game_edit(view.game, FILL, 0, clock_ms);
    else if (c >= PICK_LEVEL || c == PAUSE || c == NEW_GAME || (view.entering && c)) {
        if (c == MENU_FAILED || !flow_command(&flow, c))
            return false;
    } else
        play(c);
    layout(&view);
    return true;
}
static bool input(im_event e) {
    Command c = NONE;
    events++;
    window_event(&view, &e, &c);
    return act(c);
}
static im_event at(im_event_kind kind, im_pointer_kind device, int x, int y) {
    bool mouse = device == IM_POINTER_KIND_MOUSE, moves = kind == IM_POINTER_MOVE || kind == IM_TOUCH_MOVE;
    return (im_event){.kind = kind,
                      .pointer_kind = device,
                      .pointer_id = mouse ? 0 : 7,
                      .mouse_button = mouse && !moves ? IM_MOUSE_BUTTON_PRIMARY : IM_MOUSE_BUTTON_NONE,
                      .x = x,
                      .y = y,
                      .timestamp_ms = (uint32_t)clock_ms};
}
/* Somewhere in the window, and mostly on something. */
static void somewhere(int *x, int *y) {
    *x = (int)any((unsigned)width);
    *y = (int)any((unsigned)height);
    int n = (int)any((unsigned)(view.count + view.key_count) + 12);
    if (question_shown(&view)) {
        Element e[QUESTION_NODES];
        int many = question_elements(&view, e);
        im_rect r = e[any((unsigned)many)].box;
        *x = scaled((r.left + r.right) / 2, view.scale) / IM_ONE;
        *y = scaled((r.top + r.bottom) / 2, view.scale) / IM_ONE;
    } else if (menu_shown(&view) && any(4)) {
        im_rect b = view.menus.box;
        *x = scaled(b.left + DIP(4) + (im_fixed)any((unsigned)(b.right - b.left - DIP(8))), view.scale) /
             IM_ONE;
        *y = scaled(b.top + DIP(4) + (im_fixed)any((unsigned)(b.bottom - b.top - DIP(8))), view.scale) /
             IM_ONE;
    } else if (view.calendar.open && any(4)) {
        im_rect r = calendar_box(&view.calendar, (int)any(44));
        *x = scaled((r.left + r.right) / 2, view.scale) / IM_ONE;
        *y = scaled((r.top + r.bottom) / 2, view.scale) / IM_ONE;
    } else if (n < view.count + view.key_count) {
        im_rect r = element(&view, n)->box;
        *x = scaled((r.left + r.right) / 2, view.scale) / IM_ONE;
        *y = scaled((r.top + r.bottom) / 2, view.scale) / IM_ONE;
    }
}
static bool one_event(void) {
    static const int keys[] = {37,  38,  39,  40,  9,   13, 32, 27, 8,  46,  'P',
                               'N', 'H', 'C', 'Z', 'Y', 33, 34, 35, 36, 0x12};
    int x, y, kind = (int)any(16);
    im_pointer_kind device = any(3)   ? IM_POINTER_KIND_MOUSE
                             : any(2) ? IM_POINTER_KIND_TOUCH
                                      : IM_POINTER_KIND_PEN;
    bool touch = device == IM_POINTER_KIND_TOUCH;
    somewhere(&x, &y);
    clock_ms += any(4) ? any(90) : any(1300);
    if (kind < 4) {
        if (!input(at(IM_POINTER_MOVE, IM_POINTER_KIND_MOUSE, x, y)))
            return false;
        if (any(3))
            return true;
        for (int i = 0; i < 2;
             i++) { // stays there until the button's name is shown, and is drawn as it comes
            clock_ms += 60 + (unsigned)i * 900;
            if (!frame())
                return false;
        }
        clock_ms += 40;
        return frame();
    }
    if (kind < 9) {
        if (!input(at(touch ? IM_TOUCH_DOWN : IM_POINTER_DOWN, device, x, y)))
            return false;
        if (!any(4)) { // held, and looked at while it is
            clock_ms += any(700);
            if (!frame())
                return false;
        }
        if (!any(5) && !input(at(touch ? IM_TOUCH_MOVE : IM_POINTER_MOVE, device, x, y - 40)))
            return false;
        clock_ms += any(60);
        return input(at(touch ? IM_TOUCH_UP : IM_POINTER_UP, device, x, y));
    }
    if (kind < 14) {
        int k = any(3) ? (int)('1' + any(9)) : keys[any(sizeof keys / sizeof *keys)];
        uint32_t mods = any(8) ? 0 : k == 'Z' || k == 'Y' || any(2) ? IM_MOD_CTRL : IM_MOD_SHIFT;
        if (!input(
                (im_event){.kind = IM_KEY_DOWN, .key = k, .mods = mods, .timestamp_ms = (uint32_t)clock_ms}))
            return false;
        if (!any(6) && !frame())
            return false;
        return input((im_event){.kind = IM_KEY_UP, .key = k, .timestamp_ms = (uint32_t)clock_ms});
    }
    if (kind == 14) {
        im_event e = at(IM_POINTER_WHEEL, IM_POINTER_KIND_MOUSE, x, y);
        e.dy = any(2) ? 120 : -120;
        return input(e);
    }
    return input(at(any(2) ? IM_POINTER_LEAVE : IM_POINTER_CANCEL, device, x, y));
}
/* What Windows and the person do beside the page now and then. */
static bool around_it(void) {
    static const Command picks[] = {PICK_SETTINGS, PICK_STATISTICS, PICK_HELP,
                                    PICK_OWN,      START_AGAIN,     FILL_CELLS};
    int what = (int)any(14);
    if (what == 0)
        active = !active;
    if (what == 1)
        mica = !mica;
    if (what == 2)
        windows.transparency_enabled = !windows.transparency_enabled;
    if (what == 3 && windows.palette.theme != IM_CONTRAST)
        windows.palette.theme = windows.palette.theme == IM_DARK ? IM_LIGHT : IM_DARK;
    if (what == 4)
        view.text_scale = any(2) ? 100 : 100 + 25 * any(6);
    if (what == 5)
        view.reduced = !view.reduced;
    if (what == 6)
        use_contrast(&windows, &themes[any(THEMES)]);
    if (what == 7)
        im_appearance_defaults(&windows);
    if (what > 7 && !question_shown(&view) && !view.game->paused && !view.entering) {
        menu_close(&view);
        calendar_close(&view);
        if (what == 13) {
            clock_ms += 2000;
            return true;
        }
        if (what == 12)
            return menu_open(&view, DIFFICULTY, false, true) && calendar_open(&view);
        return act(picks[any(6)]);
    }
    return true;
}
/* A page that is long out of its puzzle begins again. */
static bool new_page(void) {
    if (!fresh())
        return false;
    calendar_close(&view);
    file.current.prefs =
        (Preferences){.clashes = any(4) != 0, .same = 1, .peers = 1, .remaining = 1, .timer = 1};
    settings_apply(&view, &file.current);
    view.active = active;
    return begin((int)any(BEGINNINGS));
}
static im_event over(Command c, im_event_kind kind) {
    for (int i = 0; i < view.count + view.key_count; i++) {
        im_rect r = element(&view, i)->box;
        if (element(&view, i)->button == c)
            return at(kind, IM_POINTER_KIND_MOUSE, scaled((r.left + r.right) / 2, view.scale) / IM_ONE,
                      scaled((r.top + r.bottom) / 2, view.scale) / IM_ONE);
    }
    return (im_event){0};
}
static int walk(int steps) {
    int start_events = events;
    for (step = 0; step < steps || events - start_events < 2000; step++) {
        if (step < steps && step % (steps / 8) == 0) {
            static const int size[][2] = {{450, 656}, {450, 656}, {320, 420}, {620, 700}};
            const int *s = size[step / (steps / 8) % 4];
            CHECK(new_page());
            view.own_size = s[0] == 450;
            if (view.scale > 2 * IM_ONE)
                CHECK(sized(320, 420));
            else
                CHECK(sized(s[0], s[1]));
            view.own_size = view.own_size && width == scaled(450 * IM_ONE, view.scale) / IM_ONE;
            // What a walk could miss by chance is met on each scale: a hint with its message, a button's
            // name, and three frames of a page of another kind. Then comes what comes.
            view.active = active = true;
            CHECK(fresh() && act(TOOL_HINT) && view.hint_cell >= 0 && message_shown(&view) && frame());
            CHECK(input(over(PAUSE, IM_POINTER_MOVE)) && frame());
            clock_ms += 1000;
            CHECK(frame()); // unless something is still held, its name is open now
            clock_ms += 40;
            CHECK(frame());
            int page = step / (steps / 8);
            CHECK(page % 4 || (menu_open(&view, DIFFICULTY, false, true) && calendar_open(&view)));
            CHECK(page % 4 != 1 || (act(PICK_SETTINGS) && question_shown(&view)));
            CHECK(page % 4 != 2 || (fresh() && act(PICK_OWN) && view.entering));
            CHECK(page % 4 != 3 || (act(PAUSE) && view.game->paused));
            for (int i = 0; i < 3; i++) {
                CHECK(frame());
                clock_ms += 90;
            }
        }
        for (unsigned n = 1 + any(steps < 800 ? 8 : 4); n; n--) // a walk of fewer frames has more in each
            CHECK(any(25) ? one_event() : around_it());
        if (!frame())
            return step + 1000;
        if (!any(12)) // a frame after which nothing has happened
            CHECK(frame());
    }
    CHECK(events - start_events >= 2000);
    return 0;
}

/* What changes inside a box that stays where it is: the words of a message and of a dialog, the digit that a
   hint is about, a switch and a bar that are on their way, and a name that fades in. */
static bool moves_in_place(int count) {
    im_dirty_list list;
    static Picture is;
    int moved = 0;
    for (int i = 0; i < count; i++) {
        clock_ms += 30;
        if (!look(&is, &list))
            return false;
        moved += list.count > 0;
        if (!frame())
            return false;
    }
    return moved > 1;
}
static int in_place(void) {
    CHECK(new_page() && fresh() && sized(450, 656));
    view.reduced = false;
    view.active = active = true;
    view.own_size = false;
    message_say(&view, "Everything is right so far.");
    layout(&view);
    CHECK(frame());
    im_rect there = view.notice;
    message_say(&view, "No next step was found.");
    layout(&view);
    CHECK(there.top == view.notice.top && there.bottom == view.notice.bottom && frame());
    message_say(&view, "Row 4, column 4: 5.");
    layout(&view);
    CHECK(frame());
    view.strong[0] = '5';
    view.strong[1] = 0;
    layout(&view);
    CHECK(there.top == view.notice.top && there.bottom == view.notice.bottom && frame());
    CHECK(input(over(PAUSE, IM_POINTER_MOVE)) && frame());
    clock_ms += 1000;
    CHECK(frame() && view.tip.is_open && moves_in_place(4));

    char said[] = "One is made."; // the text of a wait is written anew where it stands
    Ask ask = {.title = "Start a new puzzle?", .text = said, .yes = "Start", .no = "Close"};
    CHECK(question_show(&view, &ask) && frame());
    memcpy(said, "Two", 3);
    CHECK(frame());
    question_close(&view);
    ask.moving = true;
    CHECK(question_show(&view, &ask) && frame() && moves_in_place(6));
    question_close(&view);
    CHECK(act(PICK_SETTINGS) && frame());
    const im_rect *inside = &view.question.dialog.layout.content;
    int turned = 0;
    for (int i = SET_CLASHES; i < SETTINGS; i++) {
        im_rect b = view.cards.control[i];
        im_fixed foot = inside->top - view.question.dialog.offset + (b.top + b.bottom) / 2;
        int x = scaled(inside->left + (b.left + b.right) / 2, view.scale) / IM_ONE,
            y = scaled(foot + title_height(&view), view.scale) / IM_ONE;
        if (foot >= inside->bottom)
            break;
        CHECK(input(at(IM_POINTER_DOWN, IM_POINTER_KIND_MOUSE, x, y)) && frame());
        CHECK(input(at(IM_POINTER_UP, IM_POINTER_KIND_MOUSE, x, y)) && frame());
        turned += moves_in_place(5);
    }
    CHECK(turned);
    question_close(&view);
    layout(&view);
    CHECK(frame());
    return 0;
}
/* The one part that a small thing changes, against all of the window. */
static int64_t cost(void) {
    static Picture is;
    im_dirty_list list;
    if (!look(&is, &list))
        return INT64_MAX;
    int64_t n = 0;
    for (uint32_t i = 0; i < list.count; i++)
        n += (int64_t)(list.rects[i].right - list.rects[i].left) * (list.rects[i].bottom - list.rects[i].top);
    return n;
}
/* What each input asks for from a page at rest, at 100 percent in a standard theme: the frames until it
   rests again, all their pixels and all that they allocate. One frame, one allocation, or a tenth of the
   pixels more fails. */
static im_allocator real;
static int given;
static void *counted(void *ctx, size_t n) {
    given++;
    return real.alloc(ctx, n);
}
typedef struct Asked {
    int frames, pixels, given;
} Asked;
static bool spend(Asked *is) {
    static Picture before, now_is;
    *is = (Asked){0};
    for (int guard = 0; guard < 200; guard++) {
        int64_t n = cost();
        if (n == INT64_MAX)
            return false;
        if (n) {
            im_dirty_list list;
            before = drawn;
            if (!look(&now_is, &list) || !render_pieces(&view, &shown, &style, active, mica, &list))
                return false;
            is->given += given;
            given = 0;
            is->pixels += (int)n;
            is->frames++;
            drawn = before; // and once more, compared with the whole window
            view.allocator = real;
            bool ok = frame();
            view.allocator.alloc = counted;
            if (!ok)
                return false;
        }
        uint32_t due = next_frame(&view);
        if (!due || due > 900) {
            is->given += given;
            given = 0;
            return true;
        }
        clock_ms += due;
    }
    return false; // it never rests
}
static bool within(Asked is, Asked most) {
    return is.frames <= most.frames && is.pixels <= most.pixels + most.pixels / 10 &&
           is.given <= most.given;
}
static int cheap(void) {
    static const struct {
        const char *name;
        Asked most;
    } input_of[] = {{"hover", {1, 6528, 119}},
                    {"press", {2, 15602, 349}},
                    {"digit", {1, 27142, 507}},
                    {"menu", {1, 295200, 1247}}, // all of the window: the menu lies over it with a shadow
                    {"tick", {1, 1632, 78}}};
    enum { HOVER, PRESS, DIGIT, MENU, TICK, INPUTS };
    uint32_t had = chance;
    im_fixed scale = view.scale;
    im_appearance had_windows = windows;
    if (windows.palette.theme == IM_CONTRAST) {
        im_appearance_defaults(&windows);
        windows.palette.theme = IM_DARK;
    }
    view.scale = IM_ONE;
    active = true;
    real = view.allocator;
    view.allocator.alloc = counted;
    for (int i = 0; i < INPUTS; i++) {
        Asked is;
        CHECK(new_page() && fresh());
        view.own_size = true;
        view.text_scale = 100;
        view.native_unknown = false;
        CHECK(sized(450, 656) && frame());
        CHECK(input(over(DIGIT_1, IM_POINTER_MOVE)) && spend(&is));
        empty_square();
        CHECK(spend(&is) && cost() == 0);
        given = 0;
        if (i == HOVER)
            CHECK(input(over(DIGIT_1 + 1, IM_POINTER_MOVE)));
        else if (i == PRESS)
            CHECK(input(over(DIGIT_1, IM_POINTER_DOWN)));
        else if (i == DIGIT)
            CHECK(input((im_event){.kind = IM_KEY_DOWN, .key = '5'}));
        else if (i == MENU)
            CHECK(menu_open(&view, DIFFICULTY, false, true));
        else {
            file.current.game.started = 1;
            CHECK(spend(&is));
            given = 0;
            clock_ms += 1000;
        }
        CHECK(spend(&is));
        Asked most = input_of[i].most;
        if (!within(is, most) || is.pixels * 10 < most.pixels * 9 || is.frames < most.frames ||
            is.given < most.given) {
            tell(input_of[i].name, is.frames, is.pixels);
            tell("allocations", is.given, most.given);
            return __LINE__;
        }
        CHECK(!within((Asked){most.frames + 1, is.pixels, is.given}, most));
        CHECK(!within((Asked){is.frames, is.pixels, most.given + 1}, most));
        CHECK(!within((Asked){is.frames, most.pixels + most.pixels / 10 + 1, is.given}, most));
        CHECK(input(over(DIGIT_1, IM_POINTER_CANCEL)));
    }
    windows = had_windows;
    view.allocator = real;
    view.scale = scale;
    chance = had;
    return 0;
}
/* The comparison finds a box that is a pixel too small, an old box that was forgotten and a part that was
   left out. */
static int planted(void) {
    static Picture is;
    im_dirty_list list;
    int found[3] = {0};
    for (int fault = 0; fault < 3; fault++)
        for (int turn = 0; turn < 40; turn++) {
            CHECK(new_page() && (drawn.whole = 0, frame()));
            view.keyboard = view.grid_keyboard = fault;
            CHECK(frame());
            view.game->board.selected = (view.game->board.selected + 1 + (int)any(80)) % 81;
            CHECK(look(&is, &list) && list.count);
            if (fault == 0)
                for (uint32_t i = 0; i < list.count; i++)
                    list.rects[i].right--;
            else {
                im_dirty_clear(&list);
                for (int i = 0; i < is.count; i++)
                    if (i != 81 && (is.parts[i].look != drawn.parts[i].look))
                        im_dirty_add(&list, is.parts[i].box);
                if (fault == 1) // the new ring without the old one
                    im_dirty_add(&list, is.parts[81].box);
            }
            CHECK(render_pieces(&view, &shown, &style, active, mica, &list) && draw_whole());
            found[fault] += !same();
        }
    CHECK(found[0] > 20 && found[1] > 20 && found[2] > 20);
    return 0;
}
/* Memory that is refused at any moment leaves the pixels as they were. */
static int refuse, asked;
static size_t taken;
static void *grudging(void *ctx, size_t n) {
    taken += n;
    return ++asked == refuse ? NULL : real.alloc(ctx, n);
}
static bool plain(const Piece *piece, const Style *with, void *ctx) {
    (void)ctx;
    surface_draw(piece, with, true, false);
    return true;
}
static bool box_over(im_surface *s, const Style *with, void *ctx) {
    (void)ctx;
    im_fill_argb(s, (im_rect){DIP(5), DIP(5), DIP(90), DIP(60)}, (im_radii){0}, with->colour[PRIMARY]);
    return true;
}
static int refused(void) {
    CHECK(new_page() && sized(450, 656) && frame());
    real = view.allocator;
    im_allocator grudge = real;
    grudge.alloc = grudging;
    im_dirty_list list;
    im_dirty_init(&list, width, height);
    im_dirty_add(&list, (im_irect){3, 3, 60, 40});
    im_dirty_add(&list, (im_irect){100, 80, 160, 140});
    size_t bytes = (size_t)width * height * 4;
    memcpy(old, shown.pixels, bytes);
    refuse = asked = 0;
    taken = 0;
    CHECK(surface_pieces(&whole, &style, grudge, &list, plain, box_over, NULL));
    // Each part is drawn in as many pixels as it has, and kept in as many until all have succeeded.
    CHECK(taken < (57 * 37 + 60 * 60) * 4 * 2 + 4096);
    int most = asked;
    CHECK(most >= 3);
    for (refuse = 1; refuse <= most; refuse++) {
        asked = 0;
        CHECK(!surface_pieces(&shown, &style, grudge, &list, plain, box_over, NULL) && !shown.layers);
        CHECK(!memcmp(old, shown.pixels, bytes));
    }
    refuse = 0;
    CHECK(surface_pieces(&shown, &style, grudge, &list, plain, box_over, NULL));
    CHECK(memcmp(old, shown.pixels, bytes));
    return 0;
}

int im_main(void) {
    int argc;
    char **argv = im_args(&argc);
    if (!argv || argc != 3)
        return 2;
    int percent = 0;
    for (const char *p = argv[1]; *p; p++)
        percent = percent * 10 + *p - '0';
    flow = (Flow){.view = &view, .file = &file, .now = now, .maker = {.fill = fill, .day = day}};
    allow(-1);
    file.ready = true;
    view.game = &file.current.game;
    if (percent < 100 || !view_init(&view, &file.current.game))
        return 3;
    view.menus.today = today;
    view.scale = percent * IM_ONE / 100;
    view.text_scale = 100;
    im_appearance_defaults(&windows);
    if (im_equal(argv[2], "contrast"))
        use_contrast(&windows, &themes[0]);
    else
        windows.palette.theme = argv[2][0] == '1' ? IM_LIGHT : IM_DARK;
    int error = cheap();
    if (!error)
        error = refused();
    if (!error)
        error = planted();
    if (!error)
        error = in_place();
    if (!error)
        error = walk(percent > 200 ? 300 : 800);
    for (int i = 0; i < KINDS && !error; i++)
        if (met[i] < 3) {
            tell("hardly met", i, met[i]);
            error = __LINE__;
        }
    tell("events, frames", events, frames);
    tell("whole, parts", fulls, parts);
    tell("percent of the pixels", (int)(frames ? area * 100 / frames / ((int64_t)width * height) : 0), 0);
    if (error)
        tell("line or step", error, 0);
    return error ? 1 : 0;
}
