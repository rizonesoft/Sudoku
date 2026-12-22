/* Non-shipping controller for save failures in the production window callbacks. */
#include "window.h"
#include <impossible/base.h>
#include <impossible/file_test.h>
#include <impossible/text.h>

static bool open_probe(im_window *win, bool activate);
static bool close_probe(void);
static bool invalidate(im_window *win, int left, int top, int right, int bottom);
static bool set_icon(im_window *win, const uint32_t *pixels, int width, int height);
static bool set_caption(im_window *win, int height, im_caption_test test);
static char **own_name(int *count);
#define im_args own_name
#define im_window_set_icon_rgba set_icon
#define im_window_set_caption set_caption
#define im_window_open open_probe
#define im_window_run_loop close_probe
#define im_window_invalidate invalidate
#include "../../src/main.c"
#undef im_window_invalidate
#undef im_window_run_loop
#undef im_window_open
#undef im_window_set_caption
#undef im_window_set_icon_rgba
#undef im_args

static bool broken, refused;
static bool set_icon(im_window *win, const uint32_t *pixels, int width, int height) {
    if (broken) {
        refused = true;
        return false;
    }
    return im_window_set_icon_rgba(win, pixels, width, height);
}
/* Started with an argument, Windows refuses the title bar. The program never sees the argument. */
static bool refuse_caption;
static char **own_name(int *count) {
    char **args = im_args(count);
    refuse_caption = args && *count == 2;
    *count = args ? 1 : 0;
    return args;
}
static bool set_caption(im_window *win, int height, im_caption_test test) {
    return !refuse_caption && im_window_set_caption(win, height, test);
}
static bool invalidate(im_window *win, int left, int top, int right, int bottom) {
    return !broken && im_window_invalidate(win, left, top, right, bottom);
}

static bool control(im_window *win, const im_event *e) {
    if (e->kind != IM_KEY_DOWN || e->mods)
        return event(win, e);
    Game *g = view.game;
    if (e->key == 'I') {
        icon_ready = refused = false;
        broken = true;
        im_canvas canvas = {0};
        paint(win, &canvas);
        broken = false;
        im_print(file.dirty && refused && failed && !icon_ready ? "pending\n" : "lost\n");
        return true;
    }
    if (e->key == 'F') {
        broken = true;
        tick(win);
        broken = false;
        im_print(file.dirty ? "pending\n" : "published\n");
        return true;
    }
    if (e->key != '1' && e->key != '5' && e->key != '9')
        return event(win, e);
    im_file_fault_kind fault = (im_file_fault_kind)(e->key - '0');
    unsigned i = 0;
    while (i < 81 && g->clues[i])
        ++i;
    if (i == 81)
        return false;
    if (!g->cursor) {
        im_file_test_fail_next(fault, 0);
        if (save_edit_at(&file, i, PLACE, g->answer[i], now(), (Date){0}) != CHANGED)
            return false;
    }
    im_file_test_fail_next(fault, 0);
    im_print(file.dirty && g->cursor == 1 && g->board.grid[i] == g->answer[i] ? "armed\n" : "lost\n");
    return true;
}

static bool open_probe(im_window *win, bool activate) {
    win->event = control;
    return im_window_open(win, activate);
}
static bool close_probe(void) {
    if (!im_window_run_loop())
        return false;
    static SaveFile reopened;
    if (save_open(&reopened, 0) != SAVE_RESTORED || reopened.current.game.cursor != 1 ||
        memcmp(&reopened.current.game.board, &view.game->board, sizeof(Position)))
        return false;
    im_print("restored\n");
    return true;
}
