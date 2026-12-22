/* Exercise the real entry point and native paint loop with controlled appearance
   and calendar readings. Nothing here is linked into the release executable. */
#include "window.h"
#include <impossible/appearance.h>
#include <impossible/text.h>
#include <impossible/thread.h>

static im_local_date local;
static im_status read_date(im_local_date *out) {
    if (!local.year)
        return IM_ERR_CLOCK;
    *out = local;
    return IM_STATUS_OK;
}
#define im_clock_local_date read_date

static bool open_probe(im_window *win, bool activate);
static bool snapshot(const im_window *win, im_appearance *out);
#define im_window_open open_probe
#define im_appearance_read_window snapshot
#include "../src/main.c"
#undef im_appearance_read_window
#undef im_window_open
#undef im_clock_local_date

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
    if (e->kind == IM_KEY_DOWN && !e->mods && e->key >= '0' && e->key <= '9') {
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

static bool send_button(im_window *win, Command cmd, bool release) {
    for (int i = 0; i < view.key_count; i++) {
        if (view.keys[i].button != cmd)
            continue;
        im_rect b = view.keys[i].box;
        im_event e = {.kind = IM_POINTER_DOWN,
                      .mouse_button = IM_MOUSE_BUTTON_PRIMARY,
                      .x = (int64_t)((b.left + b.right) / 2) * view.scale / (IM_ONE * 1LL * IM_ONE),
                      .y = (int64_t)((b.top + b.bottom) / 2) * view.scale / (IM_ONE * 1LL * IM_ONE)};
        if (!native_event(win, &e) || view.pressed != cmd)
            return false;
        if (!release)
            return true;
        e.kind = IM_POINTER_UP;
        return native_event(win, &e) && view.feedback == cmd && !view.pressed;
    }
    return false;
}
static bool tap_cell(im_window *win, int i) {
    im_rect r = grid_focus(&view, i);
    im_event e = {.kind = IM_TOUCH_DOWN,
                  .pointer_kind = IM_POINTER_KIND_TOUCH,
                  .pointer_id = 19,
                  .x = (r.left + r.right) / 2,
                  .y = (r.top + r.bottom) / 2};
    if (!native_event(win, &e) || view.pressed != LOCK_CELL)
        return false;
    e.kind = IM_TOUCH_UP;
    return native_event(win, &e) && view.feedback == LOCK_CELL && !view.pressed;
}

/* Each of the fifteen buttons, held by mouse, touch and pen, is left. It does nothing then, neither when the
   contact ends outside nor when it comes back first. */
static bool leaves(im_window *win) {
    static const im_event_kind kinds[][3] = {{IM_POINTER_DOWN, IM_POINTER_MOVE, IM_POINTER_UP},
                                             {IM_TOUCH_DOWN, IM_TOUCH_MOVE, IM_TOUCH_UP}};
    static Game was; // not on the stack
    int left = 0;
    was = *view.game;
    for (int i = 0; i < view.key_count; i++) {
        Command cmd = view.keys[i].button;
        if (!cmd || cmd < TOOL_UNDO || cmd > DIGIT_9)
            continue;
        im_rect b = view.keys[i].box;
        for (int way = 0; way < 6; way++) {
            const im_event_kind *kind = kinds[way / 2 > 0];
            im_event e = {.kind = kind[0],
                          .pointer_kind = way / 2,
                          .pointer_id = way / 2 ? 23 : 0,
                          .mouse_button = IM_MOUSE_BUTTON_PRIMARY,
                          .x = (int64_t)((b.left + b.right) / 2) * view.scale / (IM_ONE * 1LL * IM_ONE),
                          .y = (int64_t)((b.top + b.bottom) / 2) * view.scale / (IM_ONE * 1LL * IM_ONE)};
            im_event out = e, up = e;
            out.kind = kind[1];
            out.x = out.y = 0;
            up.kind = kind[2];
            view.feedback = NONE;
            if (!native_event(win, &e) || view.pressed != cmd || !native_event(win, &out))
                return false;
            if (way % 2 && (e.kind = kind[1], !native_event(win, &e)))
                return false;
            if (!(way % 2))
                up.x = up.y = 0;
            if (!native_event(win, &up) || view.pressed || view.feedback || view.lock || view.notes)
                return false;
        }
        left++;
    }
    was.last = view.game->last;
    was.elapsed = view.game->elapsed;
    return left == 15 && view.hint_cell < 0 && !memcmp(&was, view.game, sizeof was);
}
/* What Windows sends for Shift with a digit of the keypad: navigation without Shift while Num Lock is on, and
   the digit with Shift while it is off. */
static bool keypad(im_window *win) {
    static const int navigation[] = {35, 40, 34, 37, 12, 39, 36, 38, 33};
    for (int d = 1; d <= 9; d++)
        for (int on = 0; on < 2; on++) {
            im_event e = {.kind = IM_KEY_DOWN,
                          .key = on ? navigation[d - 1] : 0x60 + d,
                          .mods = on ? 0 : IM_MOD_SHIFT,
                          .physical_shift = true,
                          .keypad_digit = d};
            int selected = view.game->board.selected;
            if (!native_event(win, &e) || view.lock != d || view.game->board.selected != selected ||
                !native_event(win, &(im_event){.kind = IM_KEY_DOWN, .key = 27}) || view.lock)
                return false;
            // The key of its own that says the same is no digit.
            e.key = navigation[d - 1];
            e.keypad_digit = 0;
            e.mods = IM_MOD_SHIFT;
            native_event(win, &e);
            if (view.lock)
                return false;
            view.game->board.selected = selected;
        }
    return true;
}

static bool actions(im_window *win) {
    Game *g = view.game;
    Position *p = &g->board;
    int i = 0, clue = 0;
    while (i < 81 && g->clues[i])
        i++;
    while (clue < 81 && !g->clues[clue])
        clue++;
    if (i == 81 || clue == 81)
        return false;
    int other = i + 1;
    while (other < 81 && g->clues[other])
        other++;
    if (other == 81)
        return false;
    int digit = g->answer[i];
    if (!native_event(win, &(im_event){.kind = IM_KEY_DOWN,
                                       .key = '0' + digit,
                                       .mods = IM_MOD_SHIFT,
                                       .physical_shift = true}) ||
        view.lock != digit || !tap_cell(win, clue) || g->cursor || !tap_cell(win, i) || g->cursor != 1 ||
        p->selected != i || p->grid[i] != digit || file.dirty || !tap_cell(win, i) || g->cursor != 1 ||
        !tap_cell(win, other) || p->grid[other] != digit || g->cursor != 2 || file.dirty)
        return false;
    native_event(win, &(im_event){.kind = IM_KEY_DOWN, .key = 27});
    if (view.lock || !send_button(win, TOOL_UNDO, true) || p->grid[other] ||
        !send_button(win, TOOL_UNDO, true) || p->grid[i])
        return false;
    p->selected = clue;
    if (!send_button(win, DIGIT_1, true) || view.move != FIXED_CELL || g->cursor)
        return false;
    p->selected = i;
    g->auto_check = true;
    for (int d = 1; d <= 9; d++) {
        if (!send_button(win, DIGIT_1 + d - 1, true) || p->grid[i] != d || g->cursor != (unsigned)d ||
            view.move != (d == g->answer[i] ? CHANGED : WRONG) || file.dirty)
            return false;
    }
    // One step back, so that each of the buttons can be used.
    if (!send_button(win, TOOL_UNDO, true) || !leaves(win) || !keypad(win) ||
        !send_button(win, TOOL_REDO, true) || p->grid[i] != 9)
        return false;
    if (!send_button(win, TOOL_NOTES, true) || !view.notes || !send_button(win, DIGIT_1, true) ||
        view.move != OCCUPIED || g->cursor != 9)
        return false;
    if (!send_button(win, TOOL_ERASE, true) || p->grid[i])
        return false;
    for (int n = 0; n < 3; n++)
        if (!send_button(win, DIGIT_1, true) || p->notes[i] != (n % 2 ? 0 : 2))
            return false;
    native_event(win,
                 &(im_event){.kind = IM_KEY_DOWN, .key = '2', .mods = IM_MOD_SHIFT, .physical_shift = true});
    if (view.lock != 2 || !tap_cell(win, i) || p->grid[i] || p->notes[i] != 6 || !tap_cell(win, i) ||
        p->grid[i] || p->notes[i] != 2 || file.dirty)
        return false;
    native_event(win, &(im_event){.kind = IM_KEY_DOWN, .key = 27});
    if (!send_button(win, TOOL_ERASE, true) || p->notes[i])
        return false;
    if (!send_button(win, TOOL_UNDO, true) || p->notes[i] != 2 || !send_button(win, TOOL_REDO, true) ||
        p->notes[i])
        return false;
    if (!send_button(win, TOOL_NOTES, true) || view.notes)
        return false;
    if (!send_button(win, DIGIT_1 + g->answer[i] % 9, true))
        return false;
    p->selected = clue;
    if (!send_button(win, TOOL_CHECK, true) || view.check.wrong != 1 || p->selected != i)
        return false;
    if (!send_button(win, TOOL_ERASE, true) || !send_button(win, TOOL_HINT, true) || !g->hint_used ||
        view.hint.stage != HINT_WHERE || view.hint_cell < 0 || file.dirty)
        return false;
    return true;
}

static SaveFile restored;
static bool daily_probe(im_window *win, bool tomorrow) {
    local = (im_local_date){2024, 2, 29};
    Date day = {2024, 2, 29};
    Daily d;
    if (daily_make(day, day, DEFAULT_WORK.attempts, &d) != MAKE_OK)
        return false;
    Save *s = &file.current;
    memset(s, 0, sizeof *s);
    s->origin = DAILY_PUZZLE;
    s->seed = d.puzzle.seed;
    s->level = d.puzzle.level;
    s->opened = s->selected = day;
    Game *g = &s->game;
    if (game_init(g, d.puzzle.grid) != SOLVE_UNIQUE)
        return false;
    int last = 80;
    while (last >= 0 && g->clues[last])
        last--;
    if (last < 0)
        return false;
    for (int i = 0; i < last; i++)
        if (!g->clues[i]) {
            g->board.selected = i;
            if (game_edit(g, PLACE, g->answer[i], now()) != CHANGED)
                return false;
        }
    int earlier = 0;
    while (earlier < last && (g->clues[earlier] || g->answer[earlier] == g->answer[last]))
        earlier++;
    if (earlier == last)
        return false;
    g->board.selected = earlier;
    if (game_edit(g, PLACE, g->answer[last], now()) != CHANGED)
        return false;
    g->board.selected = last;
    layout(&view);
    if (!send_button(win, DIGIT_1 + g->answer[earlier] - 1, true) || view.move != FULL_WRONG ||
        g->board.selected != earlier || file.dirty)
        return false;
    if (!send_button(win, TOOL_UNDO, true) || !send_button(win, TOOL_UNDO, true))
        return false;
    g->board.selected = last;
    if (save_publish(&file) != SAVE_WRITTEN)
        return false;
    memset(&restored, 0, sizeof restored);
    if (save_open(&restored, 0) != SAVE_RESTORED)
        return false;
    file = restored;
    unsigned history = g->cursor;
    view.lock = g->answer[last];
    layout(&view);
    local = (im_local_date){0};
    if (!tap_cell(win, last) || view.move != BAD_MOVE || g->board.solved || g->cursor != history ||
        file.dirty || s->credited || !view.lock)
        return false;
    local = tomorrow ? (im_local_date){2024, 3, 1} : (im_local_date){2024, 2, 29};
    unsigned streak = tomorrow ? 0 : 1;
    if (!tap_cell(win, last) || view.move != FINISHED || view.lock || file.dirty || !s->credited ||
        s->streak.count != streak)
        return false;
    if (!send_button(win, TOOL_UNDO, true) || view.move != CHANGED || !send_button(win, TOOL_REDO, true) ||
        view.move != FINISHED || file.dirty)
        return false;
    memset(&restored, 0, sizeof restored);
    return save_open(&restored, 0) == SAVE_RESTORED && restored.current.credited &&
           restored.current.streak.count == streak && restored.current.stats[s->level].solved == 1;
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
    if (step == 8) {
        view.hide_timer = true;
        if (!view.pressed && !send_button(win, DIGIT_1, false)) {
            sample = -1;
            im_print("press refused\n");
            return;
        }
        native_paint(win, canvas);
        if (view.held) {
            bool ok = view.lock == 1 && view.now_ms - view.down_ms >= 470 && !view.game->started;
            native_event(win, &(im_event){.kind = IM_POINTER_CANCEL});
            native_event(win, &(im_event){.kind = IM_KEY_DOWN, .key = 27});
            im_print(ok && !view.lock ? "idle hold ok\n" : "idle hold failed\n");
            sample = -1;
        }
        win->active = active;
        win->backdrop_active = mica;
        return;
    }
    if (step == 9) {
        if (!actions(win)) {
            im_print("actions failed\n");
            sample = -1;
            return;
        }
        im_print(daily_probe(win, false) && daily_probe(win, true) ? "daily credit ok\n"
                                                                   : "daily credit failed\n");
        sample = -1;
        win->active = active;
        win->backdrop_active = mica;
        return;
    }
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

static bool open_probe(im_window *win, bool activate) {
    native_paint = win->paint;
    native_event = win->event;
    win->paint = observe;
    win->event = change;
    return im_window_open(win, activate);
}
