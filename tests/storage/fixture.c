#include "store_file.h"
#include "settings.h"
#include "flow.h"
#include "../capture_output.h"
#include <impossible/thread.h>
#include <impossible/file_test.h>
#include <impossible/text.h>

static SaveFile file;
static im_file_tx_stage observed;
/* How often a puzzle was made to read, save or credit one. */
static int makings;
MakeStatus counted_make(uint32_t seed, int level, Work work, Puzzle *out) {
    makings++;
    return make(seed, level, work, out);
}
MakeStatus counted_daily_make(Date selected, Date today, uint32_t attempts, Daily *out) {
    makings++;
    return daily_make(selected, today, attempts, out);
}

/* The window, with a puzzle of one's own half typed and Settings open over it. */
static View view;
static SaveResult asked;
SaveResult seen_again(SaveFile *f) { return asked = save_again(f); }
static uint64_t a_time(void) { return 1000; }
static Flow flow = {.view = &view, .file = &file, .now = a_time};
static bool typing(void) {
    if (!view_init(&view, &file.current.game))
        return false;
    settings_apply(&view, &file.current);
    if (!flow_command(&flow, PICK_OWN))
        return false;
    if (flow.step == FLOW_ASKED && !flow_command(&flow, QUESTION_YES)) // whether the game in the file may go
        return false;
    if (!view.entering || question_shown(&view))
        return false;
    view.target = 40;
    return flow_command(&flow, CELL) && flow_command(&flow, DIGIT_1 + 4) && own_typed(&flow.own) &&
           flow_command(&flow, PICK_SETTINGS) && flow.step == FLOW_SETTINGS;
}
/* One setting is turned and saved, `during` an entry by the window itself. */
static SaveResult turned(int which, unsigned value, bool during) {
    if (!during) {
        setting_put(&file.current, which, value);
        return save_publish(&file);
    }
    asked = SAVE_BAD_STATE;
    view.setting = which;
    view.setting_to = value;
    return flow_command(&flow, SETTING) && view.entering && own_typed(&flow.own) == 1 ? asked
                                                                                      : SAVE_BAD_STATE;
}

static void report(SaveResult result) {
    im_file_test_stats stats = im_file_test_get_stats();
    bool first = save_take_notice(&file);
    uint64_t values[] = {result,
                         file.error,
                         file.ready,
                         file.dirty,
                         first,
                         save_take_notice(&file),
                         file.current.seed,
                         file.current.game.hint_used,
                         file.current.game.cursor,
                         file.current.prefs.x,
                         stats.write_calls,
                         stats.flush_calls,
                         stats.replace_calls,
                         stats.read_alloc_calls,
                         stats.collision_retries,
                         stats.abandoned_cleaned,
                         stats.disk_full_partial_bytes,
                         observed};
    im_text t = {0};
    for (unsigned i = 0; i < sizeof values / sizeof values[0]; i++) {
        if (i)
            im_add(&t, " ");
        im_add_number(&t, values[i], 1);
    }
    im_add(&t, "\n");
    if (!t.failed)
        im_print(t.data);
    im_text_free(&t);
}

/* The parent terminates this job while the SDK is still inside the callback. */
static void interrupt_at(im_file_tx_stage stage, const char *target, const char *part, void *context) {
    (void)target;
    (void)part;
    if (stage == *(im_file_tx_stage *)context) {
        observed = stage;
        report(SAVE_RETRY);
        im_thread_sleep_ms(30000);
    }
}

static bool resume(void) {
    char *data = NULL;
    size_t length;
    bool ok = im_read_input(16, &data, &length) == IM_OK;
    im_free(data);
    return ok;
}

/* What a process that is ended in play leaves, and what the next one makes of it. */
enum { KEPT_ENTRY = 1, KEPT_NOTE, KEPT_COLOUR, KEPT_SHOWN, KEPT_APPLIED, KEPT_DAILY, KEPT_OWN, KEPT_REDO };
static const Date today = {2026, 12, 17};

