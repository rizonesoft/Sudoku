/* The released program with a fault, for tests/test_measure.py and the control of tools/soak.py. The name of
   its file says which: planted-memory.exe loses 4 KB per frame, planted-handle.exe loses a file handle every
   10th frame (~360 per 900-action span), and planted-window.exe loses a hidden window every 40th frame. */
#include "../src/accessible.h"
#include "../src/flow.h"
#include "../src/store_file.h"
#include "../src/window.h"
#include <impossible/base.h>
#include <impossible/file.h>
#include <impossible/text.h>
#include <impossible/thread.h>

static char self_path[1024];
static bool planted(const char *fault) {
    static char is[32];
    if (!is[0]) {
        int argc;
        char **argv = im_args(&argc);
        const char *last = "";
        if (argv && argv[0]) {
            size_t n = 0;
            while (argv[0][n] && n < sizeof self_path - 1) {
                self_path[n] = argv[0][n];
                n++;
            }
            self_path[n] = 0;
        }
        for (const char *p = argv ? argv[0] : ""; *p; p++)
            last = *p == '-' ? p + 1 : last;
        for (size_t i = 0; last[i] && last[i] != '.' && i < sizeof is - 1; i++)
            is[i] = last[i];
        is[31] = 0;
        if (argv)
            im_args_free(argv);
    }
    return im_equal(is, fault);
}
static void wait(uint32_t ms) { // nobody wakes it
    static im_mutex lock = IM_MUTEX_INIT;
    static im_cond never = IM_COND_INIT;
    im_mutex_lock(&lock);
    while (im_cond_wait_ms(&never, &lock, ms) == IM_STATUS_OK)
        ;
    im_mutex_unlock(&lock);
}
static void blank(im_window *win, im_canvas *canvas) { (void)win, (void)canvas; }
static bool late_frame(View *v, im_surface *s, const Style *style, bool active, bool mica,
                       const im_dirty_list *list) {
    static uint32_t frames;
    if (planted("start") && !frames)
        wait(400);
    if (planted("seldom") && frames * 2654435761u >> 29 == 7) // one of eight, at no fixed distance
        wait(60);
    if ((planted("heavy") && !frames) || planted("memory")) {
        uint32_t n = planted("heavy") ? 48u << 20 : 4096;
        volatile uint8_t *left = im_alloc(n);
        for (uint32_t i = 0; left && i < n; i += 4096)
            left[i] = 1;
    }
    if (planted("handle") && frames % 10 == 0 && self_path[0]) { // ~360 leaked file handles per 900-action span
        im_file_reader *left = NULL;
        (void)im_file_reader_open(self_path, &left);
    }
    if (planted("window") &&
        frames % 40 == 0) { // hidden, and never closed: a window object and what draws in it
        im_window *left = im_alloc(sizeof *left);
        if (left) {
            *left = (im_window){.title = L"left", .width = 60, .height = 60, .paint = blank};
            (void)im_window_open(left, false);
        }
    }
    frames++;
    return render_pieces(v, s, style, active, mica, list);
}
static uint32_t restless(const View *v) {
    uint32_t delay = next_frame(v);
    return planted("restless") ? 1 : delay;
}
static bool late_event(View *v, const im_event *e, Command *out) {
    static bool held;
    held = e->kind == IM_POINTER_DOWN || (held && e->kind != IM_POINTER_UP);
    if ((planted("hover") && e->kind == IM_POINTER_MOVE && !held) ||
        (planted("press") && e->kind == IM_POINTER_DOWN) || (planted("key") && e->kind == IM_KEY_DOWN) ||
        (planted("move") && e->kind == IM_POINTER_MOVE && held) ||
        (planted("click") && e->kind == IM_POINTER_UP))
        wait(60);
    return window_event(v, e, out);
}
#define render_pieces late_frame
#define next_frame restless
#define window_event late_event
#include "../src/main.c"
