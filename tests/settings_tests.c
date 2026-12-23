/* What each setting changes and nothing else, how its switch and the menu of the theme are worked, and that
   the dialog holds them at every size. */
#include "flow_fixture.h"

static uint32_t pixels[2][1350 * 3600];
static Style style;
static im_appearance windows; /* what Windows says */
typedef struct {
    im_fixed x, y;
} Point;
enum {
    MOUSE = IM_POINTER_KIND_MOUSE,
    TOUCH = IM_POINTER_KIND_TOUCH,
    PEN = IM_POINTER_KIND_PEN,
    BOARD_TOP = 76
};

static im_surface page(int i) {
    return (im_surface){.pixels = pixels[i],
                        .stride = scaled(450, view.scale),
                        .width = scaled(450, view.scale),
                        .height = scaled(view.height, view.scale),
                        .scale = view.scale};
}
static bool drawn(int i) {
    im_surface s = page(i);
    appearance(&style, &windows, file.current.prefs.theme);
    return render(&view, &s, &style, true, false);
}
/* The rows from `top` to `bottom` in which the two frames differ. */
static int differing(int left, int top, int right, int bottom) {
    int n = 0, wide = page(0).stride;
    for (int y = top; y < bottom; y++)
        for (int x = left; x < right; x++)
            n += pixels[0][y * wide + x] != pixels[1][y * wide + x];
    return n;
}
static const im_dialog_layout *laid(void) { return &view.question.dialog.layout; }
/* The middle of what a card is worked with, in DIPs of the window. */
static Point middle(int i) {
    im_rect r = view.cards.control[i];
    im_fixed y = laid()->content.top - view.question.dialog.offset + (r.top + r.bottom) / 2;
    return (Point){laid()->content.left + (r.left + r.right) / 2, y + title_height(&view)};
}
static uint32_t pen; /* how it is held */
static Command pointer(im_event_kind kind, int device, Point at) {
    im_event e = {.kind = kind,
                  .pointer_kind = device,
                  .pointer_id = device == MOUSE ? 0 : 7,
                  .pointer_valid_mask = device == PEN ? IM_POINTER_HAS_PEN_FLAGS : 0,
                  .pen_flags = device == PEN ? pen : 0,
                  .mouse_button = device == MOUSE ? IM_MOUSE_BUTTON_PRIMARY : IM_MOUSE_BUTTON_NONE,
                  .x = scaled(at.x, view.scale) / IM_ONE,
                  .y = scaled(at.y, view.scale) / IM_ONE};
    Command c = NONE;
    window_event(&view, &e, &c);
    return c;
}
/* Windows gives a pen that touches as a contact, as it does a finger. */
static im_event_kind down(int device) { return device != MOUSE ? IM_TOUCH_DOWN : IM_POINTER_DOWN; }
static im_event_kind move(int device) { return device != MOUSE ? IM_TOUCH_MOVE : IM_POINTER_MOVE; }
static im_event_kind up(int device) { return device != MOUSE ? IM_TOUCH_UP : IM_POINTER_UP; }
static Command press(int device, Point at) {
    Command c = pointer(down(device), device, at);
    return c ? c : pointer(up(device), device, at);
}
static Command strike(int k, int mods) {
    Command c = NONE, d = NONE;
    window_event(&view, &(im_event){.kind = IM_KEY_DOWN, .key = k, .mods = mods}, &c);
    window_event(&view, &(im_event){.kind = IM_KEY_UP, .key = k, .mods = mods}, &d);
    return c ? c : d;
}
/* The switches as they stand, a bit for each. */
static unsigned stand(void) {
    unsigned n = 0;
    for (int i = SET_CLASHES; i < SETTINGS; i++)
        n |= (unsigned)view.cards.switches[i].is_on << i;
    return n;
}
static bool opened(void) { return send(PICK_SETTINGS) && question_shown(&view) && drawn(0); }

/* A page on which each setting has something to show: a clash, a digit that stands twice and is noted. */
static int noted, wrong;
static bool shown(bool entry) {
    if (!fresh())
        return false;
    file.current.prefs = (Preferences){.clashes = 1, .same = 1, .peers = 1, .remaining = 1, .timer = 1};
    file.current.game.auto_check = 0;
    settings_apply(&view, &file.current);
    im_appearance_defaults(&windows);
    view.scale = IM_ONE;
    view.text_scale = 100;
    view.reduced = false;
    view.active = true;
    if (entry) {
        if (!send(PICK_OWN) || !view.entering)
            return false;
        view.game->board.selected = 0;
        for (int i = 0; i < 2; i++)
            if (!key(39) || !key('5'))
                return false;
        return drawn(0);
    }
    Game *g = view.game;
    int from = 0;
    while (!g->clues[from])
        from++;
    int digit = g->clues[from];
    wrong = noted = -1;
    for (int i = 80; i >= 0; i--) {
        bool together = i / 9 == from / 9 || i % 9 == from % 9;
        if (!g->clues[i] && together && wrong < 0)
            wrong = i;
        else if (!g->clues[i] && !together && g->answer[i] != digit && noted < 0)
            noted = i;
    }
    if (wrong < 0 || noted < 0)
        return false;
    g->board.selected = wrong;
    game_edit(g, PLACE, digit, clock_ms);
    g->board.selected = noted;
    g->board.notes[noted] = (uint16_t)(1u << digit);
    g->board.selected = from;
    g->started = 1;
    g->last = clock_ms;
    layout(&view);
    return drawn(0);
}

