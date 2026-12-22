#include "window.h"
#include "store_file.h"
#include <impossible/appearance.h>
#include <impossible/text.h>
#include <impossible/thread.h>

static SaveFile file;
static View view;
static bool failed, icon_ready;
static uint64_t now(void) { return im_clock_monotonic_ns() / 1000000; }
/* Publish while the session still owns its window. A failed close can be retried. */
static bool request_close(im_window *win) {
    (void)win;
    game_tick(view.game, now());
    SaveResult result = save_publish(&file);
    return result == SAVE_WRITTEN || result == SAVE_QUARANTINED;
}

static void display_failure(im_window *win) {
    failed = true;
    if (!file.dirty || request_close(win))
        im_window_close(win);
}

/* The window grows and shrinks with a message while it has the page's own size, `fitted` high. One that is
   maximised, snapped or sized by hand stays as it is, and so does one the screen has no room for. */
static int fitted, too_tall;
static bool at_page_size;

static void paint(im_window *win, im_canvas *canvas) {
    if (!icon_ready) {
        uint32_t *pixels = window_icon();
        icon_ready = pixels && im_window_set_icon_rgba(win, pixels, ICON_SIZE, ICON_SIZE);
        im_free(pixels);
        if (!icon_ready) {
            display_failure(win);
            return;
        }
    }
    im_appearance system;
    im_appearance_read_window(win, &system);
    Style style;
    appearance(&style, &system, file.current.prefs.theme);
    im_surface surface = {.pixels = canvas->pixels,
                          .width = canvas->width,
                          .height = canvas->height,
                          .stride = canvas->width,
                          .scale = (im_fixed)(canvas->scale * IM_ONE)};
    Game *game = view.game;
    uint64_t time = now();
    game_tick(game, time);
    view.now_ms = (uint32_t)time;
    im_caption_metrics native;
    int dpi = surface.scale * 96 / IM_ONE; // of this frame: the view still has that of the last one
    // Sized by hand while it had another message, it can have come back to the page's own size.
    if (canvas->height == (view.height * dpi + 48) / 96)
        fitted = view.height;
    at_page_size = canvas->width == (450 * dpi + 48) / 96 && canvas->height == (fitted * dpi + 48) / 96;
    title_reserve(&view, im_window_caption_metrics(win, &native) ? &native : NULL);
    view.text_scale = system.text_scale_percent;
    im_tooltip_set_text_scale(&view.tip, im_scale_text_size(IM_ONE, system.text_scale_percent));
    im_tooltip_set_reduced_motion(&view.tip, system.reduced_animation);
    uint32_t delay;
    if (!render(&view, &surface, &style, im_window_is_active(win), win->backdrop_active) ||
        ((delay = next_frame(&view)) && !im_window_request_frame(win, delay))) {
        display_failure(win);
    }
}
static void tick(im_window *win) {
    if (!im_window_invalidate(win, 0, 0, win->last_width, win->last_height)) {
        display_failure(win);
    }
}
static bool today(Date *day) {
    im_local_date local;
    if (im_clock_local_date(&local) != IM_STATUS_OK)
        return false;
    *day = (Date){local.year, local.month, local.day};
    return true;
}
static Date credit_date(void) {
    Date day;
    bool due = file.current.origin == DAILY_PUZZLE && !file.current.credited;
    return due && today(&day) ? day : (Date){0};
}

static uint64_t best(void) {
    const Statistics *s = &file.current.stats[view.level < 0 ? 0 : view.level];
    return view.level < 0 || !s->solved ? NO_BEST : s->best_ms;
}

static void ask(void) {
    message_clear(&view);
    HintStatus stage = save_hint(&file, &view.hint);
    if (stage == HINT_WRONG) {
        view.check = game_check(view.game);
        message_check(&view);
    } else
        message_hint(&view, stage);
    if (view.hint_cell >= 0)
        view.game->board.selected = view.hint_cell;
}
/* The next of where, why and the digit or notes, and then the change itself. */
static void hint_step(void) {
    HintStatus stage = view.hint.stage;
    if (stage != HINT_PLACE && stage != HINT_REMOVE) {
        stage = hint_next(view.game, &view.hint);
        if (stage == HINT_STALE)
            ask();
        else
            message_hint(&view, stage);
        return;
    }
    HintStatus done = save_apply_hint(&file, &view.hint, now(), credit_date());
    if (done == HINT_STALE)
        ask();
    else {
        if (done == HINT_APPLIED && stage == HINT_PLACE)
            view.notes = false;
        message_hint(&view, done);
        view.best_ms = best();
        message_result(&view);
    }
}

