/* The start, what is told of the file, and the closing. */
#include "flow_fixture.h"

static bool said(const char *words) { return im_equal(view.said, words) && message_shown(&view); }
static bool asked(FlowStep step, const char *text) {
    return question_shown(&view) && flow.step == step && im_equal(view.question.ask.text, text);
}
static bool tick(uint64_t ms) {
    clock_ms += ms;
    bool ok = flow_tick(&flow);
    layout(&view);
    return ok;
}
static const char late[] = "Your last changes are not saved yet. Sudoku keeps trying.";
static const char newest[] = "A newer Sudoku has changed the saved puzzle. Your changes here are not saved.";
static const char copied[] = "Your saved puzzle was damaged and could not be opened. A copy was kept.";
static const char mended[] = "The saved file was damaged. A copy was kept, and your puzzle is saved again.";
static const char making[] = "Opening your puzzle…";
static const char unread[] = "Your puzzle could not be read. Another program may be using it.";
static const char future[] =
    "This puzzle was saved by a newer Sudoku. It is kept as it is. Update Sudoku to open it.";
static const char leaving[] = "Your last changes could not be saved.";

/* A reader that a test holds, and one that finds the file damaged. */
static im_mutex door;
static im_cond opens;
static bool may_read, may_move;
static int reads, moved_files, threads;
static uint32_t lingers;              // the reading ends this long after it was let
static const Preferences *first_part; // what the file tells before it is read to the end
static SaveResult slow(SaveFile *f, uint32_t seed) {
    (void)seed;
    im_mutex_lock(&door);
    if (first_part)
        f->early(f->context, first_part);
    reads++;
    im_cond_broadcast(&opens);
    while (!may_read)
        im_cond_wait(&opens, &door);
    im_mutex_unlock(&door);
    if (read_result == SAVE_QUARANTINED) {
        if (!f->moves(f->context))
            return SAVE_BAD_STATE;
        im_mutex_lock(&door);
        moved_files++;
        im_cond_broadcast(&opens);
        while (!may_move)
            im_cond_wait(&opens, &door);
        im_mutex_unlock(&door);
        f->notices++;
    }
    im_thread_sleep_ms(lingers);
    return save_startup(f, seed);
}
static void let(bool *what) {
    im_mutex_lock(&door);
    *what = true;
    im_cond_broadcast(&opens);
    im_mutex_unlock(&door);
}
static bool until_moving(void) {
    im_mutex_lock(&door);
    while (!moved_files)
        im_cond_wait(&opens, &door);
    im_mutex_unlock(&door);
    return true;
}
static im_status refused(im_thread **thread, void (*work)(void *), void *context) {
    (void)thread;
    (void)work;
    (void)context;
    threads++;
    return IM_ERR_NO_RESOURCES;
}
/* A process at its start: the file is known to nobody yet. */
static bool started(SaveResult will) {
    if (!fresh())
        return false;
    file.ready = false;
    read_result = will;
    may_read = may_move = false;
    reads = moved_files = tries = 0;
    first_part = NULL;
    flow.opening = (Opening){.read = slow};
    return true;
}
static bool ended(void) {
    SaveResult r;
    return opening_done(&flow.opening, 5000, &r);
}
static int quick(void) {
    CHECK(started(SAVE_RESTORED));
    may_read = true;
    lingers = 100;
    file.current.prefs.timer = 0;
    file.current.prefs.same = 1;
    int64_t from = im_clock_monotonic_ns();
    CHECK(flow_open(&flow, 20000) && !question_shown(&view) && flow.step == FLOW_REST);
    CHECK(im_clock_monotonic_ns() - from < 15000000000); // the end of the reading ends the wait
    lingers = 0;
    CHECK(view.hide_timer && view.same);
    CHECK(view.game == &file.current.game && view.title == HARD && !message_shown(&view) && !tries);
    CHECK(!view.game->started);
    // A new player's puzzle is written at once.
    CHECK(started(SAVE_NEW));
    may_read = file.dirty = true;
    CHECK(flow_open(&flow, 5000) && tries == 1 && !file.dirty && !message_shown(&view));
    CHECK(!view.hide_timer && !view.same);
    // Windows gives no thread.
    CHECK(started(SAVE_RESTORED));
    may_read = true;
    flow.opening.start = refused;
    CHECK(flow_open(&flow, 0) && threads == 1 && flow.step == FLOW_REST && !question_shown(&view));
    return 0;
}
static int slowly(void) {
    CHECK(started(SAVE_RESTORED));
    CHECK(flow_open(&flow, 0) && asked(FLOW_OPENING, making) && flow_unopened(&flow));
    CHECK(view.question.dialog.focus == IM_DIALOG_CLOSE && !view.question.ask.yes);
    CHECK(view.game == &flow.empty && question_frame(&view));
    layout(&view);
    CHECK(im_equal(level_names[view.title], "Sudoku"));
    // No puzzle is known, so the page behind tells of none, and no button of it can be used.
    CHECK(!view.place[0] && !view.left[0] && view.hide_counts && view.hide_timer);
    CHECK(!key_enabled(&view, DIGIT_1) && !key_enabled(&view, TOOL_HINT) && !key_enabled(&view, PAUSE));
    Element parts[QUESTION_NODES]; // the last one is the part of the bar that moves
    CHECK(question_place(&view));
    int count = question_elements(&view, parts), whole = count, at = count;
    while (count--)
        if (parts[count].fill == CYAN)
            at = count;
        else if (parts[count].name && im_equal(parts[count].name, "bar"))
            whole = count;
    im_fixed third = (parts[whole].box.right - parts[whole].box.left) / 3;
    CHECK(third > 0 && parts[at].box.left == parts[whole].box.left &&
          parts[at].box.right - parts[at].box.left == third);
    Game nothing = flow.empty;
    for (int k = '1'; k <= '9'; k++)
        CHECK(key(k));
    CHECK(key('H') && key('C') && key('P') && tick(20000) && !memcmp(&nothing, &flow.empty, sizeof nothing));
    flow_event(&flow, &(im_event){.kind = IM_SESSION_END_QUERY});
    flow_event(&flow, &(im_event){.kind = IM_WINDOW_MINIMIZED_CHANGED, .minimized = true});
    flow_idle(&flow);
    CHECK(!tries && asked(FLOW_OPENING, making) && !flow_delay(&flow));
    CHECK(!flow.maker.started); // the level played last is not known yet
    let(&may_read);
    CHECK(ended() && tick(16) && !question_shown(&view) && flow.step == FLOW_REST);
    CHECK(view.game == &file.current.game && view.title == HARD && !flow_unopened(&flow));
    CHECK(view.place[0] && view.left[0]);
    CHECK(!view.vacant && key_enabled(&view, view.game->paused ? RESUME : TOOL_NOTES));
    return 0;
}
/* The theme and the place are known before the puzzle is. */
static int early(void) {
    Preferences told = {.theme = 2, .x = 40, .width = 700, .height = 800}, seen = {.theme = 1, .x = 5};
    CHECK(started(SAVE_RESTORED) && !opening_early(&flow.opening, &seen) && seen.theme == 1 && seen.x == 5);
    first_part = &told;
    CHECK(flow_open(&flow, 0));
    im_mutex_lock(&door);
    while (!reads)
        im_cond_wait(&opens, &door);
    im_mutex_unlock(&door);
    CHECK(opening_early(&flow.opening, &seen) && !memcmp(&seen, &told, sizeof seen) && flow_unopened(&flow));
    let(&may_read);
    CHECK(ended());
    return 0;
}
/* A solved puzzle comes back with its result, and its time is the one it had. */
static int solved_before(void) {
    CHECK(started(SAVE_RESTORED));
    file.current.game.board.solved = 1;
    file.current.game.elapsed = 185000;
    may_read = true;
    CHECK(flow_open(&flow, 5000) && view.result && im_equal(view.strong, "Solved in 03:05."));
    CHECK(tick(5000) && file.current.game.elapsed == 185000 && message_has(&view, SAY_STATISTICS));
    return 0;
}
static int stopped(void) {
    // Escape and the button, the title bar's Close, and each before and after the reading has ended.
    for (int way = 0; way < 4; way++) {
        CHECK(started(SAVE_RESTORED) && flow_open(&flow, 0));
        if (way > 1) {
            let(&may_read);
            CHECK(ended());
        }
        if (way % 2)
            CHECK(flow_close(&flow));
        else
            CHECK(key(27));
        CHECK(flow.over && flow_unopened(&flow) && !tries);
        CHECK(flow_close(&flow) && !tries);
        let(&may_read);
        CHECK(ended());
    }
    // A damaged file that nobody has moved stays, and one that is being moved has its news.
    CHECK(started(SAVE_QUARANTINED) && flow_open(&flow, 0) && flow_close(&flow) && flow.over);
    let(&may_read);
    CHECK(ended() && !moved_files && !file.notices);
    for (int way = 0; way < 2; way++) {
        CHECK(started(SAVE_QUARANTINED) && flow_open(&flow, 0));
        let(&may_read);
        CHECK(until_moving());
        CHECK(way ? !flow_close(&flow) : key(27));
        CHECK(!flow.over && asked(FLOW_OPENING, making));
        let(&may_move);
        CHECK(ended() && tick(16) && tick(16) && said(copied) && !file.notices);
    }
    return 0;
}
static int unreadable(void) {
    CHECK(started(SAVE_RETRY));
    may_read = true;
    CHECK(flow_open(&flow, 5000) && asked(FLOW_UNREAD, unread) && flow_unopened(&flow));
    CHECK(view.question.dialog.focus == IM_DIALOG_PRIMARY && im_equal(view.question.ask.yes, "Try again"));
    for (int n = 2; n < 5; n++) { // as often as one likes, and one reading at a time
        CHECK(key(13) && ended() && reads == n && tick(16) && asked(FLOW_UNREAD, unread));
    }
    read_result = SAVE_RESTORED;
    CHECK(key(13) && ended() && tick(16) && flow.step == FLOW_REST && view.game == &file.current.game);
    CHECK(started(SAVE_RETRY));
    may_read = true;
    CHECK(flow_open(&flow, 5000) && key(27) && flow.over && !tries);
    // A newer file is not ours to change.
    CHECK(started(SAVE_INCOMPATIBLE));
    may_read = true;
    CHECK(flow_open(&flow, 5000) && asked(FLOW_NEWER, future) && !view.question.ask.yes);
    CHECK(tick(60000) && !tries && !flow_delay(&flow) && flow_close(&flow) && flow.over && !tries);
    return 0;
}