/* Each one, both ways, in play and over a draft. Nothing else in the file or the game changes with it. */
static int effects(void) {
    static Save old;
    allow(0);
    for (int entry = 0; entry < 2; entry++)
        for (int i = SET_CLASHES; i < SETTINGS; i++) {
            CHECK(shown(entry));
            Game *g = view.game;
            clock_ms += 1500;
            CHECK(opened() && flow.step == FLOW_SETTINGS && im_equal(view.question.ask.title, "Settings"));
            CHECK(!g->started && g->elapsed == (entry ? 0 : 1500));
            before = *g;
            memcpy(&old, &file.current, sizeof old);
            for (int way = 0; way < 2; way++) {
                CHECK(drawn(0));
                unsigned was = setting_get(&file.current, i);
                view.now_ms += 1000;
                clock_ms += 60000;
                CHECK(press(MOUSE, middle(i)) == SETTING && view.setting == i && view.setting_to == !was);
                CHECK(send(SETTING) && question_shown(&view) && flow.step == FLOW_SETTINGS);
                CHECK(setting_get(&file.current, i) == !was && !file.dirty);
                CHECK(!memcmp(&kept, &file.current, sizeof kept)); // the file has it at once
                setting_put(&old, i, !was);
                CHECK(!memcmp(&old, &file.current, sizeof old));
                if (!entry && i == SET_CHECK)
                    before.auto_check = !was;
                CHECK(!memcmp(g, &before, sizeof before) && view.entering == (entry == 1));
                CHECK((stand() >> i & 1) == !was);
                question_close(&view); // only to see the page
                CHECK(drawn(1));
                setting_put(&file.current, i, was);
                settings_apply(&view, &file.current);
                CHECK(drawn(0));
                int above = differing(0, 0, 450, BOARD_TOP), all = differing(0, 0, 450, view.height);
                int board = differing(0, BOARD_TOP, 450, 496);
                CHECK(board == (i == SET_CLASHES || i == SET_SAME || i == SET_PEERS ? all : 0));
                CHECK(above == (i == SET_TIMER ? all : 0));
                CHECK((all > 0) == (i != SET_CHECK && !(entry && i == SET_LEFT)));
                setting_put(&file.current, i, !was);
                settings_apply(&view, &file.current);
                CHECK(opened());
                view.now_ms += 1000;
                CHECK((stand() >> i & 1) == !was); // opened again it stands as it was left
            }
            uint64_t elapsed = g->elapsed;
            CHECK(key(27) && !question_shown(&view) && flow.step == FLOW_REST && g->started == !entry);
            clock_ms += 700;
            game_tick(g, clock_ms);
            CHECK(g->elapsed - elapsed == (entry ? 0 : 700));
        }
    return 0;
}
/* The notes of the chosen digit go with its highlight. Those of a locked digit stay strong. */
static int notes(void) {
    for (int locked = 0; locked < 2; locked++) {
        CHECK(shown(false));
        if (locked)
            view.lock = view.game->clues[view.game->board.selected];
        CHECK(drawn(0));
        view.same = false;
        CHECK(drawn(1));
        int column = noted % 9, row = noted / 9;
        int x = 16 + column * 465 / 10, y = 76 + row * 465 / 10;
        CHECK((differing(x + 2, y + 2, x + 43, y + 43) > 0) == !locked);
    }
    return 0;
}
static Move place(int digit) { return view.move = game_edit(view.game, PLACE, digit, clock_ms); }
/* The next wrong digit is told only while it is on, those that stand are left alone, and a new puzzle keeps
 * it. */
static int checks(void) {
    for (int on = 0; on < 2; on++) {
        CHECK(shown(false));
        Game *g = view.game;
        int i = empty_square(), digit = 0;
        for (int d = 1; d < 10 && !digit; d++) { // wrong, though it breaks no rule
            bool breaks = d == g->answer[i];
            for (int k = 0; k < 81; k++)
                breaks = breaks ||
                         (g->board.grid[k] == d && k != i &&
                          (k / 9 == i / 9 || k % 9 == i % 9 || (k / 27 == i / 27 && k % 9 / 3 == i % 9 / 3)));
            digit = breaks ? 0 : d;
        }
        if (!digit)
            continue;
        CHECK(place(digit) == CHANGED && g->board.grid[i] == digit && opened());
        if (on)
            CHECK(press(MOUSE, middle(SET_CHECK)) == SETTING && send(SETTING));
        CHECK(view.move == CHANGED && key(27) && view.move == CHANGED); // that one stands
        CHECK(game_edit(g, ERASE, 0, clock_ms) == CHANGED && place(digit) == (on ? WRONG : CHANGED));
        CHECK(send(START_AGAIN) && send(QUESTION_YES) && view.game->auto_check == on);
    }
    return 0;
}
/* Mark clashes and Check as I go do not know each other, also for a digit that is wrong and stands twice and
 * for a full grid with a mistake. */
