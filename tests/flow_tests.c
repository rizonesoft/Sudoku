/* What replaces a puzzle and what stops its clock, with a store and a making that the test holds. */
#include "flow.h"
#include <impossible/text.h>

#define CHECK(x)                                                                                             \
    do {                                                                                                     \
        if (!(x))                                                                                            \
            return __LINE__;                                                                                 \
    } while (0)

static SaveFile file;
static View view;
static Flow flow;
static Game before;
static uint64_t clock_ms;
static Date date;
static bool no_date;

/* The store. */
static SaveResult result;
static int replaced;
static Origin saved_origin;
static Daily saved;
SaveResult save_replace(SaveFile *f, Origin origin, const Daily *made) {
    if (result != SAVE_WRITTEN)
        return result;
    replaced++;
    saved_origin = origin;
    saved = *made;
    f->current.origin = origin;
    f->current.level = made->puzzle.level;
    f->current.selected = made->selected;
    f->current.opened = made->opened;
    game_init(&f->current.game, made->puzzle.grid);
    return SAVE_WRITTEN;
}
SaveResult save_restart(SaveFile *f) {
    if (result == SAVE_WRITTEN)
        store_restart(&f->current, 1);
    return result;
}

/* The making. Every puzzle is an easy one under the level asked for, so that none takes long. */
static im_mutex gate;
static im_cond moved;
static int allowed, waiting, exhausted, fills, days, level_of[64];
static Daily asked_day;
static MakeStatus held(void) {
    im_mutex_lock(&gate);
    waiting++;
    im_cond_broadcast(&moved);
    while (!allowed)
        im_cond_wait(&moved, &gate);
    waiting--;
    if (allowed > 0)
        allowed--;
    MakeStatus status = exhausted ? MAKE_EXHAUSTED : MAKE_OK;
    if (exhausted > 0)
        exhausted--;
    im_cond_broadcast(&moved);
    im_mutex_unlock(&gate);
    return status;
}
static MakeStatus fill(Stock *stock, int level) {
    static Stock easy;
    im_mutex_lock(&gate);
    if (fills < 64)
        level_of[fills] = level;
    fills++;
    im_mutex_unlock(&gate);
    MakeStatus status = held();
    easy.next = stock->next;
    easy.count[EASY] = 0;
    if (status == MAKE_OK && (status = stock_idle(&easy, EASY)) == MAKE_OK) {
        Puzzle p = easy.slots[EASY][0];
        p.level = level;
        stock->slots[level][stock->count[level]++] = p;
    }
    stock->next = easy.next > stock->next ? easy.next : stock->next + 1;
    return status;
}
static MakeStatus day(Date selected, Date opened, uint32_t attempts, Daily *out) {
    (void)attempts;
    im_mutex_lock(&gate);
    days++;
    asked_day = (Daily){.selected = selected, .opened = opened};
    im_mutex_unlock(&gate);
    MakeStatus status = held();
    static Stock easy;
    stock_init(&easy, 77 + (uint32_t)ordinal(selected));
    if (status == MAKE_OK && (status = stock_idle(&easy, EASY)) == MAKE_OK)
        *out = (Daily){.selected = selected, .opened = opened, .puzzle = easy.slots[EASY][0]};
    return status;
}
static im_status no_thread(im_thread **thread, void (*work)(void *), void *context) {
    (void)thread;
    (void)work;
    (void)context;
    return IM_ERR_NO_RESOURCES;
}
static void allow(int n) {
    im_mutex_lock(&gate);
    allowed = n;
    im_cond_broadcast(&moved);
    im_mutex_unlock(&gate);
}
static bool until(bool (*done)(void)) {
    for (int i = 0; i < 5000; i++) {
        if (done())
            return true;
        im_thread_sleep_ms(1);
    }
    return false;
}
static bool is_held(void) {
    im_mutex_lock(&gate);
    bool yes = waiting && !allowed;
    im_mutex_unlock(&gate);
    return yes;
}
static bool is_filled(Maker *m) {
    im_mutex_lock(&m->lock);
    bool full = true;
    for (int i = 0; i < LEVELS; i++)
        full = full && m->stock.count[i] == 2;
    im_mutex_unlock(&m->lock);
    return full;
}
static bool is_full(void) { return is_filled(&flow.maker); }
static bool is_answered(void) {
    im_mutex_lock(&flow.maker.lock);
    bool yes = flow.maker.asked == flow.maker.answered;
    im_mutex_unlock(&flow.maker.lock);
    return yes;
}
static bool is_shown(void) { return flow_tick(&flow) && flow.step != FLOW_MAKING; }

