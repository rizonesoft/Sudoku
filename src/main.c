#include "window.h"
#include "make.h"
#include <impossible/appearance.h>
#include <impossible/text.h>
#include <impossible/thread.h>

static Game game;
static View view;
static bool failed;
static uint64_t now(void) { return im_clock_monotonic_ns() / 1000000; }
static void paint(im_window *win, im_canvas *canvas) {
    im_appearance system;
    im_appearance_read_window(win, &system);
    Style style;
    appearance(&style, &system, FOLLOW_WINDOWS);
    im_surface surface = {.pixels = canvas->pixels,
                          .width = canvas->width,
                          .height = canvas->height,
                          .stride = canvas->width,
                          .scale = (im_fixed)(canvas->scale * IM_ONE)};
    game_tick(&game, now());
    if (!render(&view, &surface, &style, im_window_is_active(win), win->backdrop_active) ||
        (game.started && !game.paused && !game.board.solved &&
         !im_window_request_frame(win, 1000 - game.elapsed % 1000))) {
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
        game_pause(&game, !game.paused, now());
    return true;
}
int im_main(void) {
    int argc;
    char **argv = im_args(&argc);
    if (!argv)
        return 1;
    im_args_free(argv);
    if (argc != 1)
        return 2;
    Puzzle puzzle;
    if (make((uint32_t)now(), EASY, DEFAULT_WORK, &puzzle) != MAKE_OK ||
        game_init(&game, puzzle.grid) != SOLVE_UNIQUE || !view_init(&view, &game))
        return 1;
    im_window win = {.title = L"Sudoku",
                     .width = 450,
                     .height = view.height - view.offset,
                     .paint = paint,
                     .event = event,
                     .tick = tick,
                     .backdrop = IM_BACKDROP_MICA};
    return im_window_run(&win, false) && win.painted && !failed ? 0 : 1;
}
