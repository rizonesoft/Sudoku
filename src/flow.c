#include "flow.h"
#include "reading.h"
#include <impossible/text.h>

/* The clock looks at least once a second while it runs. A longer silence was the computer asleep. */
enum { ASLEEP = 10000, TRY_AGAIN = 5000, HELD = 250, PATIENCE = 2000 };

uint64_t flow_best(const Flow *f) {
    int level = f->view->level;
    const Statistics *s = &f->file->current.stats[level < 0 ? 0 : level];
    return level < 0 || !s->solved ? NO_BEST : s->best_ms;
}
void flow_identity(Flow *f) {
    const Save *s = &f->file->current;
    View *v = f->view;
    v->title = s->origin == DAILY_PUZZLE ? LEVELS : s->origin == OWN_PUZZLE ? LEVELS + 1 : s->level;
    v->level = s->origin == OWN_PUZZLE ? -1 : s->level;
    v->day = s->origin == DAILY_PUZZLE ? s->selected : (Date){0};
    v->best_ms = flow_best(f);
}

static bool show(Flow *f, FlowStep step, Ask ask) {
    if (f->step == FLOW_REST) {
        Game *g = f->view->game;
        game_tick(g, f->now());
        f->running = g->started;
        g->started = 0;
    }
    f->step = step;
    return question_show(f->view, &ask);
}
static void leave(Flow *f, bool running) {
    Game *g = f->view->game;
    f->step = FLOW_REST;
    g->started = running;
    g->last = f->now();
}
bool flow_unopened(const Flow *f) {
    return f->step == FLOW_OPENING || f->step == FLOW_UNREAD || f->step == FLOW_NEWER;
}
const Ask flow_asks[ASKS] = {
    [ASK_OPENING] = {.title = "Sudoku", .text = "Opening your puzzle…", .moving = true, .no = "Close"},
    [ASK_NEWER] = {.title = "Sudoku",
                   .text = "This puzzle was saved by a newer Sudoku. It is kept as it is. "
                           "Update Sudoku to open it.",
                   .no = "Close"},
    [ASK_UNREAD] = {.title = "Sudoku",
                    .text = "Your puzzle could not be read. Another program may be using it.",
                    .yes = "Try again",
                    .no = "Close",
                    .again = true},
    [ASK_LEAVING] = {.title = "Close without saving?",
                     .text = "Your last changes could not be saved.",
                     .yes = "Close",
                     .careful = true}};
static bool opened(Flow *f, SaveResult result) {
    View *v = f->view;
    if (result == SAVE_INCOMPATIBLE)
        return show(f, FLOW_NEWER, flow_asks[ASK_NEWER]);
    if (!f->file->ready)
        return show(f, FLOW_UNREAD, flow_asks[ASK_UNREAD]);
    question_close(v);
    f->step = FLOW_REST;
    f->damaged = result == SAVE_QUARANTINED;
    v->game = &f->file->current.game;
    v->vacant = false;
    flow_identity(f);
    message_result(v);
    settings_apply(v, &f->file->current);
    if (f->file->dirty)
        save_publish(f->file);
    return true;
}
static bool opening(Flow *f) { return show(f, FLOW_OPENING, flow_asks[ASK_OPENING]); }
bool flow_open(Flow *f, uint32_t wait_ms) {
    f->view->game = &f->empty;
    f->view->vacant = f->view->hide_counts = f->view->hide_timer = true;
    f->view->title = LEVELS + 2;
    opening_begin(&f->opening, f->file, (uint32_t)f->now());
    SaveResult result;
    return opening_done(&f->opening, wait_ms, &result) ? opened(f, result) : opening(f);
}

/* Whatever happens to the file now is not for this window. */
static bool finish(Flow *f) {
    f->file->sealed = true;
    return f->over = true;
}
/* Nothing has been read, and nothing is written. False when the file is being moved: its news comes first. */
static bool give_up(Flow *f) {
    if (f->step == FLOW_OPENING && !opening_stop(&f->opening))
        return false;
    return f->over = true;
}
/* The page as a new puzzle finds it. */
static void begin(Flow *f) {
    View *v = f->view;
    question_close(v);
    if (v->entering)
        own_close(&f->own, v, &f->file->current.game, f->now(), false);
    leave(f, false);
    message_clear(v);
    v->lock = 0;
    v->notes = false;
    v->move = UNCHANGED;
    v->check = (Check){0};
    flow_identity(f);
}
static bool saved(SaveResult result) { return result == SAVE_WRITTEN || result == SAVE_QUARANTINED; }