/* The puzzle that was kept, with what is said of a finished one. */
static void begin(void) {
    view.level = file.current.origin == OWN_PUZZLE ? -1 : file.current.level;
    view.best_ms = best();
    message_result(&view);
    layout(&view);
}

static void key_action(Command command) {
    if (command < TOOL_UNDO || !key_enabled(&view, command))
        return;
    Game *g = view.game;
    Position *p = &g->board;
    view.feedback = command;
    view.move = UNCHANGED;
    view.check = (Check){0};
    if (command == SAY_NEXT) {
        hint_step();
    } else if (command == TOOL_HINT) {
        ask();
    } else if (command == TOOL_NOTES) {
        view.notes = !view.notes; // what is said stays
    } else if (command < SAY_CLOSE) {
        if (command == TOOL_CHECK || command == CELL || command == LOCK_CELL)
            message_clear(&view);
        if (command == TOOL_CHECK) {
            view.check = game_check(g);
            message_check(&view);
        } else if (command == COLOUR_CELL) {
            view.move = save_edit(&file, COLOUR, 0, now(), credit_date());
        } else if (command == CELL || command == LOCK_CELL) {
            int i = view.target, before = p->selected;
            p->selected = i;
            if (command == LOCK_CELL && !g->clues[i] && !p->grid[i])
                view.move =
                    save_edit_at(&file, i, view.notes ? NOTE : PLACE, view.lock, now(), credit_date());
            if (view.move == BAD_MOVE || view.move == NO_DATE) // refused, so nothing has changed
                p->selected = before;
        } else if (command >= DIGIT_1) {
            view.move =
                save_edit(&file, view.notes ? NOTE : PLACE, command - DIGIT_1 + 1, now(), credit_date());
        } else {
            Action action = command == TOOL_ERASE ? ERASE : command == TOOL_UNDO ? UNDO : REDO;
            view.move = save_edit(&file, action, 0, now(), credit_date());
        }
        if (view.move != UNCHANGED)
            message_clear(&view);
        if (view.move == FULL_WRONG)
            view.check = game_check(g);
        view.best_ms = best();
        message_move(&view);
    } else if (command == SAY_CLOSE)
        message_clear(&view);
    layout(&view);
}

/* What the menus send. The levels, the day and the dialogs are received and do nothing yet. */
static void menu_action(im_window *win, Command command) {
    static bool running; // the clock went on before the question
    Game *g = view.game;
    view.feedback = command;
    if (command == MENU_FAILED)
        display_failure(win);
    else if (command == FILL_CELLS) {
        view.move = save_edit(&file, FILL, 0, now(), credit_date());
        if (view.move != UNCHANGED)
            message_clear(&view);
        message_move(&view);
    } else if (command == START_AGAIN && !question_shown(&view)) {
        game_tick(g, now());
        running = g->started;
        g->started = 0;
        if (!question_open(&view, START_AGAIN, "Start this puzzle again?",
                           "This clears your entries, notes and time."))
            display_failure(win);
    } else if (command == START_AGAIN) {
        SaveResult result = save_restart(&file);
        if (result != SAVE_WRITTEN && result != SAVE_QUARANTINED)
            question_warn(&view, "This could not be saved. Try again.");
        else {
            running = false;
            question_close(&view);
            message_clear(&view);
            view.lock = 0;
            view.notes = false;
        }
    } else if (command == QUESTION_CLOSED) {
        g->started = running;
        g->last = now();
    }
    layout(&view);
}

static void follow(im_window *win) {
    if (view.height == fitted)
        too_tall = 0; // the next message may come on another screen
    if (view.height == fitted || view.height == too_tall || !at_page_size)
        return;
    int before = fitted;
    too_tall = 0;
    fitted = view.height; // Windows sends the new size before the call is back
    if (im_window_set_client_size(win, 450, fitted))
        return;
    fitted = before;
    if (win->last_error == IM_WINDOW_ERR_INVALID_SIZE)
        too_tall = view.height;
    else
        display_failure(win);
}