static uint64_t now(void) { return clock_ms; }
static bool today(Date *d) {
    *d = date;
    return !no_date;
}
/* A new process in the middle of an easy puzzle that has not been touched. */
static bool fresh(void) {
    static Stock own;
    if (!own.count[EASY]) {
        stock_init(&own, 4242);
        if (stock_idle(&own, EASY) != MAKE_OK)
            return false;
    }
    result = SAVE_WRITTEN;
    replaced = 0;
    no_date = false;
    date = (Date){2026, 12, 17};
    clock_ms = 100000;
    file.ready = true;
    file.current.origin = GENERATED;
    file.current.level = HARD;
    if (game_init(&file.current.game, own.slots[EASY][0].grid) != SOLVE_UNIQUE)
        return false;
    question_close(&view);
    menu_close(&view);
    flow.step = FLOW_REST;
    view.lock = 0;
    view.notes = false;
    view.focus = view.pressed = NONE;
    flow_identity(&flow);
    layout(&view);
    return true;
}
static int empty_square(void) {
    int i = 0;
    while (file.current.game.board.grid[i])
        i++;
    return file.current.game.board.selected = i;
}
/* What a person does, up to the frame after it. */
static bool send(Command c) {
    bool ok = flow_command(&flow, c);
    layout(&view);
    return ok;
}
static uint32_t held_keys;
static bool key(int k) {
    Command c;
    window_event(&view, &(im_event){.kind = IM_KEY_DOWN, .key = k, .mods = held_keys}, &c);
    if (!c)
        window_event(&view, &(im_event){.kind = IM_KEY_UP, .key = k}, &c);
    return !c || send(c);
}
static bool same_game(void) {
    Game *g = view.game;
    uint64_t last = g->last;
    g->last = before.last;
    bool same = !memcmp(g, &before, sizeof before);
    g->last = last;
    return same;
}

enum { ENTRY, WRITTEN_NOTE, COLOURED, UNDONE, EXCLUDED, HINTED, BEGINNINGS };
static bool begin(int kind) {
    Game *g = view.game;
    int i = empty_square();
    if (kind == ENTRY || kind == UNDONE)
        game_edit(g, PLACE, g->answer[i], clock_ms);
    if (kind == UNDONE)
        game_edit(g, UNDO, 0, clock_ms);
    if (kind == WRITTEN_NOTE)
        game_edit(g, NOTE, 5, clock_ms);
    if (kind == COLOURED)
        game_edit(g, COLOUR, 0, clock_ms);
    if (kind == EXCLUDED)
        g->board.excluded[i] = 4;
    if (kind == HINTED)
        g->hint_used = 1;
    g->started = 1;
    g->last = clock_ms;
    return true;
}
static const Command routes[] = {PICK_LEVEL, PICK_DAY, PICK_DAY, NEW_GAME, NEW_GAME, PICK_OWN};