static int both(void) {
    for (int k = 0; k < 8; k++) {
        bool marks = k & 1, tells = k & 2, full = k & 4;
        CHECK(shown(false));
        Game *g = view.game;
        CHECK(game_edit(g, ERASE, 0, clock_ms) != BAD_MOVE);
        g->board.selected = wrong;
        CHECK(game_edit(g, ERASE, 0, clock_ms) == CHANGED);
        CHECK(opened());
        if (!marks)
            CHECK(press(MOUSE, middle(SET_CLASHES)) == SETTING && send(SETTING));
        if (tells)
            CHECK(press(MOUSE, middle(SET_CHECK)) == SETTING && send(SETTING));
        CHECK(key(27) && view.clashes == marks && g->auto_check == tells);
        int digit = 0; // one that the row, column or box has already
        for (int i = 0; i < 81 && !digit; i++)
            if (g->clues[i] && (i / 9 == wrong / 9 || i % 9 == wrong % 9))
                digit = g->clues[i];
        if (full) {
            for (int i = 0; i < 81; i++)
                if (!g->clues[i])
                    g->board.grid[i] = i == wrong ? 0 : g->answer[i];
            memset(g->board.notes, 0, sizeof g->board.notes);
        }
        Move told = place(digit);
        CHECK(told == (full ? FULL_WRONG : tells ? WRONG : CHANGED));
        CHECK(g->board.grid[wrong] == digit && g->board.selected == wrong && !g->board.solved);
        CHECK(game_clash(g, (unsigned)wrong)); // it is one, whether it is marked or not
        CHECK(drawn(0));
        view.clashes = !view.clashes;
        CHECK(drawn(1));
        int x = 16 + wrong % 9 * 465 / 10, y = 76 + wrong / 9 * 465 / 10;
        CHECK(differing(x + 2, y + 2, x + 43, y + 43) > 0);
        view.clashes = false;
        CHECK(drawn(1));
        CHECK((differing(x + 2, y + 2, x + 43, y + 43) > 0) == marks);
    }
    return 0;
}
/* Tab goes round Close, the theme and the six switches both ways. */
static int round_of_keys(void) {
    CHECK(shown(false) && opened());
    const im_content_dialog *d = &view.question.dialog;
    CHECK(d->focus == IM_DIALOG_CLOSE);
    for (int round = 0; round < 2; round++) {
        for (int i = 0; i < SETTINGS; i++)
            CHECK(!strike(9, 0) && d->focus == IM_DIALOG_CONTENT && view.cards.at == i);
        CHECK(!strike(9, 0) && d->focus == IM_DIALOG_CLOSE);
    }
    for (int i = SETTINGS - 1; i >= 0; i--)
        CHECK(!strike(9, IM_MOD_SHIFT) && d->focus == IM_DIALOG_CONTENT && view.cards.at == i);
    CHECK(!strike(9, IM_MOD_SHIFT) && d->focus == IM_DIALOG_CLOSE && !strike(9, 0));
    for (int i = SET_CLASHES; i < SETTINGS; i++) {
        unsigned was = stand();
        CHECK(!strike(9, 0) && view.cards.at == i);
        CHECK(!strike(13, 0) && !strike('5', 0) && !strike(32, IM_MOD_CTRL) && stand() == was);
        CHECK(question_shown(&view) && drawn(0));
        view.question.keyboard = false;
        CHECK(drawn(1) && differing(0, 0, 450, view.height) > 100); // a ring shows where it is
        view.question.keyboard = true;
        Command c;
        window_event(&view, &(im_event){.kind = IM_KEY_DOWN, .key = 32}, &c);
        CHECK(!c && stand() == was);
        window_event(&view, &(im_event){.kind = IM_KEY_DOWN, .key = 32, .key_repeat = true}, &c);
        CHECK(!c && stand() == was);
        window_event(&view, &(im_event){.kind = IM_KEY_UP, .key = 32}, &c);
        CHECK(c == SETTING && view.setting == i && stand() == (was ^ 1u << i) && send(c));
        // Space goes down here and comes up elsewhere, or not at all.
        window_event(&view, &(im_event){.kind = IM_KEY_DOWN, .key = 32}, &c);
        CHECK(!strike(9, 0) && !strike(9, IM_MOD_SHIFT));
        window_event(&view, &(im_event){.kind = IM_KEY_DOWN, .key = 32, .key_repeat = true}, &c);
        window_event(&view, &(im_event){.kind = IM_KEY_UP, .key = 32}, &c);
        CHECK(!c && stand() == (was ^ 1u << i));
        window_event(&view, &(im_event){.kind = IM_KEY_DOWN, .key = 32}, &c);
        window_event(&view, &(im_event){.kind = IM_WINDOW_ACTIVE_CHANGED}, &c);
        window_event(&view, &(im_event){.kind = IM_WINDOW_ACTIVE_CHANGED, .active = true}, &c);
        window_event(&view, &(im_event){.kind = IM_KEY_UP, .key = 32}, &c);
        CHECK(!c && stand() == (was ^ 1u << i));
    }
    CHECK(key(27) && !question_shown(&view));
    return 0;
}
/* Press, drag and what must turn nothing. */
static int presses(void) {
    for (int device = MOUSE; device <= PEN; device++) {
        CHECK(shown(false) && opened());
        for (int i = SET_CLASHES; i < SETTINGS; i++) {
            unsigned was = stand(), then = was ^ 1u << i;
            Point at = middle(i), other = at, end = at, off = at;
            CHECK(!pointer(up(device), device, at) && stand() == was); // it began before the dialog
            CHECK(!pointer(down(device), device, at) && stand() == was);
            CHECK(pointer(up(device), device, at) == SETTING && stand() == then && send(SETTING));
            // Dragged past the middle and back it is as it was, and dragged across it has turned.
            int to = was >> i & 1 ? 1 : -1; // it stands the other way now
            end.x += to * 15 * IM_ONE;
            CHECK(!pointer(down(device), device, at) && !pointer(move(device), device, end));
            CHECK(view.cards.switches[i].dragging && !pointer(move(device), device, at));
            CHECK(!pointer(up(device), device, at) && stand() == then);
            CHECK(!pointer(down(device), device, at) && !pointer(move(device), device, end));
            CHECK(pointer(up(device), device, end) == SETTING && stand() == was && send(SETTING));
            // Let go beside it.
            off.y += 45 * IM_ONE;
            CHECK(!pointer(down(device), device, at) && !pointer(move(device), device, off));
            CHECK(!pointer(up(device), device, off) && stand() == was);
            // What Windows takes away, and what changes under it.
            static const im_event ends[] = {{.kind = IM_WINDOW_ACTIVE_CHANGED},
                                            {.kind = IM_DPI_CHANGED},
                                            {.kind = IM_WINDOW_MINIMIZED_CHANGED, .minimized = true},
                                            {.kind = IM_SESSION_LOCK_CHANGED, .session_locked = true}};
            for (int k = 0; k < 4; k++) {
                Command c;
                CHECK(!pointer(down(device), device, at));
                window_event(&view, &ends[k], &c);
                CHECK(!c && !pointer(up(device), device, at) && stand() == was);
                window_event(&view, &(im_event){.kind = IM_WINDOW_ACTIVE_CHANGED, .active = true}, &c);
            }
            Point across = {at.x - to * 15 * IM_ONE, at.y};
            CHECK(!pointer(down(device), device, at) && !pointer(move(device), device, across));
            CHECK(view.cards.switches[i].dragging);
            view.text_scale = 225; // the cards move under it
            CHECK(drawn(0) && !pointer(up(device), device, across) && stand() == was);
            view.text_scale = 100;
            CHECK(drawn(0) && !strike(36, 0) && drawn(0)); // it scrolled to what has the focus
            // The next press is a new one, also on another switch.
            Command gone;
            int next = i == SET_TIMER ? SET_CLASHES : i + 1;
            CHECK(!pointer(down(device), device, at));
            window_event(&view, &ends[0], &gone);
            window_event(&view, &(im_event){.kind = IM_WINDOW_ACTIVE_CHANGED, .active = true}, &gone);
            CHECK(press(device, middle(next)) == SETTING && view.setting == next && send(SETTING));
            CHECK(!pointer(down(device), device, at));
            CHECK(!pointer(device != MOUSE ? IM_TOUCH_CANCEL : IM_POINTER_CANCEL, device, at));
            CHECK(press(device, middle(next)) == SETTING && view.setting == next && send(SETTING));
            CHECK(stand() == was);
            // A second contact beside it, on another switch and on Close.
            int one = i == SET_CLASHES ? SET_TIMER : i - 1, second = device == TOUCH ? MOUSE : TOUCH;
            other = middle(one);
            im_rect close = laid()->buttons[IM_DIALOG_CLOSE];
            Point below = {(close.left + close.right) / 2,
                           (close.top + close.bottom) / 2 + title_height(&view)};
            CHECK(!pointer(down(device), device, at) && !press(second, other) && !press(second, below));
            CHECK(question_shown(&view) && stand() == was);
            CHECK(!pointer(up(device), device, off) && stand() == was);
            CHECK(!pointer(down(device), device, below) &&
                  !press(second, other)); // and beside a press on Close
            CHECK(!pointer(up(device), device, off) && question_shown(&view) && stand() == was);
            CHECK(!pointer(down(device), device, at));
            CHECK(pointer(up(device), device, at) == SETTING && send(SETTING) && stand() == then);
        }
        // Beside the switch only a finger still hits it, and the card itself is no button.
        Point at = middle(SET_SAME);
        at.y += 15 * IM_ONE;
        unsigned was = stand();
        CHECK((press(device, at) == SETTING) == (device == TOUCH));
        CHECK((stand() != was) == (device == TOUCH));
        at.x -= 200 * IM_ONE;
        was = stand();
        CHECK(!press(device, at) && stand() == was && question_shown(&view) && key(27));
    }
    return 0;
}
static const char *button_words(void) {
    Element parts[QUESTION_NODES];
    int n = question_elements(&view, parts);
    for (int i = 0; i + 1 < n; i++)
        if (parts[i].name && im_equal(parts[i].name, "btn") && parts[i].fill == CONTROL)
            return parts[i + 1].name;
    return "";
}
static Point row(int i) {
    const Menus *m = &view.menus;
    im_rect r = m->rows[i].bounds;
    return (Point){m->box.left + (r.left + r.right) / 2, m->box.top + (r.top + r.bottom) / 2};
}
static bool menu_marks(unsigned theme) {
    const Menus *m = &view.menus;
    for (unsigned i = 0; i < 3; i++)
        if (m->items[i].checked != (i == theme) || !im_equal(m->items[i].label, theme_names[i]))
            return false;
    return m->menu.count == 3;
}
/* The theme's button and its menu over the dialog. */
static int themes(void) {
    for (int device = MOUSE; device <= PEN; device++) {
        CHECK(shown(false) && opened());
        before = *view.game;
        for (unsigned theme = 1; theme < 4; theme++) {
            unsigned now_on = theme - 1, next = theme % 3;
            view.now_ms += 1000;
            CHECK(im_equal(button_words(), theme_names[now_on]));
            CHECK(!press(device, middle(SET_THEME)) && menu_shown(&view) && view.menus.owner == THEME_BUTTON);
            CHECK(menu_marks(now_on) && drawn(0) && (device != TOUCH || !view.cards.hover));
            im_rect b = settings_button(&view), m = view.menus.box;
            CHECK(m.right - b.right < 2 * IM_ONE && b.right - m.right < 2 * IM_ONE && m.left >= 0);
            // A press outside closes the menu alone and does nothing under it.
            unsigned was = stand();
            CHECK(!press(device, middle(SET_TIMER)) && !menu_shown(&view) && question_shown(&view));
            CHECK(!view.menus.swallow); // and with that press it is over
            view.now_ms += 1000;
            CHECK(!press(device, middle(SET_THEME)) && menu_shown(&view));
            CHECK(!pointer(down(device), device, middle(SET_TIMER)) && !strike(18, 0) && !view.menus.bar);
            CHECK(!pointer(up(device), device, middle(SET_TIMER)) && stand() == was); // nor Alt meanwhile
            CHECK(stand() == was && setting_get(&file.current, SET_THEME) == now_on);
            view.now_ms += 1000;
            CHECK(!press(device, middle(SET_THEME)) && menu_shown(&view) && drawn(0));
            view.now_ms += 1000;
            CHECK(press(device, row((int)next)) == SETTING && view.setting == SET_THEME);
            CHECK(send(SETTING) && !menu_shown(&view) && question_shown(&view) && !file.dirty);
            CHECK(file.current.prefs.theme == next && kept.prefs.theme == next && drawn(0));
            CHECK(view.question.dialog.focus == IM_DIALOG_CONTENT && view.cards.at == SET_THEME);
            kept.prefs.x++; // the one that is chosen already is not saved again
            view.now_ms += 1000;
            CHECK(!press(device, middle(SET_THEME)) && menu_shown(&view) && drawn(0));
            view.now_ms += 1000;
            CHECK(press(device, row((int)next)) == SETTING && send(SETTING) && !menu_shown(&view));
            CHECK(kept.prefs.x != file.current.prefs.x && file.current.prefs.theme == next && drawn(0));
        }
        CHECK(!memcmp(view.game, &before, sizeof before) && key(27) && !question_shown(&view));
    }
    // By the keys: Down, Space and Enter open it, Escape and Tab leave it, and the dialog stays.
    static const int openers[] = {40, 32, 13};
    CHECK(shown(false) && opened() && !strike(9, 0));
    Command stood = view.focus;                                      // under the dialog, for when it closes
    CHECK(!strike(18, 0) && !view.menus.bar && view.focus == stood); // Alt has no menu bar here
    for (int i = 0; i < 3; i++) {
        view.now_ms += 1000;
        CHECK(!strike(openers[i], 0) && menu_shown(&view) && drawn(0));
        CHECK(!strike(37, 0) && !strike(39, 0) && menu_shown(&view) && view.menus.owner == THEME_BUTTON);
        CHECK(!strike(27, 0) && !menu_shown(&view) && question_shown(&view));
        CHECK(view.question.dialog.focus == IM_DIALOG_CONTENT && !view.cards.at && !file.current.prefs.theme);
        CHECK(view.focus == stood);
    }
    view.now_ms += 1000;
    CHECK(!strike(40, 0) && menu_shown(&view) && !strike(40, 0) && strike(13, 0) == SETTING && send(SETTING));
    CHECK(file.current.prefs.theme == USE_LIGHT && question_shown(&view) && !menu_shown(&view));
    // A key that goes down on the button and is let go after Tab or Escape opens nothing.
    Command c;
    window_event(&view, &(im_event){.kind = IM_KEY_DOWN, .key = 32}, &c);
    CHECK(!strike(27, 0) && question_shown(&view));
    window_event(&view, &(im_event){.kind = IM_KEY_UP, .key = 32}, &c);
    CHECK(!c && !menu_shown(&view) && question_shown(&view));
    window_event(&view, &(im_event){.kind = IM_KEY_DOWN, .key = 13, .key_repeat = true}, &c);
    window_event(&view, &(im_event){.kind = IM_KEY_UP, .key = 13}, &c); // it went down before
    CHECK(!c && !menu_shown(&view) && question_shown(&view));
    window_event(&view, &(im_event){.kind = IM_KEY_DOWN, .key = 13}, &c);
    window_event(&view, &(im_event){.kind = IM_WINDOW_ACTIVE_CHANGED}, &c);
    window_event(&view, &(im_event){.kind = IM_WINDOW_ACTIVE_CHANGED, .active = true}, &c);
    window_event(&view, &(im_event){.kind = IM_KEY_UP, .key = 13}, &c);
    CHECK(!c && !menu_shown(&view) && question_shown(&view));
    CHECK(!pointer(IM_POINTER_DOWN, MOUSE, middle(SET_THEME)));
    CHECK(!pointer(IM_POINTER_UP, MOUSE, middle(SET_CHECK)) && !menu_shown(&view));
    CHECK(key(27) && !question_shown(&view) && !menu_shown(&view));
    return 0;
}
/* Windows' own light and dark count only with "Use system setting", and a contrast theme before all. */
static int follows(void) {
    static uint32_t first[3];
    for (int theme = 0; theme < 3; theme++) {
        CHECK(shown(false) && opened());
        setting_put(&file.current, SET_THEME, (unsigned)theme);
        view.cards.theme = (unsigned)theme;
        for (int system = 0; system < 3; system++) {
            windows.palette.theme = system == 0 ? IM_LIGHT : system == 1 ? IM_DARK : IM_CONTRAST;
            CHECK(drawn(0) && im_equal(button_words(), theme_names[theme]));
            uint32_t top = pixels[0][100 * page(0).stride + 60];
            if (!theme) {
                first[system] = top;
                CHECK(system != 1 || first[0] != first[1]);
            } else
                CHECK(top == first[system == 2 ? 2 : theme - 1]);
            CHECK(file.current.prefs.theme == theme);
        }
        CHECK(key(27));
    }
    return 0;
}
/* A save that fails keeps the setting here, and the next one that works writes them all. */
/* The end of a pen and its button turn nothing, neither here nor on the page. */
static int pens(void) {
    static const uint32_t held[] = {IM_PEN_FLAG_BARREL, IM_PEN_FLAG_INVERTED | IM_PEN_FLAG_ERASER};
    for (int i = 0; i < 2; i++) {
        CHECK(shown(false));
        im_rect b = view.keys[2 * (TOOL_NOTES - TOOL_UNDO)].box;
        Point notes_key = {(b.left + b.right) / 2, (b.top + b.bottom) / 2};
        pen = held[i];
        CHECK(!press(PEN, notes_key) && !view.pressed);
        CHECK(opened());
        unsigned stood = stand();
        CHECK(!press(PEN, middle(SET_CHECK)) && !press(PEN, middle(SET_THEME)));
        CHECK(stand() == stood && !menu_shown(&view));
        pen = 0;
        CHECK(!pointer(IM_TOUCH_DOWN, PEN, middle(SET_CHECK)));
        pen = held[i]; // its button goes down while it touches
        CHECK(!pointer(IM_TOUCH_MOVE, PEN, middle(SET_CHECK)));
        pen = 0;
        CHECK(!pointer(IM_TOUCH_UP, PEN, middle(SET_CHECK)) && stand() == stood);
        CHECK(press(PEN, middle(SET_CHECK)) == SETTING && send(SETTING) && key(27));
        CHECK(press(PEN, notes_key) == TOOL_NOTES);
    }
    return 0;
}
/* A pen reaches the last card without a key, and what has the focus stays in view when the text grows. */
static int larger(void) {
    const im_content_dialog *d = &view.question.dialog;
    for (int device = TOUCH; device <= PEN; device++) {
        CHECK(shown(false));
        view.text_scale = 225;
        CHECK(opened() && d->layout.limit > 0);
        for (int n = 0; n < 20 && d->offset < d->layout.limit; n++) {
            Point from = {laid()->content.left + 5 * IM_ONE, // beside the words
                          (laid()->content.top + laid()->commands.top) / 2 + title_height(&view)};
            CHECK(!pointer(down(device), device, from));
            from.y -= 60 * IM_ONE;
            CHECK(!pointer(move(device), device, from) && !pointer(up(device), device, from) && drawn(0));
        }
        CHECK(d->offset == d->layout.limit);
        CHECK(press(device, middle(SET_TIMER)) == SETTING && view.setting == SET_TIMER && send(SETTING));
        CHECK(key(27));
    }
    CHECK(shown(false) && opened() && !strike(9, IM_MOD_SHIFT) && view.cards.at == SET_TIMER && drawn(0));
    view.text_scale = 225;
    CHECK(drawn(0) && drawn(0) && d->layout.limit > 0); // the window has grown with the text
    im_rect b = view.cards.control[SET_TIMER];
    CHECK(b.top - d->offset >= 0);
    CHECK(b.bottom - d->offset <= laid()->commands.top - laid()->content.top);
    CHECK(!strike(36, 0) && d->offset == 0 && drawn(0) && d->offset == 0); // it can still be scrolled away
    CHECK(key(27));
    return 0;
}
static int failures(void) {
    for (int entry = 0; entry < 2; entry++) {
        CHECK(shown(entry) && opened());
        kept = file.current;
        static Save old;
        memcpy(&old, &kept, sizeof old);
        result = SAVE_RETRY;
        CHECK(press(MOUSE, middle(SET_PEERS)) == SETTING && send(SETTING) && file.dirty && !view.peers);
        view.now_ms += 1000;
        CHECK(press(MOUSE, middle(SET_CHECK)) == SETTING && send(SETTING) && file.dirty);
        CHECK(!memcmp(&old, &kept, sizeof old) && question_shown(&view));
        CHECK(!file.current.prefs.peers && file.current.game.auto_check == 1);
        result = SAVE_WRITTEN;
        view.now_ms += 1000;
        CHECK(press(MOUSE, middle(SET_LEFT)) == SETTING && send(SETTING) && !file.dirty);
        CHECK(!kept.prefs.peers && kept.game.auto_check == 1 && !kept.prefs.remaining && kept.prefs.clashes);
        result = SAVE_RETRY; // and closing the dialog saves what could not be saved
        view.now_ms += 1000;
        CHECK(press(MOUSE, middle(SET_LEFT)) == SETTING && send(SETTING) && file.dirty);
        CHECK(!kept.prefs.remaining);
        result = SAVE_WRITTEN;
        CHECK(key(27) && !file.dirty && kept.prefs.remaining && view.entering == (entry == 1));
        if (entry) { // without what was typed, so that Cancel asks nothing
            CHECK(send(OWN_CANCEL) && !view.entering && !view.peers && view.game->auto_check == 1);
        }
    }
    return 0;
}
static bool within(im_rect a, im_rect b) {
    return a.left >= b.left && a.right <= b.right + IM_ONE && a.top >= b.top - IM_ONE &&
           a.bottom <= b.bottom + IM_ONE;
}
/* Each card has all of its words and its switch, one under the other, and each switch can be reached. */
static int fits(void) {
    static const int scales[] = {IM_ONE, IM_ONE * 3 / 2, IM_ONE * 3};
    static const unsigned sizes[] = {100, 150, 225};
    for (int n = 0; n < 18; n++) {
        CHECK(shown(false));
        windows.palette.theme = n / 9 ? IM_CONTRAST : IM_LIGHT;
        view.scale = scales[n / 3 % 3];
        view.text_scale = sizes[n % 3];
        view.client_height = view.height * IM_ONE;
        CHECK(opened());
        const im_content_dialog *d = &view.question.dialog;
        const Cards *c = &view.cards;
        im_fixed width = laid()->content.right - laid()->content.left;
        CHECK((laid()->limit > 24 * IM_ONE) == (n % 3 > 0));
        for (int i = 0; i < SETTINGS; i++) {
            im_rect card = c->card[i];
            CHECK(!card.left && card.right == width &&
                  (!i || card.top == c->card[i - 1].bottom + 4 * IM_ONE));
            CHECK(within(c->name[i], card) && within(c->about[i], card) && within(c->control[i], card));
            CHECK(c->about[i].top >= c->name[i].bottom && c->about[i].right - c->about[i].left >= width / 4);
            CHECK(c->control[i].left >= c->about[i].right || c->control[i].top >= c->about[i].bottom);
        }
        for (int i = 0; i < SETTINGS; i++) { // the keys bring each one into view
            CHECK(!strike(9, 0) && c->at == i && drawn(1));
            im_fixed top = c->control[i].top - d->offset, room = laid()->commands.top - laid()->content.top;
            CHECK(top >= 0 && c->control[i].bottom - d->offset <= room);
            if (!i)
                continue;
            unsigned was = stand();
            view.now_ms += 1000;
            CHECK(press(n % 2 ? TOUCH : MOUSE, middle(i)) == SETTING && stand() == (was ^ 1u << i));
            CHECK(send(SETTING));
        }
        CHECK(!strike(9, 0) && d->focus == IM_DIALOG_CLOSE && !strike(9, 0) && c->at == 0 && !d->offset);
        CHECK(!strike(40, 0) && menu_shown(&view) && !d->offset && drawn(1)); // Down scrolls nothing as well
        im_rect m = view.menus.box;
        CHECK(m.left >= 0 && m.right <= 450 * IM_ONE && m.top >= 0 && m.bottom <= view.height * IM_ONE);
        CHECK(!strike(27, 0) && key(27) && !question_shown(&view));
    }
    return 0;
}
/* Windows' animations go off while the knob is on its way: it is there in the next frame. And on again. */
static int stopped(void) {
    static uint32_t rest[450 * 800];
    CHECK(shown(false));
    view.reduced = false;
    CHECK(opened());
    Point at = middle(SET_CHECK);
    for (int round = 0; round < 2; round++) {
        CHECK(press(TOUCH, at) == SETTING && send(SETTING));
        view.now_ms += 40;
        CHECK(question_frame(&view) && drawn(0));
        view.reduced = true;
        CHECK(!question_frame(&view) && drawn(1));
        memcpy(rest, pixels[1], sizeof rest);
        view.now_ms += 1000;
        CHECK(!question_frame(&view) && drawn(1) && !memcmp(rest, pixels[1], sizeof rest));
        CHECK(memcmp(rest, pixels[0], sizeof rest)); // it was on its way before
        view.reduced = false;
        CHECK(!question_frame(&view));
    }
    CHECK(key(27));
    return 0;
}
/* The knob moves for a moment, or with reduced motion not at all, and stands at its side after it. */
static int movement(void) {
    static uint32_t rest[450 * 800];
    for (int reduced = 0; reduced < 2; reduced++) {
        CHECK(shown(false));
        view.reduced = reduced;
        CHECK(opened() && !question_frame(&view));
        Point at = middle(SET_CHECK);
        int x = at.x / IM_ONE, y = at.y / IM_ONE;
        CHECK(press(TOUCH, at) == SETTING && send(SETTING));
        view.now_ms += 40;
        CHECK((question_frame(&view) > 0) == !reduced && drawn(0));
        view.now_ms += 1000;
        CHECK(!question_frame(&view) && drawn(1));
        CHECK((differing(x - 20, y - 10, x + 20, y + 10) > 0) == !reduced);
        CHECK(pixels[1][y * 450 + x + 10] == style.colour[SWITCH_KNOB]);
        memcpy(rest, pixels[1], sizeof rest);
        // Over it the knob is larger, and pressed it is wider.
        CHECK(!pointer(IM_POINTER_MOVE, MOUSE, at) && drawn(0) &&
              differing(x - 20, y - 10, x + 20, y + 10) > 0);
        memcpy(pixels[1], pixels[0], sizeof rest);
        CHECK(!pointer(IM_POINTER_DOWN, MOUSE, at) && drawn(0));
        CHECK(differing(x - 20, y - 10, x + 20, y + 10) > 0);
        CHECK(pixels[0][y * 450 + x + 15] == style.colour[SWITCH_KNOB]);
        CHECK(pointer(IM_POINTER_UP, MOUSE, at) == SETTING && send(SETTING));
        view.now_ms += 1000;
        CHECK(!pointer(IM_POINTER_MOVE, MOUSE, (Point){10 * IM_ONE, 300 * IM_ONE}) && drawn(0));
        CHECK(pixels[0][y * 450 + x - 10] == style.colour[SECONDARY] || style.colour[SECONDARY] >> 24 < 255);
        CHECK(key(27));
    }
    return 0;
}

int im_main(void) {
    static int (*const parts[])(void) = {effects,  notes, checks,   round_of_keys, presses, themes, follows,
                                         failures, fits,  movement, both,          pens,    larger, stopped};
    if (!view_init(&view, &file.current.game))
        return 1;
    flow = (Flow){.view = &view, .file = &file, .now = now, .maker = {.fill = fill, .day = day}};
    view.menus.today = today;
    view.text_scale = 100;
    view.client_width = 450 * IM_ONE;
    for (unsigned i = 0; i < sizeof parts / sizeof parts[0]; i++) {
        int line = parts[i]();
        if (line) {
            im_text t = {0};
            im_add(&t, "tests/settings_tests.c:");
            im_add_number(&t, line, 1);
            im_add(&t, "\n");
            im_print(t.data);
            return 1;
        }
    }
    return 0;
}