/* What the pointer is over in a menu, the calendar or a question. */
static int shown_hover(void) {
    return question_shown(&view) ? view.question.dialog.hover * 2 + view.question.dialog.captured
           : menu_shown(&view)   ? (int)view.menus.menu.hover * 1024 + view.menus.menu.offset / IM_ONE
           : view.calendar.open  ? view.calendar.hover
                                 : -2;
}
static bool event(im_window *win, const im_event *e) {
    if (e->kind == IM_KEY_DOWN && (e->mods & IM_MOD_ALT) && e->key == 0x73) { // Alt+F4
        if (!e->key_repeat && request_close(win) && !im_window_close(win))
            failed = true;
        return true;
    }
    int old_cell = view.hovered_cell;
    Command old_hover = view.hover, old_press = view.pressed;
    bool pending = view.tip.is_pending, open = view.tip.is_open;
    view.now_ms = (uint32_t)now();
    int open_hover = shown_hover();
    Command command;
    if (!window_event(&view, e, &command))
        return false;
    if (e->kind == IM_POINTER_MOVE || e->kind == IM_TOUCH_MOVE)
        return open_hover != shown_hover() || old_press != view.pressed || old_cell != view.hovered_cell ||
               old_hover != view.hover || pending != view.tip.is_pending || open != view.tip.is_open;
    // Where the window stands now there may be room for the message.
    if (e->kind == IM_WINDOW_MOVED || e->kind == IM_DPI_CHANGED || e->kind == IM_DISPLAYS_CHANGED)
        too_tall = 0;
    // The buttons under the result are the button in the row and the entry of the menu.
    if (command == SAY_NEW)
        command = NEW_GAME;
    if (command == SAY_STATISTICS)
        command = PICK_STATISTICS;
    if (command == PAUSE)
        game_pause(view.game, !view.game->paused, now());
    else if (command >= PICK_LEVEL || command == NEW_GAME)
        menu_action(win, command);
    else if (command >= TOOL_UNDO)
        key_action(command);
    follow(win);
    return true;
}
static im_caption_hit caption_hit(const im_window *win, int x, int y, unsigned dpi) {
    (void)win;
    im_title_part part = title_hit(&view, x, y, dpi);
    return part == IM_TITLE_ICON     ? IM_CAPTION_ICON
           : part == IM_TITLE_CLIENT ? IM_CAPTION_CLIENT
                                     : IM_CAPTION_DRAG;
}
/* Windows adds its own title when the window opens. Taking that space for ours makes the
   client taller by it, so the design's size is set again. A screen too small for it keeps
   the opened size. Any other refusal is a failure. */
static bool host_title(im_window *win) {
    if (!im_window_set_caption(win, TITLE_HEIGHT, caption_hit))
        return false;
    if (im_window_set_client_size(win, 450, view.height)) {
        fitted = view.height;
        return true;
    }
    return win->last_error == IM_WINDOW_ERR_INVALID_SIZE;
}
/* When Windows can no longer show the window it closes without asking, so nobody can press Close
   again. Keep trying a save that another program holds, then give up and say so in the exit code. */
static void save_late(void) {
    uint64_t start = now();
    while (file.dirty && save_publish(&file) == SAVE_RETRY && now() - start < 10000)
        im_thread_sleep_ms(100);
}
int im_main(void) {
    int argc;
    char **argv = im_args(&argc);
    if (!argv)
        return 1;
    im_args_free(argv);
    if (argc != 1)
        return 2;
    save_startup(&file, (uint32_t)now());
    if (!file.ready || !view_init(&view, &file.current.game))
        return 1;
    view.title = file.current.origin == DAILY_PUZZLE ? LEVELS
                 : file.current.origin == OWN_PUZZLE ? LEVELS + 1
                                                     : file.current.level;
    view.menus.today = today;
    if (file.current.origin == DAILY_PUZZLE)
        view.day = file.current.selected;
    begin();
    view.peers = file.current.prefs.peers;
    view.same = file.current.prefs.same;
    view.clashes = file.current.prefs.clashes;
    view.hide_counts = !file.current.prefs.remaining;
    view.hide_timer = !file.current.prefs.timer;
    if (file.dirty)
        save_publish(&file);
    im_window win = {.title = L"Sudoku",
                     .width = 450,
                     .height = view.height,
                     .paint = paint,
                     .event = event,
                     .on_close = request_close,
                     .tick = tick,
                     .backdrop = IM_BACKDROP_MICA};
    static const im_window_theme_mode frame[] = {[FOLLOW_WINDOWS] = IM_WINDOW_THEME_AUTO,
                                                 [USE_LIGHT] = IM_WINDOW_THEME_LIGHT,
                                                 [USE_DARK] = IM_WINDOW_THEME_DARK};
    bool ran = im_window_set_theme_mode(&win, frame[file.current.prefs.theme]) && im_window_open(&win, true);
    if (ran && !host_title(&win))
        display_failure(&win);
    ran = ran && im_window_run_loop();
    save_late();
    view_release(&view);
    if (!ran || !win.painted || win.failed || failed)
        return 1;
    return file.dirty ? 1 : 0;
}
