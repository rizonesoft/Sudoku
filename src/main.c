#include "window.h"
#include "store_file.h"
#include <impossible/appearance.h>
#include <impossible/text.h>
#include <impossible/thread.h>

static SaveFile file;
static View view;
static bool failed;
static uint64_t now(void) { return im_clock_monotonic_ns() / 1000000; }
static void paint(im_window *win, im_canvas *canvas) {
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
    game_tick(game, now());
    if (!render(&view, &surface, &style, im_window_is_active(win), win->backdrop_active) ||
        (game->started && !game->paused && !game->board.solved &&
         !im_window_request_frame(win, 1000 - game->elapsed % 1000))) {
        failed = true;
        im_window_close(win);
    }
}
static void tick(im_window *win) {
    if (!im_window_invalidate(win, 0, 0, win->last_width, win->last_height)) {
        failed = true;
        im_window_close(win);
    }
}
static bool event(im_window *win, const im_event *e) {
    (void)win;
    Command command = handle(&view, e);
    if (command == PAUSE)
        game_pause(view.game, !view.game->paused, now());
    return true;
}
/* Publish while the session still owns its window. A failed close can be retried. */
static bool request_close(im_window *win) {
    (void)win;
    game_tick(view.game, now());
    SaveResult result = save_publish(&file);
    return result == SAVE_WRITTEN || result == SAVE_QUARANTINED;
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
    view.hide_timer = !file.current.prefs.timer;
    if (file.dirty)
        save_publish(&file);
    im_window win = {.title = L"Sudoku",
                     .width = 450,
                     .height = view.height - view.offset,
                     .paint = paint,
                     .event = event,
                     .on_close = request_close,
                     .tick = tick,
                     .backdrop = IM_BACKDROP_MICA};
    static const im_window_theme_mode frame[] = {[FOLLOW_WINDOWS] = IM_WINDOW_THEME_AUTO,
                                                 [USE_LIGHT] = IM_WINDOW_THEME_LIGHT,
                                                 [USE_DARK] = IM_WINDOW_THEME_DARK};
    if (!im_window_set_theme_mode(&win, frame[file.current.prefs.theme]) || !im_window_run(&win, false) ||
        !win.painted || failed)
        return 1;
    return file.dirty ? 1 : 0;
}
