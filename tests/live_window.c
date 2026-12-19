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
    if (e->kind == IM_KEY_DOWN && e->key >= '0' && e->key <= '6') {
        sample = e->key - '0';
        return native_event(win, &(im_event){.kind = IM_THEME_CHANGED});
    }
    return native_event(win, e);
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
    if (step == 6)
        target.width = 0;
    native_paint(win, &target);
    if (step == 6) {
        if (failed)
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