static bool replace(Flow *f) {
    if (!saved(save_replace(f->file, f->origin, &f->made)))
        return show(f, FLOW_UNSAVED,
                    (Ask){.title = "Start a new puzzle?",
                          .warning = "This could not be saved. Try again.",
                          .yes = "Try again"});
    begin(f);
    if (f->origin == GENERATED)
        maker_prefer(&f->maker, f->made.puzzle.level);
    return true;
}
static bool unmade(Flow *f) {
    return show(f, FLOW_UNMADE,
                (Ask){.title = "Start a new puzzle?",
                      .warning = "This puzzle could not be made. Try again.",
                      .yes = "Try again"});
}
static char *append(char *s, const char *text) {
    while (*text)
        *s++ = *text++;
    *s = 0;
    return s;
}
/* From here the old puzzle may go. */
static bool go(Flow *f) {
    int level = f->wish.puzzle.level;
    if (f->origin == DAILY_PUZZLE) {
        Date day = {0};
        bool known = f->view->menus.today && f->view->menus.today(&day);
        if (!known || !ordinal(f->wish.selected) || ordinal(f->wish.selected) > ordinal(day))
            return show(f, FLOW_NO_DATE,
                        (Ask){.title = "Start a new puzzle?",
                              .warning = "Windows gave no date for this puzzle. Try again.",
                              .yes = "Try again"});
        f->wish.opened = day;
    } else if (maker_take(&f->maker, level, &f->made))
        return replace(f);
    if (!maker_start(&f->maker, (uint32_t)f->now(), level))
        return unmade(f);
    maker_ask(&f->maker, f->wish);
    char *s = append(f->text, "Making ");
    if (f->origin == DAILY_PUZZLE)
        append(s, "the puzzle of the day…");
    else
        append(append(append(s, level == EASY || level == EXPERT ? "an " : "a "), level_names[level]),
               " puzzle…");
    return show(f, FLOW_MAKING, (Ask){.title = "Start a new puzzle?", .text = f->text, .moving = true});
}

static bool enter(Flow *f) {
    own_open(&f->own, f->view, f->now());
    return true;
}
/* Take the typed numbers for the puzzle, if they are one and the file has it. */
static void start(Flow *f) {
    Daily made = {0};
    OwnStatus status = own_puzzle(&f->own, &made.puzzle);
    const char *words = own_message(status);
    if (status == OWN_READY) {
        if (saved(save_replace(f->file, OWN_PUZZLE, &made)))
            begin(f);
        else
            words = "This could not be saved. Try again.";
    }
    message_say(f->view, words);
}

/* A hint shown, a step also when it was undone, or anything in the squares would be lost. */
static bool begun(const Game *g) { return !g->board.solved && game_begun(g); }

static bool want(Flow *f, Origin origin, int level, Date day) {
    f->origin = origin;
    f->wish = (Daily){.selected = day, .puzzle.level = level};
    if (begun(&f->file->current.game) || (f->view->entering && own_typed(&f->own)))
        return show(f, FLOW_ASKED,
                    (Ask){.title = "Start a new puzzle?",
                          .text = "This replaces your current puzzle and its time.",
                          .yes = "Start"});
    return origin == OWN_PUZZLE ? enter(f) : go(f);
}
static bool statistics(Flow *f) {
    Date day;
    bool known = f->view->menus.today && f->view->menus.today(&day);
    reading_statistics(&f->reading, &f->file->current, known ? &day : NULL);
    return show(f, FLOW_READING,
                (Ask){.title = "Statistics", .reading = &f->reading, .yes = "Reset…", .no = "Close"});
}
static bool help(Flow *f) {
    reading_help(&f->reading);
    return show(f, FLOW_READING, (Ask){.title = "How to play", .reading = &f->reading, .no = "Close"});
}
static bool confirmed(Flow *f) {
    if (f->step == FLOW_READING)
        return show(f, FLOW_RESET,
                    (Ask){.title = "Reset statistics?",
                          .text = "This clears all times and counts, also the days in a row.",
                          .yes = "Reset",
                          .careful = true});
    if (f->step == FLOW_RESET) {
        if (!saved(save_reset(f->file))) {
            question_warn(f->view, "This could not be saved. Try again.");
            return true;
        }
        flow_identity(f);
        if (f->view->result)
            message_result(f->view); // it can no longer say which time was the best
        return statistics(f);
    }
    if (f->step == FLOW_AGAIN) {
        if (saved(save_restart(f->file)))
            begin(f);
        else
            question_warn(f->view, "This could not be saved. Try again.");
        return true;
    }
    if (f->step == FLOW_UNSAVED)
        return replace(f);
    if (f->step == FLOW_LEAVING)
        return finish(f);
    if (f->step == FLOW_UNREAD)
        return flow_open(f, 0);
    if (f->origin != OWN_PUZZLE)
        return go(f);
    question_close(f->view);
    leave(f, f->running);
    return enter(f);
}