/* Each kind of progress alone, by each way to replace it, is asked for, and Cancel gives it all back. */
static int asks(void) {
    allow(0);
    for (int kind = 0; kind < BEGINNINGS; kind++)
        for (int way = 0; way < 6; way++) {
            CHECK(fresh() && begin(kind));
            view.lock = 3;
            view.notes = true;
            view.picked_level = EXPERT;
            view.picked_day = (Date){2026, 12, way == 1 ? 17 : 3};
            view.focus = way < 3 ? DIFFICULTY : way < 5 ? NEW_GAME : NONE;
            Command had = view.focus;
            clock_ms += 2500;
            CHECK(send(routes[way]) && question_shown(&view) && flow.step == FLOW_ASKED);
            CHECK(im_equal(view.question.title, "Start a new puzzle?"));
            CHECK(im_equal(view.question.text, "This replaces your current puzzle and its time."));
            CHECK(!view.game->started && view.game->elapsed == 2500);
            clock_ms += 60000; // the clock stands still behind the question
            CHECK(key('5') && key('P'));
            CHECK(flow_tick(&flow));
            game_tick(view.game, clock_ms);
            before = *view.game;
            before.started = 1;
            clock_ms += 700; // nor from the last frame to the answer
            CHECK(key(27) && !question_shown(&view) && flow.step == FLOW_REST && same_game());
            CHECK(view.lock == 3 && view.notes && !replaced && view.title == HARD && view.focus == had);
            clock_ms += 1000;
            game_tick(view.game, clock_ms);
            CHECK(view.game->elapsed == 3500);
        }
    return 0;
}
/* An untouched puzzle and a solved one go at once, to the level or day that was asked for. */
static int at_once(void) {
    allow(-1);
    CHECK(until(is_full));
    for (int solved = 0; solved < 2; solved++)
        for (int level = 0; level < LEVELS; level++) {
            CHECK(fresh());
            if (solved) {
                begin(ENTRY);
                view.game->board.solved = 1;
            }
            view.lock = 4;
            view.notes = true;
            message_check(&view);
            view.picked_level = level;
            CHECK(until(is_full) && send(PICK_LEVEL) && !question_shown(&view)); // no frame is waited for
            CHECK(replaced == 1 && saved_origin == GENERATED && saved.puzzle.level == level);
            CHECK(view.title == level && view.level == level && !view.day.day && !view.lock && !view.notes);
            CHECK(!view.game->started && !view.game->elapsed && im_equal(view.clock, "00:00"));
            CHECK(!message_shown(&view) && flow.maker.first == level);
        }
    // New puzzle asks for this level, or Easy after a puzzle that has none.
    for (int i = 0; i < 6; i++) {
        CHECK(fresh());
        file.current.origin = i % 3 == 0 ? GENERATED : i % 3 == 1 ? DAILY_PUZZLE : OWN_PUZZLE;
        CHECK(send(NEW_GAME) && until(is_shown));
        CHECK(replaced == 1 && saved.puzzle.level == (i % 3 ? EASY : HARD));
        Daily last = saved; // and never the same one twice
        CHECK(send(NEW_GAME) && until(is_shown));
        CHECK(replaced == 2 && memcmp(saved.puzzle.grid, last.puzzle.grid, 81));
        CHECK(saved.puzzle.level == last.puzzle.level);
    }
    CHECK(fresh() && send(PICK_OWN) && !replaced && !question_shown(&view) && view.feedback == PICK_OWN);
    return 0;
}
/* The day's puzzle and an older one, with the date read again when Start is pressed. */
static int by_day(void) {
    allow(-1);
    CHECK(until(is_full));
    CHECK(fresh() && begin(ENTRY));
    view.picked_day = (Date){2026, 12, 17};
    CHECK(send(PICK_DAY) && flow.step == FLOW_ASKED);
    date = (Date){2026, 12, 18}; // midnight goes by
    allow(0);
    CHECK(key(9) && key(13) && flow.step == FLOW_MAKING &&
          im_equal(view.question.text, "Making the puzzle of the day…"));
    CHECK(until(is_held));
    date = (Date){2026, 12, 19}; // and once more while it is made
    allow(-1);
    CHECK(until(is_shown) && replaced == 1 && saved_origin == DAILY_PUZZLE);
    CHECK(saved.selected.day == 17 && saved.opened.day == 18 && view.title == LEVELS && view.day.day == 17);
    // No date, and a day that is not there yet, leave the game. Try again looks once more.
    for (int i = 0; i < 2; i++) {
        CHECK(fresh() && begin(ENTRY));
        view.picked_day = (Date){2026, 12, 17};
        CHECK(send(PICK_DAY));
        before = *view.game;
        before.started = 1;
        no_date = !i;
        date = (Date){2026, 12, i ? 16 : 17};
        int made = days;
        CHECK(key(9) && key(13) && flow.step == FLOW_NO_DATE && days == made);
        CHECK(im_equal(view.question.warning, "Windows gave no date for this puzzle. Try again."));
        CHECK(key(13) && flow.step == FLOW_NO_DATE);
        if (i) {
            CHECK(key(27) && same_game() && !replaced);
            continue;
        }
        no_date = false;
        CHECK(key(13) && until(is_shown) && replaced == 1 && days == made + 1);
    }
    return 0;
}
static void drain(void) {
    im_mutex_lock(&flow.maker.lock);
    for (int i = 0; i < LEVELS; i++)
        flow.maker.stock.count[i] = 0;
    im_cond_broadcast(&flow.maker.wake);
    im_mutex_unlock(&flow.maker.lock);
}
/* No puzzle is ready, and none is made until it is allowed. One that was under way when the stock was emptied
   is thrown away too. */
