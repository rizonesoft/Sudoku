#include "flow.h"
#include "reading.h"

/* The clock looks at least once a second while it runs. A longer silence was the computer asleep. */
enum { ASLEEP = 10000 };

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
    if (f->origin != OWN_PUZZLE)
        return go(f);
    question_close(f->view);
    leave(f, f->running);
    return enter(f);
}

static void pause(Flow *f, bool on) {
    View *v = f->view;
    if (on) {
        calendar_close(v);
        menu_close(v);
        v->menus.bar = v->menus.alone = false;
    }
    cancel_press(v);
    game_pause(v->game, on, f->now());
    if (on)
        f->focus = v->focus;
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
        save_publish(f->file); // what cannot be saved now stays pending, as a move does
        return true;
    case START_AGAIN:
        return show(f, FLOW_AGAIN,
                    (Ask){.title = "Start this puzzle again?",
                          .text = "This clears your entries, notes and time.",
                          .yes = "Start"});
    case QUESTION_YES:
        return confirmed(f);
    case QUESTION_CLOSED:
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
    const Save *s = &f->file->current;
    if (!f->maker.started)
        maker_start(&f->maker, (uint32_t)f->now(), s->origin == GENERATED ? s->level : EASY);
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
    slept(f);
    const im_content_dialog *d = &f->view->question.dialog;
    if (f->step != FLOW_MAKING || d->captured || d->space_pressed) // Cancel is being pressed
        return true;
    MakeStatus status = maker_answer(&f->maker, &f->made);
    return status == MAKE_EMPTY ? true : status == MAKE_OK ? replace(f) : unmade(f);
}
void flow_event(Flow *f, const im_event *e) {
    slept(f); // before what comes after it
    bool away = (e->kind == IM_WINDOW_MINIMIZED_CHANGED && e->minimized) ||
                (e->kind == IM_SESSION_LOCK_CHANGED && e->session_locked);
    if (away && runs(f->view->game))
        pause(f, true);
}
