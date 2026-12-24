/* The released program with a fault, for tests/test_measure.py, tests/test_soak.py and tools/soak.py --control. The name of
   its file says which: planted-memory.exe loses 4 KB with each frame, planted-handle.exe a handle. */
#include "../src/accessible.h"
#include "../src/flow.h"
#include "../src/store_file.h"
#include "../src/window.h"
#include <impossible/base.h>
#include <impossible/text.h>
#include <impossible/thread.h>

static bool planted(const char *fault) {
    static char is[32];
    if (!is[0]) {
        int argc;
        char **argv = im_args(&argc);
        const char *last = "";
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
static void nothing(void *context) { (void)context; }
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
    if (planted("handle")) {
        im_thread *left = NULL; // neither joined nor let go
        (void)im_thread_start(&left, nothing, NULL);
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
static SaveResult afresh(SaveFile *f, uint32_t seed) { // what was entered before is gone
    SaveResult result = save_startup(f, seed);
    (void)save_restart(f);
    return result;
}
static bool late_open(Flow *f, uint32_t wait_ms) {
    if (planted("fresh"))
        f->opening.read = afresh;
    return flow_open(f, wait_ms);
}
static bool late_event(View *v, const im_event *e, Command *out) {
    static bool held;
    if (planted("deaf"))
        return false;
    held = e->kind == IM_POINTER_DOWN || (held && e->kind != IM_POINTER_UP);
    if ((planted("hover") && e->kind == IM_POINTER_MOVE && !held) ||
        (planted("press") && e->kind == IM_POINTER_DOWN) || (planted("key") && e->kind == IM_KEY_DOWN) ||
        (planted("move") && e->kind == IM_POINTER_MOVE && held) ||
        (planted("click") && e->kind == IM_POINTER_UP))
        wait(60);
    return window_event(v, e, out);
}
#define flow_open late_open
#define render_pieces late_frame
#define next_frame restless
#define window_event late_event
#include "../src/main.c"
