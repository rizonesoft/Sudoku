/* A store and a making that a test holds, for the tests of src/flow.c and src/own_view.c. */
#pragma once
#include "flow.h"
#include "reading.h"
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

static Save kept; /* what the file has */
static int tries;
SaveResult save_publish(SaveFile *f) {
    f->dirty = true;
    if (f->sealed)
        return f->last = SAVE_INCOMPATIBLE;
    tries++;
    f->last = result;
    f->sealed = result == SAVE_INCOMPATIBLE;
    f->dirty = result != SAVE_WRITTEN && result != SAVE_QUARANTINED;
    if (!f->dirty)
        kept = f->current;
    return result;
}
static SaveResult read_result;
SaveResult save_startup(SaveFile *f, uint32_t seed) {
    (void)seed;
    f->ready = read_result == SAVE_NEW || read_result == SAVE_RESTORED || read_result == SAVE_QUARANTINED;
    return read_result;
}
bool save_take_notice(SaveFile *f) {
    if (!f->notices)
        return false;
    f->notices--;
    return true;
}
SaveResult save_again(SaveFile *f) { return save_publish(f); }
SaveResult save_reset(SaveFile *f) {
    if (result == SAVE_WRITTEN)
        store_reset_stats(&f->current);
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
[[maybe_unused]] static void allow(int n) {
    im_mutex_lock(&gate);
    allowed = n;
    im_cond_broadcast(&moved);
    im_mutex_unlock(&gate);
}
[[maybe_unused]] static bool until(bool (*done)(void)) {
    for (int i = 0; i < 5000; i++) {
        if (done())
            return true;
        im_thread_sleep_ms(1);
    }
    return false;
}
[[maybe_unused]] static bool is_held(void) {
    im_mutex_lock(&gate);
    bool yes = waiting && !allowed;
    im_mutex_unlock(&gate);
    return yes;
}
[[maybe_unused]] static bool is_filled(Maker *m) {
    im_mutex_lock(&m->lock);
    bool full = true;
    for (int i = 0; i < LEVELS; i++)
        full = full && m->stock.count[i] == 2;
    im_mutex_unlock(&m->lock);
    return full;
}
[[maybe_unused]] static bool is_full(void) { return is_filled(&flow.maker); }
[[maybe_unused]] static bool is_answered(void) {
    im_mutex_lock(&flow.maker.lock);
    bool yes = flow.maker.asked == flow.maker.answered;
    im_mutex_unlock(&flow.maker.lock);
    return yes;
}
[[maybe_unused]] static bool is_shown(void) { return flow_tick(&flow) && flow.step != FLOW_MAKING; }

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
    file = (SaveFile){.ready = true, .last = SAVE_WRITTEN, .current.prefs.timer = 1};
    flow.over = flow.failing = flow.damaged = false;
    flow.news = flow.closed = NULL;
    file.current.origin = GENERATED;
    file.current.level = HARD;
    if (game_init(&file.current.game, own.slots[EASY][0].grid) != SOLVE_UNIQUE)
        return false;
    question_close(&view);
    menu_close(&view);
    flow.step = FLOW_REST;
    view.game = &file.current.game;
    view.entering = false;
    message_clear(&view);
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
[[maybe_unused]] static bool key(int k) {
    Command c;
    window_event(&view, &(im_event){.kind = IM_KEY_DOWN, .key = k, .mods = held_keys}, &c);
    if (!c)
        window_event(&view, &(im_event){.kind = IM_KEY_UP, .key = k}, &c);
    return !c || send(c);
}
[[maybe_unused]] static bool same_game(void) {
    Game *g = view.game;
    uint64_t last = g->last;
    g->last = before.last;
    bool same = !memcmp(g, &before, sizeof before);
    g->last = last;
    return same;
}

enum { ENTRY, WRITTEN_NOTE, COLOURED, UNDONE, EXCLUDED, HINTED, BEGINNINGS };
[[maybe_unused]] static bool begin(int kind) {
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
[[maybe_unused]] static void drain(void) {
    im_mutex_lock(&flow.maker.lock);
    for (int i = 0; i < LEVELS; i++)
        flow.maker.stock.count[i] = 0;
    im_cond_broadcast(&flow.maker.wake);
    im_mutex_unlock(&flow.maker.lock);
}
/* No puzzle is ready, and none is made until it is allowed. One that was under way when the stock was emptied
   is thrown away too. */
[[maybe_unused]] static bool hold(void) {
    allow(0);
    if (!flow.maker.started)
        return true;
    drain();
    if (!until(is_held))
        return false;
    drain();
    return true;
}
