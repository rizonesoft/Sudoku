/* A puzzle of one's own: typed, pasted, refused, begun and cancelled. */
#include "flow_fixture.h"

/* The engine's answer, or the one that is asked for. CMakeLists.txt puts this in its place. */
static OwnStatus answered;
OwnStatus check_probe(const uint8_t draft[81], Work work, OwnResult *out) {
    OwnStatus status = own_check(draft, work, out);
    return answered ? answered : status;
}

/* The clipboard of the test. */
static const char *copied;
static size_t copied_length;
static im_clipboard_error trouble;
static int reads;
static im_clipboard_error clipboard(char *text, size_t *length) {
    reads++;
    if (trouble)
        return trouble;
    memcpy(text, copied, copied_length < OWN_MAX_TEXT + 1 ? copied_length : OWN_MAX_TEXT + 1);
    *length = copied_length;
    return IM_CLIPBOARD_OK;
}
static bool chord(int k, uint32_t mods, bool repeat) {
    Command c;
    im_event e = {.kind = IM_KEY_DOWN,
                  .key = k,
                  .mods = mods,
                  .key_repeat = repeat,
                  .physical_shift = mods & IM_MOD_SHIFT};
    window_event(&view, &e, &c);
    if (c)
        return send(c);
    e.kind = IM_KEY_UP;
    window_event(&view, &e, &c);
    return !c || send(c);
}
static bool put(const char *text) {
    copied = text;
    copied_length = im_length(text);
    trouble = IM_CLIPBOARD_OK;
    return chord('V', IM_MOD_CTRL, false);
}
static bool twice; /* the next press is the second of a double click */
static bool press(int device, im_rect r) {
    Command c;
    im_event e = {.kind = device ? IM_TOUCH_DOWN : IM_POINTER_DOWN,
                  .pointer_kind = device == 1 ? IM_POINTER_KIND_TOUCH
                                  : device    ? IM_POINTER_KIND_PEN
                                              : IM_POINTER_KIND_MOUSE,
                  .mouse_button = device ? 0 : IM_MOUSE_BUTTON_PRIMARY,
                  .is_double_click = twice,
                  .x = (r.left + r.right) / (2 * IM_ONE),
                  .y = (r.top + r.bottom) / (2 * IM_ONE)};
    window_event(&view, &e, &c);
    if (c && !send(c))
        return false;
    e.kind = device ? IM_TOUCH_UP : IM_POINTER_UP;
    window_event(&view, &e, &c);
    return !c || send(c);
}
static const Element *control(Command c) {
    for (int i = 0; i < view.count + view.key_count; i++)
        if (element(&view, i)->button == c)
            return element(&view, i);
    return NULL;
}
static const char first_words[] = "Type the numbers of your puzzle, then choose Start.";
static const char grid[] =
    "000000010400000000020000000000050407008000300001090000300400200050100000000806000";
static bool entering(void) {
    return view.entering && view.game == &flow.own.draft && !replaced && control(OWN_START) &&
           control(OWN_CANCEL) && !control(SAY_CLOSE) && !control(SAY_NEXT) && !message_has(&view, SAY_CLOSE);
}
/* The saved session, except for the clock's own running. */
static Save old;
static bool untouched(void) {
    static Save s;
    memcpy(&s, &file.current, sizeof s);
    s.game.last = old.game.last;
    s.game.started = old.game.started;
    return !memcmp(&s, &old, sizeof s);
}
static bool open_entry(void) {
    if (!send(PICK_OWN) || !entering())
        return false;
    memcpy(&old, &file.current, sizeof old);
    return true;
}
static int typed(void) {
    int n = 0;
    for (int i = 0; i < 81; i++) {
        if (view.game->clues[i] != view.game->board.grid[i])
            return -1;
        n += view.game->clues[i] != 0;
    }
    return n;
}
/* What of a square is in the colours of a clash, and with `under` only the line below its number, where no
 * digit reaches. */
