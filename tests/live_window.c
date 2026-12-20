/* Exercise the real entry point and native paint loop with controlled appearance
   snapshots. Nothing here is linked into the release executable. */
#include "window.h"
#include <impossible/appearance.h>
#include <impossible/text.h>

static bool run_probe(im_window *win, bool one_frame);
static bool snapshot(const im_window *win, im_appearance *out);
#define im_window_run run_probe
#define im_appearance_read_window snapshot
#include "../src/main.c"
#undef im_appearance_read_window
#undef im_window_run

static int sample = -1;
static void (*native_paint)(im_window *, im_canvas *);
static bool (*native_event)(im_window *, const im_event *);

static bool snapshot(const im_window *win, im_appearance *out) {
    if (!im_appearance_read_window(win, out))
        return false;
    out->palette.theme = sample == 2 ? IM_CONTRAST : sample == 1 ? IM_LIGHT : IM_DARK;
    out->transparency_enabled = sample != 4;
    return true;
}

static bool change(im_window *win, const im_event *e) {
    if (e->kind == IM_KEY_DOWN && e->key >= '0' && e->key <= '7') {
        sample = e->key - '0';
        return native_event(win, &(im_event){.kind = IM_THEME_CHANGED});
    }
    return native_event(win, e);
}

static int faults, painted_before_fault;
static void *fault(void *ctx, size_t bytes) {
    (void)ctx;
    if (faults > 0) {
        painted_before_fault = view.board.repainted;
        faults--;
        return NULL;
    }
    return im_alloc(bytes);
}
static bool grid_probe(im_window *win, im_canvas *canvas) {
    Position before = view.game->board;
    im_allocator saved = view.allocator;
    native_event(win, &(im_event){.kind = IM_POINTER_LEAVE});
    view.allocator.alloc = fault;
    faults = 1;
    grid_release(&view.board);
    native_paint(win, canvas);
    view.allocator = saved;
    if (failed || faults || view.board.repainted != 81 || memcmp(&before, &view.game->board, sizeof before))
        return false;
    im_rect first = grid_focus(&view, 0), second = grid_focus(&view, 1);
    im_event events[] = {{.kind = IM_POINTER_MOVE, .x = first.left + 10, .y = first.top + 10},
                         {.kind = IM_POINTER_MOVE, .x = first.left + 12, .y = first.top + 12},
                         {.kind = IM_POINTER_MOVE, .x = second.left + 10, .y = second.top + 10},
                         {.kind = IM_POINTER_LEAVE},
                         {.kind = IM_TOUCH_MOVE,
                          .pointer_kind = IM_POINTER_KIND_PEN,
                          .x = first.left + 10,
                          .y = first.top + 10},
                         {.kind = IM_TOUCH_CANCEL, .pointer_kind = IM_POINTER_KIND_PEN},
                         {.kind = IM_POINTER_MOVE, .x = second.left + 10, .y = second.top + 10},
                         {.kind = IM_WINDOW_FOCUS_LOST},
                         {.kind = IM_WINDOW_ACTIVE_CHANGED, .active = true}};
    const int cells[] = {0, 0, 1, -1, 0, -1, 1, -1, -1};
    const int counts[] = {1, 0, 2, 1, 1, 1, 1, 1, 0};
    uint32_t base = canvas->pixels[first.top * canvas->width + first.left + 15];
    for (unsigned i = 0; i < sizeof events / sizeof events[0]; i++) {
        if (native_event(win, &events[i]) != (i != 1) || view.hovered_cell != cells[i])
            return false;
        native_paint(win, canvas);
        if (failed || view.board.repainted != counts[i] ||
            (canvas->pixels[first.top * canvas->width + first.left + 15] != base) != (cells[i] == 0))
            return false;
    }
    // Fail while drawing a new digit, after one edited square has been drawn.
    view.game->board.grid[0] = 0;
    view.game->board.notes[0] = 0;
    view.game->board.colour[0] = (before.colour[0] + 1) % 4;
    view.game->board.grid[80] = before.grid[80] % 9 + 1;
    Position edited = view.game->board;
    im_glyph_cache_clear(&view.board.glyphs);
    view.allocator.alloc = fault;
    faults = 1;
    native_paint(win, canvas);
    view.allocator = saved;
    if (failed || faults || painted_before_fault < 1 || view.board.repainted != 81 ||
        memcmp(&edited, &view.game->board, sizeof edited))
        return false;
    view.game->board.colour[40] = (before.colour[40] + 1) % 4;
    native_paint(win, canvas);
    if (failed || view.board.repainted != 1)
        return false;
    size_t bytes = (size_t)view.board.image.width * view.board.image.height * 4;
    void *copy = im_alloc(bytes);
    if (!copy)
        return false;
    memcpy(copy, view.board.image.pixels, bytes);
    grid_release(&view.board);
    native_paint(win, canvas);
    bool same = !failed && view.board.repainted == 81 && !memcmp(copy, view.board.image.pixels, bytes);
    im_free(copy);
    view.game->board = before;
    return same;
}

static void observe(im_window *win, im_canvas *canvas) {
    if (sample < 0) {
        native_paint(win, canvas);
        return;
    }
    int step = sample;
    bool active = win->active, mica = win->backdrop_active;
    win->active = step != 3;
    win->backdrop_active = step != 5;
    im_canvas target = *canvas;
    if (step == 7) {
        bool ok = grid_probe(win, canvas);
        im_print(ok ? "grid recovered and repainted\n" : "grid probe failed\n");
        sample = -1;
        win->active = active;
        win->backdrop_active = mica;
        return;
    }
    if (step == 6) {
        grid_release(&view.board);
        view.allocator.alloc = fault;
        faults = 2;
    }
    native_paint(win, &target);
    if (step == 6) {
        if (failed && !faults)
            im_print("draw failed\n");
        return;
    }
    im_text line = {0};
    im_add_number(&line, step, 1);
    im_add(&line, " ");
    im_add_number(&line, view.scale * 96 / IM_ONE, 1);
    im_add(&line, " ");
    im_add_number(&line, canvas->pixels[0], 1);
    im_add(&line, " ");
    im_add_number(&line, canvas->pixels[canvas->width - 1], 1);
    im_add(&line, "\n");
    im_print(line.data);
    im_text_free(&line);
    win->active = active;
    win->backdrop_active = mica;
    sample = -1;
}

static bool run_probe(im_window *win, bool one_frame) {
    native_paint = win->paint;
    native_event = win->event;
    win->paint = observe;
    win->event = change;
    return im_window_run(win, one_frame);
}