static int pending_save(void) {
    CHECK(fresh() && tick(0) && !message_shown(&view) && !flow_delay(&flow));
    // Told at once, tried every five seconds, and gone with the save.
    result = SAVE_RETRY;
    file.error = IM_FAILED;
    save_again(&file);
    tries = 0;
    CHECK(tick(0) && said(late) && message_has(&view, SAY_CLOSE) && !tries && flow_delay(&flow) == 5000);
    CHECK(tick(4999) && !tries && tick(1) && tries == 1 && said(late) && tick(1) && tries == 1);
    result = SAVE_WRITTEN;
    CHECK(tick(5000) && tries == 2 && !message_shown(&view) && !flow_delay(&flow) && !file.dirty);
    // Closed, it stays away until a save has succeeded.
    result = SAVE_RETRY;
    save_again(&file);
    CHECK(tick(0) && said(late));
    // A move takes the message away for the moment of the move. Only Close does it for good.
    message_clear(&view);
    flow_news(&flow);
    CHECK(said(late));
    CHECK(send(SAY_CLOSE) && !message_shown(&view));
    CHECK(tick(5000) && tick(5000) && !message_shown(&view));
    message_say(&view, "No next step was found.");
    CHECK(tick(0) && send(SAY_CLOSE) && tick(0) && !message_shown(&view));
    result = SAVE_WRITTEN;
    CHECK(tick(5000) && !file.dirty);
    result = SAVE_RETRY;
    save_again(&file);
    CHECK(tick(0) && said(late));
    // A message of play takes its place and is not replaced.
    message_say(&view, "This number was there from the start.");
    CHECK(tick(5000) && said("This number was there from the start."));
    message_clear(&view);
    CHECK(tick(0) && said(late));
    result = SAVE_WRITTEN;
    CHECK(tick(5000) && !message_shown(&view));
    // Another program holds the lock for a moment: nobody is told before two seconds.
    result = SAVE_RETRY;
    file.error = IM_BUSY;
    save_again(&file);
    tries = 0;
    CHECK(tick(0) && !message_shown(&view) && flow_delay(&flow) == 250);
    for (int n = 1; n < 8; n++)
        CHECK(tick(250) && tries == n && !message_shown(&view));
    CHECK(tick(250) && said(late));
    result = SAVE_WRITTEN;
    CHECK(tick(250) && !message_shown(&view));
    // A question is not covered, and the words come after it.
    CHECK(send(PICK_HELP));
    result = SAVE_RETRY;
    file.error = IM_FAILED;
    save_again(&file);
    CHECK(tick(0) && !message_shown(&view) && key(27) && tick(0) && said(late));
    return 0;
}
static int damaged_in_play(void) {
    CHECK(fresh());
    file.notices = 2;
    CHECK(tick(0) && said(mended) && file.notices == 1 && tick(9000) && said(mended));
    message_clear(&view);
    CHECK(tick(0) && said(mended) && !file.notices);
    message_clear(&view);
    CHECK(tick(0) && !message_shown(&view));
    // A copy that was kept is no save.
    CHECK(fresh());
    result = SAVE_RETRY;
    file.error = IM_FAILED;
    file.notices = 1;
    save_again(&file);
    CHECK(tick(0) && said(late) && file.notices == 1);
    CHECK(send(SAY_CLOSE));
    CHECK(tick(0) && !message_shown(&view) && file.notices == 1);
    result = SAVE_WRITTEN;
    CHECK(tick(5000) && said(mended) && !file.notices);
    // A file that was damaged at the start has its own words, once, also while nothing can be saved.
    CHECK(started(SAVE_QUARANTINED));
    may_read = may_move = file.dirty = true;
    result = SAVE_RETRY;
    CHECK(flow_open(&flow, 5000) && tick(0) && said(late) && file.notices == 1);
    CHECK(send(SAY_CLOSE));
    CHECK(tick(0) && said(copied) && !file.notices);
    message_clear(&view);
    result = SAVE_WRITTEN;
    CHECK(tick(5000) && !file.dirty && !message_shown(&view));
    file.notices = 1;
    CHECK(tick(0) && said(mended));
    // "Saved again" goes when a later save fails.
    result = SAVE_RETRY;
    save_again(&file);
    CHECK(tick(0) && said(late));
    return 0;
}
static int newer_in_play(void) {
    CHECK(fresh() && begin(ENTRY));
    result = SAVE_INCOMPATIBLE;
    save_again(&file);
    tries = 0;
    CHECK(tick(0) && said(newest) && file.sealed && !flow_delay(&flow));
    result = SAVE_WRITTEN; // the newer file is gone, and still nothing is written
    CHECK(tick(60000) && send(PAUSE) && send(PAUSE) && !tries && file.dirty);
    CHECK(send(PICK_SETTINGS));
    view.setting = SET_TIMER;
    view.setting_to = 0;
    CHECK(send(SETTING) && !tries && !file.current.prefs.timer && key(27));
    CHECK(!flow_close(&flow) && asked(FLOW_LEAVING, leaving) && !tries);
    // It comes while other words stand: what they say is true no longer. That they were closed does not
    // count.
    for (int shut = 0; shut < 2; shut++) {
        CHECK(fresh() && begin(ENTRY));
        result = SAVE_RETRY;
        file.error = IM_FAILED;
        save_again(&file);
        CHECK(tick(0) && said(late) && (!shut || send(SAY_CLOSE)));
        result = SAVE_INCOMPATIBLE;
        CHECK(tick(5000) && file.sealed && said(newest));
        CHECK(send(SAY_CLOSE) && tick(5000) && !message_shown(&view));
    }
    return 0;
}
static int under_a_result(void) {
    CHECK(fresh());
    Game *g = view.game;
    memcpy(g->board.grid, g->answer, sizeof g->answer);
    g->board.solved = 1;
    g->elapsed = 185000;
    file.current.stats[HARD] = (Statistics){1, 1, 185000, 185000};
    flow_identity(&flow);
    message_result(&view);
    CHECK(said("That is your best Hard time."));
    result = SAVE_RETRY;
    file.error = IM_FAILED;
    save_again(&file);
    CHECK(tick(0) && said(late) && view.result && im_equal(view.strong, "Solved in 03:05."));
    CHECK(message_has(&view, SAY_NEW) && message_has(&view, SAY_STATISTICS) &&
          !message_has(&view, SAY_CLOSE));
    result = SAVE_WRITTEN;
    CHECK(tick(5000) && said("That is your best Hard time.") && view.result);
    file.notices = 1;
    CHECK(tick(0) && said(mended) && im_equal(view.strong, "Solved in 03:05."));
    CHECK(tick(5000) && said(mended));
    return 0;
}
static int closing(void) {
    CHECK(fresh() && begin(ENTRY));
    tries = 0;
    clock_ms += 1234;
    CHECK(flow_close(&flow) && tries == 1 && kept.game.elapsed == 1234 && !question_shown(&view));
    static const SaveResult failures[] = {SAVE_RETRY, SAVE_BAD_STATE, SAVE_INCOMPATIBLE};
    for (int n = 0; n < 3; n++)
        for (int from = 0; from < 4; from++) { // the page, a menu, a dialog, and a puzzle that is being made
            CHECK(fresh() && begin(ENTRY));
            result = failures[n];
            file.error = IM_FAILED;
            if (from == 1)
                CHECK(menu_open(&view, MORE, false, false));
            if (from == 2)
                CHECK(send(PICK_HELP));
            if (from == 3) {
                CHECK(hold());
                view.picked_level = EXPERT;
                CHECK(send(PICK_LEVEL) && key(9) && key(13) && flow.step == FLOW_MAKING);
            }
            CHECK(!flow_close(&flow) && !flow.over && asked(FLOW_LEAVING, leaving) && !menu_shown(&view));
            CHECK(flow.maker.asked == flow.maker.answered); // nothing is made for a page that may close
            CHECK(im_equal(view.question.ask.title, "Close without saving?"));
            CHECK(view.question.dialog.focus == IM_DIALOG_CLOSE && im_equal(view.question.ask.yes, "Close"));
            uint64_t stood = view.game->elapsed;
            CHECK(tick(3000) && view.game->elapsed == stood);
            // The disk has room again before the answer, and nothing is saved behind the question.
            tries = 0;
            result = SAVE_WRITTEN;
            CHECK(tick(60000) && !flow_delay(&flow));
            flow_event(&flow, &(im_event){.kind = IM_WINDOW_MINIMIZED_CHANGED, .minimized = true});
            CHECK(!tries && file.dirty && asked(FLOW_LEAVING, leaving));
            result = failures[n];
            file.error = IM_FAILED;
            allow(-1);
            CHECK(!flow_close(&flow) && asked(FLOW_LEAVING, leaving)); // Close of the title bar once more
            CHECK(key(27) && !flow.over && flow.step == FLOW_REST && !question_shown(&view));
            CHECK(view.game->started && view.game == &file.current.game && view.title == HARD);
            CHECK(!flow_close(&flow));
            // Close says no more saves, also when they would work again.
            CHECK(key(9) && key(13) && flow.over && file.sealed);
            result = SAVE_WRITTEN;
            tries = 0;
            CHECK(flow_close(&flow) && tick(60000) && !tries && file.dirty);
            flow_event(&flow, &(im_event){.kind = IM_SESSION_END_QUERY});
            flow_event(&flow, &(im_event){.kind = IM_WINDOW_MINIMIZED_CHANGED, .minimized = true});
            CHECK(!tries);
        }
    CHECK(fresh() && begin(ENTRY));
    result = SAVE_RETRY;
    CHECK(!flow_close(&flow) && key(27));
    result = SAVE_WRITTEN;
    CHECK(flow_close(&flow) && !question_shown(&view));
    return 0;
}
/* Whatever hides the window writes the time, to the millisecond. */
static int times(void) {
    static const im_event events[] = {{.kind = IM_WINDOW_MINIMIZED_CHANGED, .minimized = true},
                                      {.kind = IM_SESSION_LOCK_CHANGED, .session_locked = true},
                                      {.kind = IM_SESSION_END_QUERY}};
    for (int n = 0; n < 4; n++) {
        CHECK(fresh() && begin(ENTRY));
        kept = (Save){0};
        clock_ms += 4321;
        if (n < 3)
            flow_event(&flow, &events[n]);
        else
            CHECK(send(PAUSE));
        CHECK(kept.game.elapsed == 4321 && !memcmp(&kept.game.board, &view.game->board, sizeof(Position)));
    }
    return 0;
}

int im_main(void) {
    static int (*const parts[])(void) = {quick,         slowly,         early,        solved_before,
                                         stopped,       unreadable,     pending_save, damaged_in_play,
                                         newer_in_play, under_a_result, closing,      times};
    if (!view_init(&view, &file.current.game))
        return 1;
    flow = (Flow){.view = &view, .file = &file, .now = now, .maker = {.fill = fill, .day = day}};
    view.menus.today = today;
    view.text_scale = 100;
    view.client_width = 450 * IM_ONE;
    view.client_height = 656 * IM_ONE;
    view.scale = IM_ONE;
    allow(-1);
    for (unsigned i = 0; i < sizeof parts / sizeof parts[0]; i++) {
        int line = parts[i]();
        if (line) {
            im_text t = {0};
            im_add(&t, "tests/keeping_tests.c:");
            im_add_number(&t, line, 1);
            im_add(&t, "\n");
            im_print(t.data);
            return 1;
        }
    }
    return 0;
}