static void put_away(View *v) {
    calendar_close(v);
    menu_close(v);
    v->menus.bar = v->menus.alone = false;
}
static void pause(Flow *f, bool on) {
    View *v = f->view;
    if (on)
        put_away(v);
    cancel_press(v);
    game_pause(v->game, on, f->now());
    if (on) {
        f->focus = v->focus;
        save_again(f->file); // the time of an ended process
    }
    v->focus = on ? RESUME : f->focus;
    v->hover = NONE;
    v->hovered_cell = -1;
}

bool flow_command(Flow *f, Command c) {
    View *v = f->view;
    const Save *s = &f->file->current;
    v->feedback = c;
    switch ((int)c) {
    case PICK_LEVEL:
        return want(f, GENERATED, v->picked_level, (Date){0});
    case PICK_DAY:
        return want(f, DAILY_PUZZLE, 0, v->picked_day);
    case PICK_OWN:
        return want(f, OWN_PUZZLE, 0, (Date){0});
    case NEW_GAME:
        return want(f, GENERATED, s->origin == GENERATED ? s->level : EASY, (Date){0});
    case PICK_STATISTICS:
        return statistics(f);
    case PICK_HELP:
        return help(f);
    case PICK_SETTINGS:
        settings_open(v, s);
        return show(f, FLOW_SETTINGS, (Ask){.title = "Settings", .settings = true, .no = "Close"});
    case SETTING:
        if (!f->file->dirty && setting_get(s, v->setting) == (unsigned)v->setting_to)
            return true; // the theme that is chosen already
        setting_put(&f->file->current, v->setting, v->setting_to);
        settings_apply(v, s);
        v->cards.theme = s->prefs.theme;
        save_again(f->file); // what cannot be saved now stays pending, as a move does
        return true;
    case START_AGAIN:
        return show(f, FLOW_AGAIN,
                    (Ask){.title = "Start this puzzle again?",
                          .text = "This clears your entries, notes and time.",
                          .yes = "Start"});
    case QUESTION_YES:
        return confirmed(f);
    case QUESTION_CLOSED:
        if (flow_unopened(f))
            return give_up(f) || opening(f);
        if (f->step == FLOW_MAKING)
            maker_forget(&f->maker);
        if (f->step == FLOW_RESET)
            return statistics(f);
        if (f->step == FLOW_SETTINGS && f->file->dirty)
            save_publish(f->file); // what could not be saved before
        leave(f, f->running);
        return true;
    case PAUSE:
    case RESUME:
        pause(f, !v->game->paused);
        return true;
    case SAY_CLOSE:
        if (f->news && im_equal(v->said, f->news)) // and not another message over it
            f->closed = f->news;
        if (v->entering)
            own_command(&f->own, v, c);
        else
            message_clear(v);
        return true;
    case OWN_START:
        start(f);
        return true;
    case OWN_CANCEL:
        own_close(&f->own, v, &f->file->current.game, f->now(), true);
        if (v->result)
            message_result(v); // the best time can be gone since
        return true;
    default:
        if (v->entering)
            own_command(&f->own, v, c);
        return true;
    }
}
void flow_idle(Flow *f) {
    if (flow_unopened(f))
        return;
    const Save *s = &f->file->current;
    if (!f->maker.started)
        maker_start(&f->maker, (uint32_t)f->now(), s->origin == GENERATED ? s->level : EASY);
}
bool flow_close(Flow *f) {
    View *v = f->view;
    if (f->over || flow_unopened(f))
        return f->over || give_up(f);
    game_tick(v->game, f->now());
    if (saved(save_publish(f->file)))
        return true;
    if (f->step == FLOW_MAKING)
        maker_forget(&f->maker);
    put_away(v);
    if (!show(f, FLOW_LEAVING, flow_asks[ASK_LEAVING]))
        finish(f);
    return f->over;
}
static bool unsaved(const Flow *f) { return f->file->ready && f->file->dirty && !saved(f->file->last); }
static uint64_t next_try(const Flow *f) { return f->tried + (f->file->error == IM_BUSY ? HELD : TRY_AGAIN); }
uint32_t flow_delay(const Flow *f) {
    if (flow_unopened(f) || !unsaved(f) || f->file->sealed || f->step == FLOW_LEAVING)
        return 0;
    uint64_t now = f->now(), then = next_try(f);
    return now < then ? (uint32_t)(then - now) : 1;
}
/* Under a result the words take the place of its second sentence. */
static void say(View *v, const char *words) {
    char strong[sizeof v->strong];
    memcpy(strong, v->strong, sizeof strong);
    message_say(v, words);
    if (v->result)
        memcpy(v->strong, strong, sizeof strong);
}
static void unsay(View *v) {
    if (v->result)
        message_result(v);
    else
        message_clear(v);
}
static const char replaced[] = "Your saved puzzle was damaged and could not be opened. A copy was kept.";
static const char repaired[] = "The saved file was damaged. A copy was kept, and your puzzle is saved again.";
static const char pending[] = "Your last changes are not saved yet. Sudoku keeps trying.";
static const char newer[] = "A newer Sudoku has changed the saved puzzle. Your changes here are not saved.";
/* Save again what could not be saved, and tell what became of the file, when no other message stands. */
void flow_news(Flow *f) {
    if (flow_unopened(f) || f->step == FLOW_LEAVING) // whether to save is being asked
        return;
    View *v = f->view;
    SaveFile *file = f->file;
    uint64_t now = f->now();
    if (unsaved(f) && !f->failing)
        f->since = f->tried = now;
    else if (unsaved(f) && now >= next_try(f)) {
        f->tried = now;
        save_again(file);
    }
    bool lost = f->failing = unsaved(f);
    if (f->news && !im_equal(v->said, f->news))
        f->news = NULL; // a move took it away, or another message came
    const char *words = file->sealed ? newer : pending;
    if (f->news &&
        (lost ? f->news == repaired || (f->news == pending && words == newer) : f->news == pending)) {
        unsay(v);
        f->news = NULL;
    }
    if (!lost)
        f->closed = NULL;
    if (f->news || (message_shown(v) && !v->result) || question_shown(v))
        return;
    if (lost && f->closed != words && (file->error != IM_BUSY || now - f->since >= PATIENCE))
        f->news = words;
    else if ((f->damaged || !lost) && save_take_notice(file)) {
        f->news = f->damaged ? replaced : repaired;
        f->damaged = false;
    }
    if (f->news)
        say(v, f->news);
}
static bool runs(const Game *g) { return g->started && !g->paused && !g->board.solved; }
static void slept(Flow *f) {
    Game *g = f->view->game;
    uint64_t now = f->now();
    if (runs(g) && now > g->last + ASLEEP) {
        g->last = now;
        pause(f, true);
    }
}
bool flow_tick(Flow *f) {
    if (f->step == FLOW_OPENING) {
        SaveResult result;
        if (!opening_done(&f->opening, 0, &result))
            return true;
        if (!opened(f, result))
            return false;
    }
    if (flow_unopened(f))
        return true;
    flow_news(f);
    slept(f);
    const im_content_dialog *d = &f->view->question.dialog;
    if (f->step != FLOW_MAKING || d->captured || d->space_pressed) // Cancel is being pressed
        return true;
    MakeStatus status = maker_answer(&f->maker, &f->made);
    return status == MAKE_EMPTY ? true : status == MAKE_OK ? replace(f) : unmade(f);
}
void flow_event(Flow *f, const im_event *e) {
    if (flow_unopened(f))
        return;
    slept(f); // before what comes after it
    if (e->kind == IM_SESSION_END_QUERY) {
        game_tick(f->view->game, f->now());
        save_publish(f->file);
    }
    bool away = (e->kind == IM_WINDOW_MINIMIZED_CHANGED && e->minimized) ||
                (e->kind == IM_SESSION_LOCK_CHANGED && e->session_locked);
    if (away && runs(f->view->game))
        pause(f, true);
}