static bool to_file(const char *name) {
    static Save copy;
    copy = file.current;
    copy.game.started = copy.game.paused = 0;
    copy.game.last = 0;
    for (unsigned i = copy.game.used; i < HISTORY; i++) // no part of the game
        copy.game.history[i] = (Position){0};
    return im_write(name, &copy, sizeof copy, true, "kept") == IM_OK;
}
static bool as_in(const char *name) {
    char *data = NULL;
    size_t length = 0;
    bool same = im_read(name, sizeof(Save), &data, &length) == IM_OK && length == sizeof(Save) &&
                !memcmp(data, &file.current, sizeof(Save));
    im_free(data);
    return same;
}
static int first_empty(void) {
    int i = 0;
    while (file.current.game.board.grid[i])
        i++;
    return i;
}
static bool put(Action action, unsigned value, uint64_t now) {
    Move m = save_edit(&file, action, value, now, today);
    return (m == CHANGED || m == FINISHED || m == WRONG) && !file.dirty;
}
static bool finish(uint64_t now) {
    Game *g = &file.current.game;
    for (int i = 0; i < 81; i++)
        if (!g->board.grid[i]) {
            g->board.selected = i;
            if (!put(PLACE, g->answer[i], now))
                return false;
        }
    return g->board.solved;
}
static int keep(int kind) {
    Game *g = &file.current.game;
    Daily made = {0};
    Hint h;
    if (kind == KEPT_DAILY) {
        if (daily_make(today, today, DEFAULT_WORK.attempts, &made) != MAKE_OK ||
            save_replace(&file, DAILY_PUZZLE, &made) != SAVE_WRITTEN)
            return 50;
    } else if (kind == KEPT_APPLIED) { // one whose first step takes notes away
        bool found = false;
        for (uint32_t s = 1; s < 60 && !found; s++) {
            if (make(s, HARD, DEFAULT_WORK, &made.puzzle) != MAKE_OK ||
                save_replace(&file, GENERATED, &made) != SAVE_WRITTEN)
                return 51;
            for (int n = 0; n < 60 && !found; n++) {
                if (save_hint(&file, &h) != HINT_WHERE)
                    return 52;
                while (h.stage != HINT_PLACE && h.stage != HINT_REMOVE)
                    hint_next(g, &h);
                found = h.stage == HINT_REMOVE;
                if (save_apply_hint(&file, &h, 5, today) != HINT_APPLIED || file.dirty)
                    return 53;
                if (g->board.solved)
                    break;
            }
        }
        if (!found)
            return 54;
    } else if (kind == KEPT_OWN) {
        static OwnResult own;
        if (make(77, EASY, DEFAULT_WORK, &made.puzzle) != MAKE_OK)
            return 55;
        uint8_t draft[81];
        for (int i = 0; i < 81; i++)
            draft[i] = made.puzzle.grid[i];
        if (own_check(draft, DEFAULT_WORK, &own) != OWN_READY)
            return 56;
        made.puzzle.seed = 0;
        made.puzzle.level = own.level;
        if (save_replace(&file, OWN_PUZZLE, &made) != SAVE_WRITTEN)
            return 57;
    }
    int i = g->board.solved || kind == KEPT_APPLIED ? g->board.selected : first_empty();
    g->board.selected = i; // choosing alone is not saved
    if ((kind == KEPT_ENTRY || kind == KEPT_REDO || kind == KEPT_OWN) && !put(PLACE, g->answer[i], 10))
        return 58;
    if (kind == KEPT_REDO && (!put(COLOUR, 0, 20) || !put(UNDO, 0, 30) || !put(UNDO, 0, 40)))
        return 59;
    if (kind == KEPT_NOTE && !put(NOTE, 7, 10))
        return 60;
    if (kind == KEPT_COLOUR && !put(COLOUR, 0, 10))
        return 61;
    if (kind == KEPT_OWN && !put(NOTE, 3, 11) && file.dirty)
        return 62;
    if ((kind == KEPT_SHOWN || kind == KEPT_OWN) && (save_hint(&file, &h) != HINT_WHERE || file.dirty))
        return 63;
    if (kind == KEPT_DAILY && !finish(100))
        return 64;
    return to_file("kept") ? 0 : 65;
}
/* Everything is there, and each step goes back and forth. */
static int found(int kind) {
    Game *g = &file.current.game;
    if (!as_in("kept") || g->started || g->paused)
        return 70;
    static Save before;
    before = file.current;
    unsigned steps = g->cursor;
    if (kind == KEPT_SHOWN && (steps || !g->hint_used || save_edit(&file, UNDO, 0, 9, today) != UNCHANGED))
        return 71;
    if (kind == KEPT_REDO && (steps || g->used != 2 || !put(REDO, 0, 9) || !put(REDO, 0, 9)))
        return 72;
    while (g->cursor)
        if (!put(UNDO, 0, 1000))
            return 73;
    for (int i = 0; i < 81; i++)
        if (g->board.grid[i] != g->clues[i] || g->board.notes[i] || g->board.colour[i] ||
            g->board.excluded[i])
            return 74;
    if (g->hint_used != before.game.hint_used)
        return 75;
    while (g->cursor < steps)
        if (!put(REDO, 0, 1000))
            return 76;
    if (kind != KEPT_REDO && memcmp(&before.game.board, &g->board, sizeof(Position)))
        return 77;
    if (!g->board.solved && !finish(2000))
        return 78;
    const Statistics *s = &file.current.stats[file.current.level];
    if (s->solved != 1 || s->clean != !g->hint_used || !file.current.credited ||
        file.current.streak.count != (kind == KEPT_DAILY))
        return 79;
    if (kind == KEPT_OWN && (file.current.origin != OWN_PUZZLE || file.current.seed))
        return 80;
    if (kind == KEPT_DAILY && memcmp(&before.stats, &file.current.stats, sizeof before.stats))
        return 81; // finishing it again is not another one
    return to_file("kept") ? 0 : 82;
}