static int marked(int cell, bool under) {
    static uint32_t frame[450 * 800];
    im_appearance system;
    Style style;
    im_appearance_defaults(&system);
    appearance(&style, &system, USE_DARK);
    im_surface s = {.pixels = frame, .stride = 450, .width = 450, .height = 800, .scale = IM_ONE};
    if (!render(&view, &s, &style, true, false))
        return -1;
    im_rect r = grid_cell(view.grid, cell);
    int n = 0;
    int line = (r.top + r.bottom) / 2 / IM_ONE + 11;
    for (int y = under ? line : r.top / IM_ONE; y < (under ? line + 4 : r.bottom / IM_ONE); y++)
        for (int x = r.left / IM_ONE; x < r.right / IM_ONE; x++)
            n += frame[y * 450 + x] == style.colour[WARN] ||
                 frame[y * 450 + x] == style.colour[under ? CLASH_TEXT : CLASH_FILL];
    return n;
}
static int red(int cell) { return marked(cell, false); }
static bool underlined(int cell) { return marked(cell, true) >= 24; }

/* Every way to give, replace and take away a number, and what the page says meanwhile. */
static int types(void) {
    for (int way = 0; way < 5; way++) {
        CHECK(fresh() && open_entry());
        Game *g = view.game;
        CHECK(!typed() && !g->elapsed && im_equal(view.clock, "00:00") && im_equal(view.said, first_words));
        CHECK(im_equal(view.place, "Your own puzzle") && im_equal(view.left, "0 numbers") && !view.focus);
        CHECK(view.title == HARD && view.height == 752);
        unsigned times = view.times_said; // the words still stand there, and are not told for each number
        for (int cell = 0; cell < 81; cell += 40)
            for (int digit = 9; digit > 0; digit -= 4) {
                if (way < 3)
                    CHECK(press(way, grid_cell(view.grid, cell)) &&
                          press(way, control(DIGIT_1 + digit - 1)->box));
                else {
                    for (int k = 0; k < 9 && g->board.selected / 9 != cell / 9; k++)
                        CHECK(key(40));
                    for (int k = 0; k < 9 && g->board.selected != cell; k++)
                        CHECK(key(39));
                    CHECK(key((way == 3 ? '0' : 0x60) + digit));
                }
                CHECK(g->board.selected == cell && g->clues[cell] == digit && typed() == 1);
                CHECK(im_equal(view.left, "1 number") && im_equal(view.said, first_words));
                if (digit == 1) {
                    static const int keys[] = {46, 8, '0', 0x60};
                    CHECK(way < 3 ? press(way, control(TOOL_ERASE)->box)
                                  : key(keys[way - 3 + cell / 40 % 2 * 2]));
                    CHECK(!typed());
                }
            }
        CHECK(!g->used && !g->started && untouched() && view.times_said == times);
    }
    // Two quick clicks or taps lock a digit in play. Here they give the same number twice.
    for (int device = 0; device < 3; device++) {
        CHECK(fresh() && open_entry() && press(device, grid_cell(view.grid, 40)));
        for (int k = 0; k < 4; k++) {
            twice = !device && k % 2;
            CHECK(press(device, control(DIGIT_1 + 4)->box) && !view.lock && view.game->clues[40] == 5 &&
                  typed() == 1);
        }
        twice = false;
    }
    // Two alike are both marked when the second is typed, and with the setting off neither is.
    view.clashes = true;
    static const int twins[] = {8, 72, 20};
    for (int i = 0; i < 3; i++) {
        CHECK(fresh() && open_entry() && key('5') && !red(0));
        CHECK(press(0, grid_cell(view.grid, twins[i])) && key('5') && underlined(0) && underlined(twins[i]));
        view.clashes = false;
        CHECK(!red(0) && !red(twins[i]) && !marked(0, true) && !marked(twins[i], true));
        view.clashes = true;
        CHECK(underlined(0) && press(0, grid_cell(view.grid, 40)) && underlined(twins[i]));
        CHECK(press(0, grid_cell(view.grid, twins[i])) && key('6') && !red(0) && !red(twins[i]) &&
              !marked(0, true) && !marked(twins[i], true));
    }
    return 0;
}
/* What is off does nothing by its key, its button and its menu, and neither does a lock. */
static int refuses(void) {
    static const int keys[] = {'N', 'H', 'P', 'C', 27};
    static const Command off[] = {TOOL_UNDO, TOOL_REDO, TOOL_NOTES, TOOL_CHECK, TOOL_HINT, PAUSE};
    static Game draft;
    CHECK(fresh() && begin(ENTRY) && send(PICK_OWN) && key(9) && key(13) && entering() && key('5') &&
          key(39));
    memcpy(&old, &file.current, sizeof old);
    memcpy(&draft, view.game, sizeof draft);
#define SAME                                                                                                 \
    (!memcmp(&draft, view.game, sizeof draft) && untouched() && entering() && !view.lock && !view.notes)
    for (int i = 0; i < 5; i++)
        CHECK(key(keys[i]) && SAME);
    CHECK(chord('Z', IM_MOD_CTRL, false) && chord('Y', IM_MOD_CTRL, false) && SAME);
    for (int i = 0; i < 6; i++) {
        CHECK(!key_enabled(&view, off[i]) || off[i] == PAUSE);
        for (int device = 0; device < 3; device++)
            CHECK(press(device, control(off[i])->box) && SAME);
    }
    CHECK(chord('5', IM_MOD_SHIFT, false) && SAME);
    for (int device = 0; device < 3; device++) { // a long press
        im_rect r = control(DIGIT_9)->box;
        Command c;
        im_event e = {.kind = device ? IM_TOUCH_DOWN : IM_POINTER_DOWN,
                      .pointer_kind = device == 1 ? IM_POINTER_KIND_TOUCH
                                      : device    ? IM_POINTER_KIND_PEN
                                                  : IM_POINTER_KIND_MOUSE,
                      .mouse_button = device ? 0 : IM_MOUSE_BUTTON_PRIMARY,
                      .x = (r.left + r.right) / (2 * IM_ONE),
                      .y = (r.top + r.bottom) / (2 * IM_ONE)};
        window_event(&view, &e, &c);
        view.now_ms += 600;
        hold_step(&view);
        CHECK(!c && !view.lock && !view.held);
        window_event(&view, &(im_event){.kind = IM_WINDOW_FOCUS_LOST}, &c);
        CHECK(SAME);
    }
    // The entries of both menus that would act on it.
    static const Command entries[] = {PICK_OWN, FILL_CELLS, COLOUR_CELL, START_AGAIN};
    for (int i = 0; i < 4; i++) {
        CHECK(menu_open(&view, i ? MORE : DIFFICULTY, false, true));
        bool found = false;
        for (unsigned k = 0; k < MENU_ROWS; k++)
            if (view.menus.sends[k] == (int)entries[i])
                found = view.menus.items[k].disabled && !found;
        CHECK(found && put(grid) && SAME); // nor a paste under a menu
        menu_close(&view);
    }
    CHECK(reads == 0);
    view.picked_level = EASY;
    CHECK(send(PICK_LEVEL) && question_shown(&view) && put(grid) && key('7') && reads == 0);
    CHECK(key(27) && !question_shown(&view) && SAME);
    copied = grid;
    copied_length = 81;
    CHECK(chord('V', IM_MOD_CTRL, true) && reads == 0 && SAME); // a key that is held
    // Away and asleep there is no clock to stop.
    flow_event(&flow, &(im_event){.kind = IM_WINDOW_MINIMIZED_CHANGED, .minimized = true});
    clock_ms += 3600000;
    CHECK(flow_tick(&flow) && !view.game->paused && im_equal(view.clock, "00:00"));
    CHECK(send(OWN_CANCEL) && put(grid) && reads == 0 && !view.entering); // and in play it is no paste
    CHECK(send(PAUSE) && put(grid) && reads == 0 && send(RESUME));
    return 0;
}
/* Each form of a grid, and each text that is none. */
static int pastes(void) {
    static char text[OWN_MAX_TEXT + 100];
    static const char *const gaps[] = {"", " ", "  ", "\n", "\r", "\r\n", "\t"};
    static const char full[] =
        "534678912672195348198342567859761423426853791713924856961537284287419635345286179";
    int forms = 0;
    CHECK(fresh() && open_entry());
    Game *g = view.game;
    for (int form = 0; form < 22; form++) {
        const char *from = form == 21 ? full : grid;
        size_t n = 0;
        for (int i = 0; i < 81; i++) {
            char digit = from[i];
            if (form == 20)
                digit = i % 2 ? '0' : '.';
            else if (form >= 10 && form < 20 && digit == '0')
                digit = '.';
            int kind = form < 20 ? form % 10 : 0;
            if (kind == 8 && !i)
                text[n++] = '\t', text[n++] = ' ';
            text[n++] = digit;
            if (kind < 7 && i % 9 == 8 && i < 80)
                for (const char *p = gaps[kind]; *p; p++)
                    text[n++] = *p;
            if (kind == 7 && i < 80)
                text[n++] = ' ';
        }
        if (form < 20 && form % 10 == 8)
            text[n++] = '\n';
        while (form < 20 && form % 10 == 9 && n < OWN_MAX_TEXT)
            text[n++] = ' ';
        text[n] = 0;
        CHECK(send(TOOL_ERASE) && put(text));
        int empty = -1;
        for (int i = 0; i < 81; i++) {
            int digit = form == 20 ? 0 : from[i] - '0';
            CHECK(g->clues[i] == digit && g->board.grid[i] == digit);
            if (!digit && empty < 0)
                empty = i;
        }
        CHECK(g->board.selected == (empty < 0 ? 80 : empty) && im_equal(view.said, first_words));
        forms++;
    }
    CHECK(forms == 22 && reads == 22);
    CHECK(key('8') && g->clues[80] == 8 && key(46) && !g->clues[80] && key('9')); // a full grid is corrected
    CHECK(send(OWN_START) && im_equal(view.said, "This grid is already complete.") && typed() == 81);
    static const struct {
        im_clipboard_error error;
        size_t length;
        const char *text, *words;
    } bad[] = {{0, 0, "", "The grid has fewer than 81 squares."},
               {0, 3, "123", "The grid has fewer than 81 squares."},
               {0, 82, "0000000000000000000000000000000000000000000000000000000000000000000000000000000001",
                "The grid has more than 81 squares."},
               {0, 5, "12a45", "Use digits, dots, spaces, tabs or line breaks only."},
               {0, 10000000, NULL, "The pasted text is too long. Paste only the grid."},
               {IM_CLIPBOARD_ERR_TOO_LARGE, 0, "", "The pasted text is too long. Paste only the grid."},
               {IM_CLIPBOARD_ERR_MALFORMED, 0, "", "Use digits, dots, spaces, tabs or line breaks only."},
               {IM_CLIPBOARD_ERR_NO_DATA, 0, "", "There is no text to paste."},
               {IM_CLIPBOARD_ERR_BUSY, 0, "", "The clipboard could not be read. Try again."},
               {IM_CLIPBOARD_ERR_OUT_OF_MEMORY, 0, "", "The clipboard could not be read. Try again."},
               {IM_CLIPBOARD_ERR_SYSTEM, 0, "", "The clipboard could not be read. Try again."}};
    static Game draft;
    memcpy(&draft, g, sizeof draft);
    for (unsigned i = 0; i < sizeof bad / sizeof bad[0]; i++) {
        copied = bad[i].text ? bad[i].text : text;
        copied_length = bad[i].length;
        trouble = bad[i].error;
        CHECK(chord('V', IM_MOD_CTRL, false) && im_equal(view.said, bad[i].words));
        CHECK(!memcmp(&draft, g, sizeof draft) && untouched() && entering());
    }
    CHECK(key(38) && im_equal(view.said, bad[10].words)); // a square leaves the words, a number does not
    CHECK(key('1') && im_equal(view.said, first_words));
    return 0;
}
/* Only a puzzle with one solution begins, and then it is played like any other. */
static int starts(void) {
    static const struct {
        const char *text, *words;
    } bad[] = {{"000000000000000000000000000000000000000000000000000000000000000000000000000000000",
                "This puzzle has more than one solution. Add a number that is missing."},
               {"550000000000000000000000000000000000000000000000000000000000000000000000000000000",
                "These numbers cannot be completed. Look for two alike in a row, column or box."},
               {"123456780000000009000000000000000000000000000000000000000000000000000000000000000",
                "These numbers cannot be completed. Look for two alike in a row, column or box."},
               {"100007090030020008009600500005300900010080002600004000300000010040000007007000300",
                "This puzzle needs a solving technique that is not available."}};
    for (int kind = 0; kind < 2; kind++) {
        CHECK(fresh());
        CHECK(kind ? begin(HINTED) && send(PICK_OWN) && key(9) && key(13) && entering() : open_entry());
        memcpy(&old, &file.current, sizeof old);
        for (unsigned i = 0; i < sizeof bad / sizeof bad[0]; i++) {
            CHECK(put(bad[i].text) && send(OWN_START) && im_equal(view.said, bad[i].words));
            CHECK(untouched() && entering() && !memcmp(view.game->clues, view.game->board.grid, 81));
            for (int k = 0; k < 81; k++)
                CHECK(view.game->clues[k] == bad[i].text[k] - '0');
            CHECK(!i || (key(39) && im_equal(view.said, bad[i].words)));
        }
        // What no grid here brings about: the search or the difficulty check gives up.
        static const struct {
            OwnStatus status;
            const char *words;
        } ends[] = {{OWN_SEARCH_LIMIT, "The search stopped before it could confirm a unique solution."},
                    {OWN_GRADE_LIMIT, "The difficulty check reached its limit."},
                    {OWN_GRADE_INVALID, "The difficulty check could not start."},
                    {OWN_INVALID, "Enter digits from 1 to 9 or leave squares empty."}};
        CHECK(put(grid));
        for (int i = 0; i < 4; i++) {
            answered = ends[i].status;
            CHECK(send(OWN_START) && im_equal(view.said, ends[i].words) && untouched() && entering());
            for (int k = 0; k < 81; k++)
                CHECK(view.game->clues[k] == grid[k] - '0' && view.game->board.grid[k] == grid[k] - '0');
        }
        answered = OWN_READY;
        CHECK(put(grid));
        // By the keyboard, first refused by the file.
        for (int k = 0; k < 40 && view.focus != OWN_CANCEL; k++)
            CHECK(key(9));
        CHECK(view.focus == OWN_CANCEL && key(9) && view.focus == OWN_START);
        result = SAVE_RETRY;
        CHECK(key(13) && im_equal(view.said, "This could not be saved. Try again.") && untouched() &&
              entering());
        CHECK(typed() == 17 && view.focus == OWN_START);
        result = SAVE_WRITTEN;
        CHECK(kind ? press(1, control(OWN_START)->box) : key(32));
        Game *g = view.game;
        CHECK(replaced == 1 && saved_origin == OWN_PUZZLE && !saved.puzzle.seed && !saved.selected.day);
        CHECK(!saved.opened.day && !view.entering && g == &file.current.game && view.title == LEVELS + 1);
        CHECK(im_equal(view.said, "It has exactly one solution. Good luck.") && control(SAY_CLOSE));
        CHECK(!g->started && !g->elapsed && !g->used && !view.lock && !view.notes && !g->hint_used);
        CHECK(g->board.selected == 0 && view.level < 0);
        for (int i = 0; i < 81; i++)
            CHECK(g->clues[i] == grid[i] - '0' && g->board.grid[i] == g->clues[i]);
        CHECK(send(SAY_CLOSE)); // main.c's, and here it stays
        g->board.selected = 7;
        CHECK(game_edit(g, PLACE, 2, clock_ms) == FIXED_CELL && !g->started);
        g->board.selected = 0;
        CHECK(game_edit(g, PLACE, g->answer[0], clock_ms) == CHANGED && g->started);
        clock_ms += 1500;
        game_tick(g, clock_ms);
        CHECK(g->elapsed == 1500 && game_edit(g, UNDO, 0, clock_ms) == CHANGED && !g->board.grid[0]);
        CHECK(hint_start(g, &view.hint, CHAIN_BUDGET) == HINT_WHERE);
        for (int i = 0; i < 81; i++)
            if (!g->clues[i]) {
                g->board.selected = i;
                CHECK(game_edit(g, PLACE, g->answer[i], clock_ms) != BAD_MOVE);
            }
        CHECK(g->board.solved);
        message_result(&view);
        CHECK(view.result && !im_equal(view.strong, "") && im_equal(view.said, " "));
    }
    return 0;
}
/* Cancel gives back what waited, from each state it can be in. */
static int cancels(void) {
    enum { UNTOUCHED, RUNNING, HINT, LOCKED, NOTES, SOLVED, STATES };
    for (int state = 0; state < STATES; state++)
        for (int way = 0; way < 4; way++) {
            CHECK(fresh());
            Game *g = view.game;
            message_clear(&view);
            if (state != UNTOUCHED && state != LOCKED)
                begin(ENTRY);
            if (state == HINT) {
                CHECK(hint_start(g, &view.hint, CHAIN_BUDGET) == HINT_WHERE);
                message_hint(&view, hint_next(g, &view.hint));
            }
            if (state == LOCKED)
                view.lock = 3;
            view.notes = state == NOTES;
            if (state == SOLVED) {
                for (int i = 0; i < 81; i++)
                    if (!g->clues[i]) {
                        g->board.selected = i;
                        game_edit(g, PLACE, g->answer[i], clock_ms);
                    }
                CHECK(g->board.solved);
                message_result(&view);
            }
            clock_ms += 2000;
            game_tick(g, clock_ms);
            before = *g;
            char said[sizeof view.said], strong[sizeof view.strong];
            memcpy(said, view.said, sizeof said);
            memcpy(strong, view.strong, sizeof strong);
            Hint hint = view.hint;
            int cell = view.hint_cell;
            clock_ms += 700; // that no tick has counted yet
            if (state != SOLVED && way == 1)
                CHECK(key(9) && view.focus);
            CHECK(send(PICK_OWN));
            bool asked = state != UNTOUCHED && state != LOCKED && state != SOLVED;
            before.elapsed += before.started && !before.board.solved ? 700 : 0;
            CHECK(question_shown(&view) == asked && (!asked || (key(9) && key(13))) && entering() &&
                  !view.game->used && !view.focus);
            CHECK(view.hint_cell < 0 && !view.result && !view.lock && !view.notes);
            CHECK(key('4') && put(grid));
            clock_ms += 60000;
            game_tick(view.game, clock_ms);
            for (int k = 0; k < 40 && way == 3 && view.focus != OWN_CANCEL; k++)
                CHECK(key(9));
            CHECK(way < 3 ? press(way, control(OWN_CANCEL)->box) : key(13));
            CHECK(!view.entering && view.game == g && same_game() && !replaced && view.title == HARD);
            CHECK(!memcmp(said, view.said, sizeof said) && !memcmp(strong, view.strong, sizeof strong));
            CHECK(!memcmp(&hint, &view.hint, sizeof hint) && cell == view.hint_cell);
            CHECK(view.lock == (state == LOCKED ? 3 : 0) && view.notes == (state == NOTES));
            CHECK(view.result == (state == SOLVED) && (view.result ? control(SAY_NEW) != NULL : true));
            uint64_t elapsed = g->elapsed;
            clock_ms += 1000;
            game_tick(g, clock_ms);
            CHECK(g->elapsed - elapsed == (asked ? 1000 : 0));
            CHECK(send(PICK_OWN) && (!asked || (key(9) && key(13))) && entering() && !typed()); // empty again
        }
    return 0;
}
/* Another puzzle asked for while one types. */
static int replaces(void) {
    static const Command ways[] = {PICK_LEVEL, PICK_DAY, PICK_DAY, NEW_GAME};
    static Game draft;
    allow(-1);
    for (int way = 0; way < 4; way++) {
        view.picked_level = MEDIUM;
        view.picked_day = (Date){2026, 12, way == 1 ? 17 : 3};
        // An untouched puzzle and nothing typed: there is nothing to ask.
        CHECK(until(is_full) && fresh() && open_entry() && send(ways[way]) && flow.step != FLOW_ASKED);
        CHECK(until(is_shown) && replaced == 1 && !view.entering && view.game == &file.current.game);
        for (int begun = 0; begun < 2; begun++) { // a number typed, or the puzzle that waits has begun
            CHECK(until(is_full) && fresh());
            CHECK(begun ? begin(ENTRY) && send(PICK_OWN) && key(9) && key(13) : send(PICK_OWN) && key('5'));
            memcpy(&old, &file.current, sizeof old);
            memcpy(&draft, view.game, sizeof draft);
            CHECK(send(ways[way]) && flow.step == FLOW_ASKED && key(27) && entering() && untouched());
            // A save that fails, an exhausted making and Cancel while it is made go back to the numbers.
            CHECK(send(ways[way]));
            result = SAVE_RETRY;
            CHECK(key(9) && key(13) && until(is_shown) && flow.step == FLOW_UNSAVED && untouched());
            CHECK(key(27) && entering() && untouched());
            result = SAVE_WRITTEN;
            allow(0);
            drain();
            CHECK(until(is_held));
            drain(); // the last one that was still allowed
            CHECK(send(ways[way]) && key(9) && key(13) && flow.step == FLOW_MAKING && key(13));
            allow(3); // it comes too late
            CHECK(until(is_held) && flow_tick(&flow) && entering() && untouched());
            drain();
            CHECK(send(ways[way]) && key(9) && key(13) && flow.step == FLOW_MAKING);
            im_mutex_lock(&gate);
            exhausted = -1;
            im_mutex_unlock(&gate);
            allow(-1);
            CHECK(until(is_shown) && flow.step == FLOW_UNMADE && key(27) && entering());
            im_mutex_lock(&gate);
            exhausted = 0;
            im_mutex_unlock(&gate);
            draft.last = view.game->last;
            CHECK(!memcmp(&draft, view.game, sizeof draft) && untouched());
            CHECK(send(ways[way]) && key(9) && key(13) && until(is_shown) && replaced == 1);
            CHECK(!view.entering && view.game == &file.current.game && !message_shown(&view));
            CHECK(!view.game->started && !view.game->elapsed);
        }
    }
    return 0;
}

int im_main(void) {
    static int (*const parts[])(void) = {types, refuses, pastes, starts, cancels, replaces};
    if (!view_init(&view, &file.current.game))
        return 1;
    flow = (Flow){
        .view = &view, .file = &file, .now = now, .maker = {.fill = fill, .day = day}, .own.read = clipboard};
    view.menus.today = today;
    view.text_scale = 100;
    view.client_width = 450 * IM_ONE;
    view.client_height = 752 * IM_ONE;
    view.scale = IM_ONE;
    if (!fresh())
        return 1;
    allow(-1);
    flow_idle(&flow);
    for (unsigned i = 0; i < sizeof parts / sizeof parts[0]; i++) {
        reads = 0;
        int line = parts[i]();
        if (line) {
            im_text t = {0};
            im_add(&t, "tests/own_view_tests.c:");
            im_add_number(&t, line, 1);
            im_add(&t, "\n");
            im_print(t.data);
            return 1;
        }
    }
    return 0;
}