static bool hold(void) {
    allow(0);
    if (!flow.maker.started)
        return true;
    drain();
    if (!until(is_held))
        return false;
    drain();
    return true;
}
/* An empty stock shows what is made, and a making that fails, is not wanted or comes late changes nothing. */
static int waits(void) {
    static const char *const texts[] = {"Making an Easy puzzle…", "Making a Medium puzzle…",
                                        "Making a Hard puzzle…", "Making an Expert puzzle…",
                                        "Making a Master puzzle…"};
    CHECK(hold());
    for (int level = 0; level < LEVELS; level++) {
        CHECK(fresh() && begin(ENTRY));
        view.picked_level = level;
        view.focus = NEW_GAME;
        CHECK(send(PICK_LEVEL) && key(9) && key(13) && flow.step == FLOW_MAKING);
        CHECK(im_equal(view.question.text, texts[level]) && view.question.moving && !view.question.yes);
        before = *view.game;
        CHECK(key('5') && key('P') && flow_tick(&flow) && flow.step == FLOW_MAKING && same_game());
        before.started = 1;
        CHECK(key(13) && !question_shown(&view) && same_game()); // Cancel has the focus
        CHECK(view.focus == NEW_GAME);
        allow(3); // it comes too late
        CHECK(until(is_held) && flow_tick(&flow) && same_game() && !replaced);
        CHECK(maker_answer(&flow.maker, &flow.made) == MAKE_EMPTY);
        drain();
    }
    // It is made, but not on the page yet: what a person does still belongs to the dialog that they see.
    for (int press = 0; press < 3; press++) {
        CHECK(hold() && fresh() && begin(ENTRY));
        view.picked_level = MEDIUM;
        CHECK(send(PICK_LEVEL) && key(9) && key(13) && flow.step == FLOW_MAKING);
        before = *view.game;
        before.started = 1;
        allow(3);
        CHECK(until(is_answered));
        im_event at = {.kind = IM_KEY_DOWN, .key = press ? 32 : '5'};
        Command c;
        flow_event(&flow, &at);
        window_event(&view, &at, &c);
        CHECK(!c && flow.step == FLOW_MAKING && !replaced);
        if (press) { // a frame comes while Cancel is down
            CHECK(flow_tick(&flow) && flow.step == FLOW_MAKING && !replaced);
            if (press == 2) // Tab takes the press back: it was no Cancel
                window_event(&view, &(im_event){.kind = IM_KEY_DOWN, .key = 9}, &c);
            at.kind = IM_KEY_UP;
            flow_event(&flow, &at);
            window_event(&view, &at, &c);
            CHECK(c == (press == 1 ? QUESTION_CLOSED : NONE) && (!c || send(c)));
        }
        if (press == 1)
            CHECK(flow.step == FLOW_REST && !replaced && same_game());
        else
            CHECK(flow_tick(&flow) && flow.step == FLOW_REST && replaced == 1);
        drain();
    }
    // Cancel, and then another level: only that one comes.
    CHECK(fresh());
    view.picked_level = MASTER;
    CHECK(send(PICK_LEVEL) && flow.step == FLOW_MAKING && key(27));
    view.picked_level = MEDIUM;
    CHECK(send(PICK_LEVEL) && flow.step == FLOW_MAKING);
    allow(-1);
    CHECK(until(is_shown) && replaced == 1 && saved.puzzle.level == MEDIUM);
    // Exhausted, and Try again.
    CHECK(until(is_full));
    CHECK(hold() && fresh() && begin(ENTRY));
    view.picked_level = EXPERT;
    CHECK(send(PICK_LEVEL) && key(9) && key(13) && flow.step == FLOW_MAKING);
    before = *view.game;
    im_mutex_lock(&gate);
    exhausted = -1;
    im_mutex_unlock(&gate);
    allow(-1);
    CHECK(until(is_shown) && flow.step == FLOW_UNMADE && same_game() && !replaced);
    CHECK(im_equal(view.question.warning, "This puzzle could not be made. Try again."));
    im_mutex_lock(&gate);
    exhausted = 0;
    im_mutex_unlock(&gate);
    CHECK(key(13) && until(is_shown) && !question_shown(&view) && replaced == 1);
    CHECK(saved.puzzle.level == EXPERT);
    return 0;
}
/* A save that fails keeps the game and the puzzle that was made for it. */
static int unsaved(void) {
    allow(-1);
    CHECK(until(is_full));
    static const SaveResult bad[] = {SAVE_RETRY, SAVE_INCOMPATIBLE, SAVE_BAD_STATE};
    for (int i = 0; i < 3; i++) {
        CHECK(fresh() && begin(ENTRY));
        view.picked_level = MASTER;
        CHECK(send(PICK_LEVEL));
        before = *view.game;
        result = bad[i];
        CHECK(key(9) && key(13) && flow.step == FLOW_UNSAVED && same_game());
        CHECK(im_equal(view.question.warning, "This could not be saved. Try again."));
        Daily made = flow.made;
        CHECK(key(13) && flow.step == FLOW_UNSAVED && same_game());
        if (i) {
            before.started = 1;
            CHECK(key(27) && same_game() && !replaced);
            continue;
        }
        result = SAVE_WRITTEN;
        CHECK(key(13) && !question_shown(&view) && replaced == 1);
        CHECK(!memcmp(&made, &saved, sizeof made));
        CHECK(until(is_full));
    }
    // The day's puzzle keeps the day it was made on, when it is saved after midnight or the clock is set
    // back.
    for (int i = 0; i < 2; i++) {
        CHECK(fresh() && begin(ENTRY));
        view.picked_day = (Date){2026, 12, 17};
        CHECK(send(PICK_DAY));
        result = SAVE_RETRY;
        CHECK(key(9) && key(13) && until(is_shown) && flow.step == FLOW_UNSAVED && !replaced);
        int made = days;
        date = (Date){2026, 12, i ? 16 : 18};
        result = SAVE_WRITTEN;
        CHECK(key(13) && flow.step == FLOW_REST && replaced == 1 && days == made);
        CHECK(saved.selected.day == 17 && saved.opened.day == 17 && view.day.day == 17);
    }
    // Starting again asks always, and says when it was not saved.
    CHECK(fresh() && begin(ENTRY) && send(START_AGAIN) && flow.step == FLOW_AGAIN);
    CHECK(im_equal(view.question.title, "Start this puzzle again?"));
    before = *view.game;
    result = SAVE_RETRY;
    CHECK(key(9) && key(13) && question_shown(&view) && view.question.warning && same_game());
    result = SAVE_WRITTEN;
    CHECK(key(13) && !question_shown(&view) && !view.game->used && !view.game->elapsed && !replaced);
    return 0;
}
static bool on_page(const char *name) {
    for (int i = 0; i < view.count; i++)
        if (view.nodes[i].name && im_equal(view.nodes[i].name, name))
            return true;
    return false;
}
/* What a message tells of the puzzle is hidden with the puzzle, and the same step is there afterwards. */
static int hides(void) {
    for (int step = 0; step < 4; step++) { // the three of a hint, and a wrong digit
        CHECK(fresh() && begin(ENTRY));
        if (step < 3) {
            HintStatus status = hint_start(view.game, &view.hint, CHAIN_BUDGET);
            for (int i = 0; i < step; i++)
                status = hint_next(view.game, &view.hint);
            message_hint(&view, status);
        } else {
            Game *g = view.game;
            int i = empty_square();
            game_edit(g, PLACE, g->answer[i] % 9 + 1, clock_ms);
            message_check(&view);
        }
        layout(&view);
        static char said[sizeof view.said], strong[sizeof view.strong];
        memcpy(said, view.said, sizeof said);
        memcpy(strong, view.strong, sizeof strong);
        Hint hint = view.hint;
        int height = view.height;
        CHECK(message_shown(&view) && on_page("msg") && on_page(said));
        CHECK(send(PAUSE) && !message_shown(&view) && !on_page("msg") && !on_page(said));
        CHECK(!on_page("Why?") && !on_page("Show digit") && !on_page("Place it") && !on_page("Close"));
        CHECK(send(RESUME) && message_shown(&view) && on_page("msg") && on_page(said));
        CHECK(!memcmp(said, view.said, sizeof said) && !memcmp(strong, view.strong, sizeof strong));
        CHECK(!memcmp(&hint, &view.hint, sizeof hint) && view.height == height);
    }
    // The button that had the focus has it again, by each way to go on.
    static const int ways[] = {'P', 27, 13, 32};
    static const Command had[] = {NONE, PAUSE, TOOL_HINT, NEW_GAME};
    for (int way = 0; way < 4; way++)
        for (int i = 0; i < 4; i++) {
            CHECK(fresh() && begin(ENTRY));
            view.focus = had[i];
            CHECK(send(PAUSE) && view.focus == RESUME && key(ways[way]));
            CHECK(!view.game->paused && view.focus == had[i]);
        }
    // Shift makes no difference to a key here either, and Ctrl does.
    for (int way = 0; way < 4; way++) {
        CHECK(fresh() && begin(ENTRY) && send(PAUSE));
        held_keys = IM_MOD_CTRL;
        bool still = key(ways[way]) && view.game->paused;
        held_keys = IM_MOD_SHIFT;
        still = still && key(ways[way]) && !view.game->paused;
        held_keys = 0;
        CHECK(still);
    }
    return 0;
}
/* The stock begins with the level played last, has two of each, and is filled again after one was taken. */
static int stocks(void) {
    static Flow other;
    other = (Flow){.view = &view, .file = &file, .now = now, .maker = {.fill = fill, .day = day}};
    allow(-1);
    CHECK(until(is_full) && fresh()); // the first one rests
    other.maker.start = no_thread;
    flow_idle(&other);
    CHECK(!other.maker.started);
    allow(0);
    other.maker.start = NULL;
    fills = 0;
    exhausted = 1; // the first try fails, and the next seed is tried
    flow_idle(&other);
    CHECK(other.maker.started && until(is_held));
    allow(-1);
    for (int i = 0; i < 5000 && fills < 11; i++)
        im_thread_sleep_ms(1);
    im_thread_sleep_ms(20);
    static const int order[] = {HARD, HARD, HARD, EXPERT, EXPERT, MASTER, MASTER, EASY, EASY, MEDIUM, MEDIUM};
    CHECK(fills == 11);
    for (int i = 0; i < 11; i++)
        CHECK(level_of[i] == order[i]);
    im_mutex_lock(&other.maker.lock);
    bool two = true;
    for (int i = 0; i < LEVELS; i++) {
        const Puzzle *p = other.maker.stock.slots[i];
        two = two && other.maker.stock.count[i] == 2 && memcmp(p[0].grid, p[1].grid, 81);
    }
    im_mutex_unlock(&other.maker.lock);
    CHECK(two);
    // Taking wakes it. What is waited for comes before the stock.
    allow(0);
    Daily got;
    CHECK(maker_take(&other.maker, EASY, &got) && until(is_held) && level_of[11] == EASY);
    CHECK(maker_take(&other.maker, MASTER, &got) && maker_take(&other.maker, MASTER, &got));
    maker_ask(&other.maker, (Daily){.selected = {2026, 12, 1}, .opened = {2026, 12, 17}});
    int before_day = days, before_fill = fills;
    allow(1);
    for (int i = 0; i < 5000 && days == before_day; i++)
        im_thread_sleep_ms(1);
    CHECK(days == before_day + 1 && fills == before_fill && asked_day.selected.day == 1);
    allow(-1);
    for (int i = 0; i < 5000 && maker_answer(&other.maker, &got) != MAKE_OK; i++)
        im_thread_sleep_ms(1);
    CHECK(maker_answer(&other.maker, &got) == MAKE_OK && got.selected.day == 1);
    // One that nobody waits for any more stays in the stock.
    const uint8_t *kept = other.maker.stock.count;
    for (int i = 0; i < 5000 && !is_filled(&other.maker); i++)
        im_thread_sleep_ms(1);
    allow(0);
    exhausted = 1; // what the stock tries for itself fails, so the next one is for the question
    CHECK(maker_take(&other.maker, HARD, &got) && until(is_held) && maker_take(&other.maker, HARD, &got));
    maker_ask(&other.maker, (Daily){.puzzle = {.level = HARD}});
    before_fill = fills;
    allow(1);
    for (int i = 0; i < 5000 && fills == before_fill; i++)
        im_thread_sleep_ms(1);
    CHECK(until(is_held));
    maker_forget(&other.maker);
    before_fill = fills;
    allow(1);
    for (int i = 0; i < 5000 && fills == before_fill; i++)
        im_thread_sleep_ms(1);
    im_mutex_lock(&other.maker.lock);
    int left = kept[HARD];
    im_mutex_unlock(&other.maker.lock);
    CHECK(left == 1 && maker_answer(&other.maker, &got) == MAKE_EMPTY);
    allow(-1);
    // A thread that cannot start says so, and Try again starts it.
    im_mutex_lock(&other.maker.lock);
    other.maker.stop = true;
    im_cond_broadcast(&other.maker.wake);
    while (!other.maker.stopped)
        im_cond_wait(&other.maker.wake, &other.maker.lock);
    im_mutex_unlock(&other.maker.lock);
    other = (Flow){.view = &view, .file = &file, .now = now};
    other.maker = (Maker){.fill = fill, .day = day, .start = no_thread};
    view.picked_level = EASY;
    CHECK(fresh() && flow_command(&other, PICK_LEVEL) && other.step == FLOW_UNMADE && !replaced);
    other.maker.start = NULL;
    CHECK(flow_command(&other, QUESTION_YES));
    for (int i = 0; i < 5000 && other.step == FLOW_MAKING; i++) {
        CHECK(flow_tick(&other));
        im_thread_sleep_ms(1);
    }
    CHECK(other.step == FLOW_REST && replaced == 1);
    return 0;
}
static int pauses(void) {
    static uint32_t frames[2][450 * 800];
    im_event away[] = {{.kind = IM_WINDOW_MINIMIZED_CHANGED, .minimized = true},
                       {.kind = IM_SESSION_LOCK_CHANGED, .session_locked = true}};
    im_event back[] = {{.kind = IM_WINDOW_MINIMIZED_CHANGED}, {.kind = IM_SESSION_LOCK_CHANGED}};
    for (int i = 0; i < 2; i++) {
        CHECK(fresh() && begin(ENTRY));
        view.lock = 2;
        view.pressed = DIGIT_9;
        flow_event(&flow, &back[i]);
        CHECK(!view.game->paused);
        clock_ms += 3000;
        flow_event(&flow, &away[i]);
        CHECK(view.game->paused && !view.pressed && view.game->elapsed == 3000);
        clock_ms += 600000;
        flow_event(&flow, &back[i]);
        CHECK(flow_tick(&flow) && view.game->paused); // coming back does not go on
        game_tick(view.game, clock_ms);
        CHECK(view.game->elapsed == 3000);
        layout(&view);
        before = *view.game;
        // Nothing but Resume is there.
        CHECK(view.focus == RESUME && key('5') && key('H') && key('N') && key(0x27) && key(0x12));
        CHECK(view.focus == RESUME && key(9));
        CHECK(view.focus == RESUME && view.lock == 2 && !view.notes && same_game() && !menu_shown(&view));
        before.paused = 0;
        CHECK(i ? key(27) : key(13));
        CHECK(!view.game->paused && same_game() && view.lock == 2 && !view.focus);
        clock_ms += 1000;
        game_tick(view.game, clock_ms);
        CHECK(view.game->elapsed == 4000);
        // Not before the clock has started, after the end, or behind a question.
        CHECK(fresh());
        flow_event(&flow, &away[i]);
        CHECK(!view.game->paused && begin(ENTRY));
        view.game->board.solved = 1;
        CHECK(menu_open(&view, MORE, false, false));
        view.focus = MORE;
        flow_event(&flow, &away[i]);
        CHECK(!view.game->paused && menu_shown(&view) && view.focus == MORE);
        menu_close(&view);
        CHECK(send(PAUSE) && !view.game->paused);
        CHECK(fresh() && begin(ENTRY) && send(PICK_OWN));
        flow_event(&flow, &away[i]);
        CHECK(!view.game->paused && key(27) && view.game->started);
    }
    // Resume by mouse, touch and pen, while every other control and the grid take nothing.
    for (int device = 0; device < 3; device++) {
        CHECK(fresh() && begin(ENTRY) && send(PAUSE));
        int pressed = 0;
        for (int i = 0; i < view.count + view.key_count + 81; i++) {
            const Element *e = i < view.count + view.key_count ? element(&view, i) : NULL;
            if (e && !e->button)
                continue;
            if (e && e->button == RESUME) // the last of them
                continue;
            im_rect r = e ? e->box : grid_cell(view.grid, i - view.count - view.key_count);
            Command c, up;
            im_event at = {.kind = device ? IM_TOUCH_DOWN : IM_POINTER_DOWN,
                           .pointer_kind = device == 1 ? IM_POINTER_KIND_TOUCH
                                           : device    ? IM_POINTER_KIND_PEN
                                                       : IM_POINTER_KIND_MOUSE,
                           .mouse_button = device ? 0 : IM_MOUSE_BUTTON_PRIMARY,
                           .x = (r.left + r.right) / (2 * IM_ONE),
                           .y = (r.top + r.bottom) / (2 * IM_ONE)};
            im_rect own = {0};
            for (int k = 0; k < view.count; k++)
                if (view.nodes[k].button == RESUME)
                    own = view.nodes[k].box;
            bool resume = at.x * IM_ONE >= own.left && at.x * IM_ONE < own.right &&
                          at.y * IM_ONE >= own.top && at.y * IM_ONE < own.bottom;
            window_event(&view, &at, &c);
            at.kind = device ? IM_TOUCH_UP : IM_POINTER_UP;
            window_event(&view, &at, &up);
            CHECK(!c && up == (resume ? RESUME : NONE) && view.focus == RESUME);
            pressed += resume;
        }
        CHECK(pressed == 1);                                // the square that lies under it
        CHECK(key(device ? 13 : 32) && !view.game->paused); // and the keyboard still has it
    }
    // The computer slept: the time of the sleep does not count.
    CHECK(fresh() && begin(ENTRY));
    clock_ms += 5000;
    CHECK(flow_tick(&flow) && !view.game->paused);
    game_tick(view.game, clock_ms);
    clock_ms += 3600000;
    CHECK(flow_tick(&flow) && view.game->paused && view.game->elapsed == 5000);
    CHECK(key('P') && !view.game->paused && view.game->elapsed == 5000);
    view.hide_timer = true; // and it is looked at often enough without a clock on the page
    CHECK(next_frame(&view) && next_frame(&view) < 10000);
    view.hide_timer = false;
    // A menu that is open goes, since nothing under a pause can be chosen.
    CHECK(menu_open(&view, MORE, false, false));
    flow_event(&flow, &away[0]);
    CHECK(view.game->paused && !menu_shown(&view));
    // Two puzzles under a pause are the same pixels.
    im_appearance system;
    Style style;
    im_appearance_defaults(&system);
    for (int theme = USE_LIGHT; theme <= USE_DARK; theme++) {
        appearance(&style, &system, theme);
        for (int i = 0; i < 2; i++) {
            CHECK(fresh() && begin(i ? COLOURED : WRITTEN_NOTE));
            for (int k = 0; k < 81 && i; k++)
                view.game->board.grid[k] = view.game->board.grid[k] ? view.game->board.grid[k] % 9 + 1 : 0;
            CHECK(send(PAUSE));
            view.game->board.selected = i ? 80 : 0;
            view.keyboard = view.grid_keyboard = true;
            im_surface s = {.pixels = frames[i], .stride = 450, .width = 450, .height = 800, .scale = IM_ONE};
            CHECK(render(&view, &s, &style, true, false));
        }
        CHECK(!memcmp(frames[0] + 76 * 450, frames[1] + 76 * 450, 418 * 450 * sizeof(uint32_t)));
    }
    return 0;
}

int im_main(void) {
    static int (*const parts[])(void) = {asks, at_once, by_day, waits, unsaved, stocks, pauses, hides};
    if (!view_init(&view, &file.current.game))
        return 1;
    flow = (Flow){.view = &view, .file = &file, .now = now, .maker = {.fill = fill, .day = day}};
    view.menus.today = today;
    view.text_scale = 100;
    view.client_width = 450 * IM_ONE;
    view.client_height = 656 * IM_ONE;
    view.scale = IM_ONE;
    if (!fresh())
        return 1;
    allow(-1);
    flow_idle(&flow);
    for (unsigned i = 0; i < sizeof parts / sizeof parts[0]; i++) {
        int line = parts[i]();
        if (line) {
            im_text t = {0};
            im_add(&t, "tests/flow_tests.c:");
            im_add_number(&t, line, 1);
            im_add(&t, "\n");
            im_print(t.data);
            return 1;
        }
    }
    return 0;
}