int im_main(void) {
    int count = 0;
    char **args = im_args(&count);
    if (!args || count != 5)
        return 1;
    char *folder = NULL;
    im_result root = im_app_data_dir("Sudoku", &folder);
    if (root != IM_OK) {
        // A blocked folder is itself a test case. Verify its parent independently.
        if (im_app_data_dir("SudokuStorageProbe", &folder) != IM_OK)
            return 12;
        size_t size = im_length(folder);
        if (size < sizeof("StorageProbe") - 1)
            return 12;
        folder[size - (sizeof("StorageProbe") - 1)] = 0;
    }
    if (!im_equal(folder, args[4]))
        return 12;
    im_free(folder);
    const char *mode = args[1];
    unsigned seed = args[2][0] - '0';
    if (args[2][1])
        seed = 10 * seed + args[2][1] - '0';
    int fault = args[3][0] - '0';
    if (seed < 1 || seed > 2 * SETTINGS || fault < 0 || fault > IM_FILE_FAULT_DISK_FULL)
        return 2;
    im_file_test_reset();
    if (im_equal(mode, "capture")) {
        im_text json = {0};
        im_add(&json, "layout");
        if (fault == IM_FILE_FAULT_REPLACE)
            im_file_test_fail_next(fault, 0);
        else
            im_file_test_fail_next_output(fault, seed - 1, 0);
        bool ok = capture_output("Sudoku/capture", "playing", true, "frame", 5, &json);
        im_text_free(&json);
        return ok ? 0 : 1;
    }
    if (im_equal(mode, "retry-open"))
        im_file_test_fail_next(fault, 0);
    if (im_equal(mode, "startup")) {
        report(save_startup(&file, seed));
        return 0;
    }
    SaveResult opened = save_open(&file, seed);
    report(opened);
    if (im_equal(mode, "open"))
        return 0;
    if (!file.ready) {
        report(save_publish(&file));
        if (im_equal(mode, "retry-open")) {
            if (!resume())
                return 3;
            report(save_open(&file, seed));
        }
        return 0;
    }
    if (im_equal(mode, "first")) { // a new player whose first save does not succeed
        im_file_test_fail_next(fault, 0);
        report(save_publish(&file));
        if (!resume())
            return 9;
        report(save_publish(&file));
        return 0;
    }
    if (im_equal(mode, "keep")) {
        int wrong = keep((int)seed);
        if (wrong)
            return wrong;
        report(SAVE_WRITTEN);
        im_thread_sleep_ms(30000); // until it is ended
        return 0;
    }
    if (im_equal(mode, "found"))
        return found((int)seed);
    if (im_equal(mode, "grade")) { // the level that the file names, worked out from its clues alone
        int level;
        return grade(file.current.game.clues, DEFAULT_WORK, &level) == MAKE_OK &&
                       level == (int)file.current.level && level == EASY
                   ? 0
                   : 75;
    }
    if (im_equal(mode, "same"))
        return as_in("kept") ? 0 : 70;
    if (im_equal(mode, "snapshot")) {
        static uint8_t data[SAVE_MAX];
        size_t length;
        if (store_encode(&file.current, data, sizeof data, &length) != STORE_OK ||
            im_write("snapshot", data, length, false, "reader") != IM_OK)
            return 13;
        return 0;
    }
    if (im_equal(mode, "edit-retry")) {
        Game *g = &file.current.game;
        unsigned i = 0;
        while (i < 81 && g->clues[i])
            i++;
        if (i == 81)
            return 14;
        im_file_test_fail_next(fault, 0);
        if (save_edit_at(&file, i, PLACE, g->answer[i], 10, (Date){0}) != CHANGED || !file.dirty)
            return 15;
        report(SAVE_RETRY);
        if (!resume())
            return 16;
        report(save_publish(&file));
        return 0;
    }
    if (im_equal(mode, "play")) {
        Game *g = &file.current.game;
        Hint h;
        if (save_hint(&file, &h) != HINT_WHERE || file.dirty)
            return 4;
        report(SAVE_WRITTEN);
        if (!resume())
            return 5;
        for (int i = 0; i < 81; i++)
            if (!g->clues[i]) {
                g->board.selected = i;
                if (save_edit(&file, PLACE, g->answer[i], 10, (Date){0}) != CHANGED || file.dirty)
                    return 6;
                break;
            }
        report(SAVE_WRITTEN);
        return 0;
    }
    if (im_equal(mode, "restart-ended")) { // it stands in the program and in the file, and then all ends
        file.current.credited = true;
        if (save_restart(&file) != SAVE_WRITTEN || file.current.game.used || file.current.credited)
            return 24;
        report(SAVE_WRITTEN);
        return resume() ? 25 : 0;
    }
    if (im_equal(mode, "restart") || im_equal(mode, "restart-cancel") || im_equal(mode, "restart-crash")) {
        static Save before;
        Game *live = &file.current.game;
        file.current.credited = true;           // as after a puzzle that was solved and opened again by Undo
        if (!im_equal(mode, "restart-crash")) { // a move that the file does not have
            im_file_test_fail_next(fault, 0);
            if (save_edit_at(&file, live->board.selected, COLOUR, 0, 20, (Date){0}) != CHANGED || !file.dirty)
                return 20;
        }
        before = file.current;
        im_file_tx_stage boundary = (im_file_tx_stage)fault;
        if (im_equal(mode, "restart-crash"))
            im_file_test_set_observer(interrupt_at, &boundary);
        else
            im_file_test_fail_next(fault, 0);
        report(save_restart(&file));
        if (memcmp(&before, &file.current, sizeof before))
            return 17; // the old session stands until the file has the new one
        if (!resume())
            return 18;
        if (im_equal(mode, "restart-cancel")) { // Cancel, and then the program saves as it always does
            if (!file.dirty)
                return 21;
            report(save_publish(&file));
            return memcmp(&before.game, &file.current.game, sizeof before.game) ? 22 : 0;
        }
        SaveResult result = save_restart(&file);
        const Game *g = &file.current.game;
        unsigned first = 0;
        while (g->clues[first])
            first++;
        if (g->board.selected != first || memcmp(g->board.grid, before.game.clues, 81) ||
            memcmp(g->clues, before.game.clues, 81) || memcmp(g->answer, before.game.answer, 81) || g->used ||
            g->elapsed || file.current.level != before.level || file.current.origin != before.origin ||
            memcmp(&file.current.prefs, &before.prefs, sizeof before.prefs) ||
            memcmp(file.current.stats, before.stats, sizeof before.stats) ||
            memcmp(&file.current.streak, &before.streak, sizeof before.streak) ||
            memcmp(&file.current.opened, &before.opened, sizeof before.opened) ||
            memcmp(&file.current.selected, &before.selected, sizeof before.selected) ||
            file.current.seed != before.seed || file.current.credited || g->hint_used || g->board.solved ||
            g->auto_check != before.game.auto_check || file.current.extra_size != before.extra_size ||
            memcmp(file.current.extra, before.extra, before.extra_size))
            return 19;
        for (int i = 0; i < 81; i++)
            if (g->board.notes[i] || g->board.colour[i] || g->board.excluded[i])
                return 23;
        report(result);
        return 0;
    }
    // A Master puzzle, or that of today, from its first digit to its credit: it is made once and never again.
    if (im_equal(mode, "played")) {
        static SaveFile opened;
        Date today = {2026, 12, 19}; // a Saturday, whose puzzle is a Master one
        Daily made = {0};
        bool day = seed == 2;
        if ((day ? daily_make(today, today, DEFAULT_WORK.attempts, &made)
                 : make(1, MASTER, DEFAULT_WORK, &made.puzzle)) != MAKE_OK)
            return 40;
        Statistics had = file.current.stats[made.puzzle.level];
        makings = 0;
        if (save_replace(&file, day ? DAILY_PUZZLE : GENERATED, &made) != SAVE_WRITTEN || makings)
            return 41;
        Game *g = &file.current.game;
        Hint hint;
        bool placed = false;
        for (int n = 0; !placed; n++) { // hints until one has placed a digit
            if (n == 200 || save_hint(&file, &hint) != HINT_WHERE || hint_next(g, &hint) != HINT_WHY)
                return 42;
            placed = hint_next(g, &hint) == HINT_PLACE;
            if (save_apply_hint(&file, &hint, 20, today) != HINT_APPLIED || file.dirty || makings)
                return 43;
        }
        for (unsigned i = 0; i < 81; i++) {
            if (g->board.grid[i])
                continue;
            Move move = save_edit_at(&file, i, PLACE, g->answer[i], 30, today);
            if (move != (g->board.solved ? FINISHED : CHANGED) || file.dirty || makings)
                return 44;
        }
        const Statistics *has = &file.current.stats[made.puzzle.level];
        if (!g->board.solved || !file.current.credited || has->solved != had.solved + 1 ||
            (day && file.current.streak.count != 1))
            return 45;
        // Another program has no proof of it, and makes it once.
        if (save_open(&opened, 1) != SAVE_RESTORED || !opened.current.credited || makings != 1)
            return 46;
        // It begins another one, and the first program saves over that without making it.
        if (make(3, HARD, DEFAULT_WORK, &made.puzzle) != MAKE_OK ||
            save_replace(&opened, GENERATED, &(Daily){.puzzle = made.puzzle}) != SAVE_WRITTEN)
            return 47;
        makings = 0;
        setting_put(&file.current, SET_TIMER, !file.current.prefs.timer);
        return save_again(&file) == SAVE_WRITTEN && !makings ? 0 : 48;
    }
    if (im_equal(mode, "settings-are")) { // what a new process reads: a bit for each switch, and the theme
        int value = 0;
        for (int i = 0; i < SETTINGS; i++)
            value |= (int)setting_get(&file.current, i) << (i ? i + 1 : 0);
        static Save rest;
        rest = file.current;
        for (int i = 0; i < SETTINGS; i++)
            setting_put(&rest, i, 0);
        rest.prefs.x = rest.prefs.y = 0; // the window's place goes into the file with each save
        rest.prefs.width = rest.prefs.height = 0;
        uint32_t sum = 0; // of everything else in the file
        for (size_t i = 0; i < sizeof rest; i++)
            sum = sum * 31 + ((unsigned char *)&rest)[i];
        im_text t = {0};
        im_add_number(&t, sum, 1);
        im_add(&t, "\n");
        im_print(t.data);
        im_text_free(&t);
        return 1000 + value;
    }
    // `seed` counts the settings from one, and those from SETTINGS on are turned during an entry.
    bool during = seed > SETTINGS;
    if (im_equal(mode, "settings")) {
        static Save before;
        if (during && !typing())
            return 40;
        for (unsigned turn = 0; turn < 2; turn++) {
            int which = (int)((seed - 1 + turn) % SETTINGS);
            before = file.current;
            unsigned value = which ? !setting_get(&before, which) : 2;
            if (!turn)
                im_file_test_fail_next(fault, 0);
            report(turned(which, value, during));
            if (setting_get(&file.current, which) != value || file.dirty != !turn)
                return 41;
            setting_put(&before, which, value);
            if (memcmp(&before, &file.current, sizeof before))
                return 42; // nothing else changes with it
            if (!turn && !resume())
                return 43;
        }
        return 0;
    }
    // The program ends inside the save, or the file is another one by then.
    if (im_equal(mode, "setting-crash") || im_equal(mode, "setting-over")) {
        int which = (int)(seed - 1) % SETTINGS;
        if (during && !typing())
            return 44;
        im_file_tx_stage boundary = (im_file_tx_stage)fault;
        if (im_equal(mode, "setting-crash"))
            im_file_test_set_observer(interrupt_at, &boundary);
        else {
            report(SAVE_RESTORED);
            if (!resume())
                return 45;
        }
        unsigned value = which ? !setting_get(&file.current, which) : 2;
        SaveResult result = turned(which, value, during);
        if (setting_get(&file.current, which) != value)
            return 46;
        report(result);
        return 0;
    }
    if (im_equal(mode, "timed")) { // two processes play one game without the timer on the page
        Game *g = &file.current.game;
        Save *s = &file.current;
        if (seed == 1) {
            setting_put(s, SET_TIMER, 0);
            if (save_publish(&file) != SAVE_WRITTEN)
                return 47;
        }
        if (s->prefs.timer)
            return 48;
        uint64_t from = seed == 1 ? 1000 : 900000, clock = from;
        int left = 20;
        Statistics had = s->stats[s->level];
        g->last = clock;
        g->started = seed == 2; // as the window goes on with a game that had begun
        for (int i = 0; i < 81; i++)
            if (!g->board.grid[i] && (seed == 2 || left-- > 0)) {
                Move got = save_edit_at(&file, (unsigned)i, PLACE, g->answer[i], clock, (Date){0});
                if ((got != CHANGED && got != FINISHED) || file.dirty)
                    return 49;
                if (!g->board.solved)
                    clock += 1000;
            }
        game_tick(g, clock);
        if (seed == 1 && save_publish(&file) != SAVE_WRITTEN)
            return 50;
        if (seed == 2) {
            const Statistics *won = &s->stats[s->level];
            if (!g->board.solved || won->solved != had.solved + 1 ||
                won->total_ms != had.total_ms + g->elapsed ||
                won->best_ms != (had.solved && had.best_ms < g->elapsed ? had.best_ms : g->elapsed))
                return 51;
            setting_put(s, SET_TIMER, 1); // shown again it is the time of the whole game
            if (save_publish(&file) != SAVE_WRITTEN)
                return 52;
        }
        observed = (im_file_tx_stage)(g->elapsed / 1000);
        report(SAVE_WRITTEN);
        return 0;
    }
    if (im_equal(mode, "cleared")) { // what a new process reads
        static const Statistics none[LEVELS];
        if (memcmp(file.current.stats, none, sizeof none) || file.current.streak.count ||
            file.current.streak.last)
            return 40;
        report(SAVE_RESTORED);
        return 0;
    }
    if (im_equal(mode, "reset") || im_equal(mode, "reset-crash") || im_equal(mode, "reset-over")) {
        static Save before;
        file.current.stats[HARD] = (Statistics){2, 1, 60000, 200000};
        file.current.streak = (Streak){ordinal((Date){2026, 12, 17}), 3};
        SaveResult result = save_publish(&file);
        before = file.current;
        if (im_equal(mode, "reset-over")) { // something else happens to the file first
            report(result);
            if (!resume())
                return 41;
            result = save_reset(&file);
        } else {
            im_file_tx_stage boundary = (im_file_tx_stage)fault;
            if (im_equal(mode, "reset-crash"))
                im_file_test_set_observer(interrupt_at, &boundary);
            else
                im_file_test_fail_next(fault, 0);
            result = save_reset(&file);
            report(result);
            if (memcmp(&before, &file.current, sizeof before))
                return 42; // every number stands until the file has none
            if (!resume())
                return 43;
            result = save_reset(&file);
        }
        if (result == SAVE_WRITTEN || result == SAVE_QUARANTINED) {
            store_reset_stats(&before);
            before.minor = file.current.minor;
            before.extra_size = file.current.extra_size;
            memcpy(before.extra, file.current.extra, sizeof before.extra);
        }
        if (memcmp(&before, &file.current, sizeof before))
            return 44; // and nothing else changes
        report(result);
        return 0;
    }
    // Another puzzle in the place of a game whose last move could not be saved: an Easy one, or that of a
    // day.
    // Start again finds the file damaged, sets it aside and cannot write a new one.
    if (im_equal(mode, "again-unwritten")) {
        report(SAVE_RESTORED);
        if (!resume() || file.dirty)
            return 60;
        im_file_test_fail_next(IM_FILE_FAULT_REPLACE, 0);
        SaveResult first = save_restart(&file);
        if (first == SAVE_WRITTEN || first == SAVE_QUARANTINED || !file.dirty || file.last != first ||
            file.notices != 1)
            return 61;
        im_file_test_reset();
        return save_again(&file) == SAVE_WRITTEN && !file.dirty && file.notices == 1 ? 0 : 62;
    }
    if (im_equal(mode, "replace") || im_equal(mode, "replace-crash")) {
        static Save before;
        Daily made = {0};
        Origin origin = seed == 2 ? DAILY_PUZZLE : seed == 4 ? OWN_PUZZLE : GENERATED;
        Date days[] = {{2026, 12, 3}, {2026, 12, 17}};
        if ((origin == DAILY_PUZZLE ? daily_make(days[0], days[1], DEFAULT_WORK.attempts, &made)
                                    : make(4242, EASY, DEFAULT_WORK, &made.puzzle)) != MAKE_OK)
            return 20;
        if (seed == 4)
            made.puzzle.seed = 0;
        im_file_test_fail_next(IM_FILE_FAULT_REPLACE, 0);
        if (save_edit(&file, UNDO, 0, 20, (Date){0}) != CHANGED || !file.dirty)
            return 21;
        im_file_test_reset();
        if (seed == 3) { // no making gives this puzzle, so only its proof lets the old file be read
            file.current.seed ^= 1;
            file.proofs[0].seed ^= 1;
            if (save_publish(&file) != SAVE_WRITTEN)
                return 29;
            return save_replace(&file, origin, &made) == SAVE_WRITTEN ? 0 : 30;
        }
        before = file.current;
        im_file_tx_stage boundary = (im_file_tx_stage)fault;
        if (im_equal(mode, "replace-crash"))
            im_file_test_set_observer(interrupt_at, &boundary);
        else
            im_file_test_fail_next(fault, 0);
        report(save_replace(&file, origin, &made));
        if (memcmp(&before, &file.current, sizeof before) || !file.dirty)
            return 22;
        if (!resume())
            return 23;
        SaveResult result = save_replace(&file, origin, &made);
        static SaveFile opened;
        if (save_open(&opened, 1) != SAVE_RESTORED)
            return 24;
        const Save *both[] = {&file.current, &opened.current};
        for (int k = 0; k < 2; k++) {
            const Save *s = both[k];
            const Game *g = &s->game;
            for (int i = 0; i < 81; i++)
                if (g->clues[i] != made.puzzle.grid[i] || g->board.grid[i] != g->clues[i] || !g->answer[i] ||
                    (g->clues[i] && g->answer[i] != g->clues[i]) || g->board.notes[i] || g->board.colour[i] ||
                    g->board.excluded[i])
                    return 25;
            if (s->origin != origin || s->level != made.puzzle.level || s->seed != made.puzzle.seed ||
                memcmp(&s->selected, &made.selected, sizeof(Date)) ||
                memcmp(&s->opened, &made.opened, sizeof(Date)) || s->credited || g->used || g->cursor ||
                g->hint_used || g->elapsed || g->started || g->paused || g->board.solved)
                return 26;
            if (memcmp(s->stats, before.stats, sizeof before.stats) ||
                memcmp(&s->streak, &before.streak, sizeof before.streak) ||
                memcmp(&s->prefs, &before.prefs, sizeof before.prefs) || s->extra_size != before.extra_size ||
                memcmp(s->extra, before.extra, before.extra_size) || g->auto_check != before.game.auto_check)
                return 27;
        }
        report(result);
        return file.dirty ? 28 : 0;
    }
    if (im_equal(mode, "undo")) {
        if (save_edit(&file, UNDO, 0, 20, (Date){0}) != CHANGED)
            return 7;
        report(SAVE_WRITTEN);
        return 0;
    }
    if (im_equal(mode, "theme"))
        file.current.prefs.theme = seed;
    file.current.prefs.x = seed;
    file.current.prefs.y = -((int)seed);
    file.current.stats[0] = (Statistics){seed, seed, seed, seed * seed};
    file.current.game.elapsed = seed * 123;
    if (im_equal(mode, "wait") && !resume())
        return 8;
    if (im_equal(mode, "crash") || im_equal(mode, "large")) {
        // Fill the history so the transaction writes a near-capacity save.
        for (unsigned n = 0; n < HISTORY; n++) {
            if (game_edit(&file.current.game, COLOUR, 0, n) != CHANGED)
                return 10;
        }
        report(SAVE_WRITTEN);
        if (!resume())
            return 11;
    }
    im_file_tx_stage boundary = (im_file_tx_stage)fault;
    if (im_equal(mode, "crash"))
        im_file_test_set_observer(interrupt_at, &boundary);
    else
        im_file_test_fail_next(fault, 0);
    SaveResult result = save_publish(&file);
    report(result);
    if (im_equal(mode, "crash"))
        im_thread_sleep_ms(5000);
    if (im_equal(mode, "retry")) {
        if (!resume())
            return 9;
        report(save_publish(&file));
    }
    return 0;
}
