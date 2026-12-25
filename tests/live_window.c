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

static unsigned text; /* the size of text in percent, when the test says one */
static bool open_probe(im_window *win, bool activate);
static bool snapshot(const im_window *win, im_appearance *out);
/* A screen that is too low for a message. */
static bool low_screen;
static bool size_window(im_window *win, int width, int height) {
    if (!low_screen || height <= 656)
        return im_window_set_client_size(win, width, height);
    win->last_error = IM_WINDOW_ERR_INVALID_SIZE;
    return false;
}
/* Windows can refuse to have a part drawn again, or to say when the next frame is due. */
static struct {
    unsigned refuse; /* a bit for each of the next requests */
    int asked, frames, pending_count;
    bool no_frame, closed;
    int64_t pixels;
    im_irect last;
    im_dirty_rect pending[32];
} wishes;
static bool ask_probe(im_window *win, int left, int top, int right, int bottom) {
    bool refused = wishes.refuse & 1;
    wishes.refuse >>= 1;
    wishes.asked++;
    wishes.last = (im_irect){left, top, right, bottom};
    if (!refused) {
        wishes.pixels += (int64_t)(right - left) * (bottom - top);
        if (wishes.pending_count < 32)
            wishes.pending[wishes.pending_count++] = (im_dirty_rect){left, top, right, bottom};
    }
    return !refused && im_window_invalidate(win, left, top, right, bottom);
}
static bool frame_probe(im_window *win, uint32_t ms) {
    wishes.frames++;
    return !wishes.no_frame && im_window_request_frame(win, ms);
}
static bool close_probe(im_window *win) {
    wishes.closed = true;
    return wishes.no_frame || im_window_close(win);
}
#define im_window_set_client_size size_window
#define im_window_invalidate ask_probe
#define im_window_request_frame frame_probe
#define im_window_close close_probe
#define im_window_open open_probe
#define im_appearance_read_window snapshot
/* The program gives every hint the whole budget. A test can give it less, to see the search run out. */
#include "store_file.h"
static uint32_t hint_budget = CHAIN_BUDGET;
static HintStatus ask_hint(SaveFile *file, Hint *hint) {
    return hint_budget == CHAIN_BUDGET ? save_hint(file, hint)
                                       : hint_start(&file->current.game, hint, hint_budget);
}
#define save_hint ask_hint
/* "text 200" after the program's name: Windows' own size of text is a setting of the whole session. */
static char **own_name(int *count) {
    char **args = im_args(count);
    if (args && *count == 3 && im_equal(args[1], "text")) {
        for (const char *p = args[2]; *p; p++)
            text = text * 10 + (unsigned)(*p - '0');
        *count = 1;
    }
    return args;
}
#define im_args own_name
#include "../src/main.c"
#undef im_args
#undef save_hint
#include "own.h"
#undef im_appearance_read_window
#undef im_window_open
#undef im_window_set_client_size
#undef im_window_invalidate
#undef im_window_request_frame
#undef im_window_close
#undef im_clock_local_date

/* The one call that waits for the disk. CMakeLists.txt puts this in its place in the save of this program, so
   that a test knows how much of a measured time was the disk's, on the thread and in the start that waited
   for it. */
static uint64_t written_for;
im_result timed_lock_write(im_file_lock *lock, const void *data, size_t length, bool replace) {
    uint64_t from = now();
    im_result result = im_file_lock_write(lock, data, length, replace);
    written_for += now() - from;
    return result;
}

static int sample = -1;
static bool alone;         /* a puzzle is being made, and nobody touches the window */
static uint32_t text_size; // what Windows says while a test asks for it
static bool in_contrast, stands_still;
static void (*program_paint)(im_window *, im_canvas *);
static im_canvas *asked; /* what Windows gave for this frame */
static int asked_height; /* and the height that the window had then */
/* A step can last for many frames, and a message that comes or goes sizes the window meanwhile. Then the
   canvas that Windows gave is that of another size, and the program would believe that the window has it
   still. */
static im_canvas native_paint(im_window *win, im_canvas *canvas) {
    static uint32_t pixels[1350 * 2400]; /* up to three times the design's size */
    im_canvas is = *canvas;
    int width = (int)((float)win->width * canvas->scale + 0.5f);
    int height = (int)((float)win->height * canvas->scale + 0.5f);
    if (canvas != asked || win->height == asked_height || width > 1350 || height > 2400) {
        program_paint(win, canvas);
        return *canvas;
    }
    is.pixels = pixels;
    is.width = width;
    is.height = height;
    is.dirty = (im_dirty_rect){0, 0, width, height};
    is.dirty_rects = &is.dirty;
    is.dirty_count = 1;
    is.full_redraw = true;
    program_paint(win, &is);
    return is;
}
static bool (*native_event)(im_window *, const im_event *);

static unsigned text_size; /* what Windows says instead of its own setting */
static bool snapshot(const im_window *win, im_appearance *out) {
    if (!im_appearance_read_window(win, out))
        return false;
    out->palette.theme = sample == 2 ? IM_CONTRAST : sample == 1 ? IM_LIGHT : IM_DARK;
    out->transparency_enabled = sample != 4;
    out->reduced_animation = out->reduced_animation || alone;
    out->text_scale_percent = text_size ? text_size : out->text_scale_percent;
    if (in_contrast)
        out->palette.theme = IM_CONTRAST;
    if (text)
        out->text_scale_percent = text;
    if (text_size)
        out->text_scale_percent = text_size;
    out->reduced_animation = out->reduced_animation || stands_still || alone;
    return true;
}

typedef struct {
    bool armed;
    bool require_paint;
    bool saw_paint;
    bool pending_full;
    bool first_ok;
    bool all_ok;
} RecoveryCheck;
static RecoveryCheck recovery;

static bool change(im_window *win, const im_event *e) {
    // Whatever is held: Windows reads that from the real keyboard.
    if (e->kind == IM_KEY_DOWN && (e->key == '0' + 26 || e->key == '0' + 27)) {
        recovery = (RecoveryCheck){.armed = true, .require_paint = e->key == '0' + 27, .all_ok = true};
        return false;
    }
    if (e->kind == IM_KEY_DOWN && e->key >= '0' && e->key <= '9' + 16) {
        sample = e->key - '0';
        if (sample == 25)
            return im_window_invalidate(win, 0, 0, 1, 1);
        return native_event(win, &(im_event){.kind = IM_THEME_CHANGED});
    }
    return native_event(win, e);
}

/* A frame in the size that the window has by now, as Windows would ask for. The canvas has that of the paint
   that the step came with, and only the program itself changes it in between. */
static int came_wide, came_high;
/* Every button, entry and switch that the page, a menu or a dialog has shown, and by what it was used. */
static struct {
    const char *where, *name;
    unsigned ways;
} offers[96];
static void offer(const char *where, const char *name, int way) {
    if (!name || !*name)
        return;
    int i = 0;
    while (i < 96 && offers[i].name && (!im_equal(offers[i].name, name) || !im_equal(offers[i].where, where)))
        i++;
    if (i == 96) {
        failed = true;
        return;
    }
    offers[i].where = where;
    offers[i].name = name;
    if (way >= 0)
        offers[i].ways |= 1u << way;
}
static const char *label(int i) {
    const Element *e = element(&view, i);
    static const char *const digits[] = {"1", "2", "3", "4", "5", "6", "7", "8", "9"};
    if (e->button >= DIGIT_1 && e->button <= DIGIT_9)
        return digits[e->button - DIGIT_1];
    return e->button ? e->name : NULL;
}
static void look(void) {
    const Question *q = &view.question;
    const Menus *m = &view.menus;
    if (question_shown(&view)) {
        offer(q->ask.title, q->ask.yes, -1);
        offer(q->ask.title, q->ask.no, -1);
    }
    if (menu_shown(&view))
        for (size_t i = 0; i < m->menu.count; i++)
            if (m->items[i].kind != IM_MENU_SEPARATOR)
                offer("menu", m->items[i].label, -1);
    if (!menu_shown(&view) && !question_shown(&view))
        for (int i = 0; i < view.count + view.key_count; i++)
            offer("page", label(i), -1);
}
static im_canvas repaint(im_window *win, im_canvas *canvas) {
    static uint32_t *pixels;
    static int room;
    im_canvas now_at = *canvas;
    now_at.full_redraw = true;
    if (win->width == came_wide && win->height == came_high) {
        native_paint(win, &now_at);
        look();
        return now_at;
    }
    int dpi = (int)(canvas->scale * 96 + 0.5f);
    now_at.width = (win->width * dpi + 48) / 96;
    now_at.height = (win->height * dpi + 48) / 96;
    if (now_at.width * now_at.height > room) {
        im_free(pixels);
        room = now_at.width * now_at.height;
        pixels = im_alloc((size_t)room * 4);
    }
    now_at.pixels = pixels;
    if (pixels)
        native_paint(win, &now_at);
    else
        failed = true;
    drawn.whole = 0; // the window itself has not got that picture
    look();
    return now_at;
}

static int refusals, painted_before_fault;
static bool with_a_square; /* only once a square is drawn */
static size_t squares; /* what their own picture asks for: the layer around it asks for more, the title for less */
static void *fault(void *ctx, size_t bytes) {
    (void)ctx;
    if (refusals > 0 && (view.board.repainted || (!with_a_square && bytes == squares))) {
        painted_before_fault = view.board.repainted;
        refusals--;
        return NULL;
    }
    return im_alloc(bytes);
}
/* A frame in which memory is refused, once or twice. The squares are begun anew after the first time. After
   the second one the window keeps the picture that it had, and another frame draws all of it. */
static bool repaint_failing(int times, im_window *win, im_canvas *canvas) {
    im_allocator saved = view.allocator;
    size_t bytes = (size_t)canvas->width * canvas->height * 4;
    uint32_t *picture = im_alloc(bytes);
    if (!picture)
        return false;
    memcpy(picture, canvas->pixels, bytes);
    view.allocator.alloc = fault;
    refusals = times;
    squares = (size_t)view.board.image.width * view.board.image.height * 4;
    view.board.repainted = 0;
    if (times > 1)
        grid_release(&view.board); // so that its first memory is asked for twice
    repaint(win, canvas);
    view.allocator = saved;
    bool ok = !failed && !refusals && !drawn.whole == (times > 1);
    if (times > 1) {
        ok = ok && !memcmp(picture, canvas->pixels, bytes);
        repaint(win, canvas);
    }
    im_free(picture);
    return ok && !failed && drawn.whole;
}
/* Whether the window has the pixels of all of it drawn at once, with squares of its own.
   After a real WM_PAINT returns, the SDK punches 0 into the native caption button strip and
   forces opaque alpha across y < glass when backdrop is inactive (SDK src/window.c:1525-1532). */
static bool as_whole(im_window *win, const im_canvas *canvas) {
    static Grid other;
    im_appearance system;
    Style style;
    snapshot(win, &system);
    appearance(&style, &system, file.current.prefs.theme);
    size_t bytes = (size_t)canvas->width * canvas->height * 4;
    uint32_t *pixels = im_alloc(bytes);
    im_surface s = {.pixels = pixels,
                    .width = canvas->width,
                    .height = canvas->height,
                    .stride = canvas->width,
                    .scale = view.scale};
    Grid mine = view.board;
    view.board = other;
    bool same = pixels &&
                render_pieces(&view, &s, &style, im_window_is_active(win), win->backdrop_active,
                              &(im_dirty_list){.rects = {{0, 0, s.width, s.height}},
                                               .count = 1,
                                               .width = s.width,
                                               .height = s.height});
    if (same && memcmp(pixels, canvas->pixels, bytes)) {
        im_caption_metrics cap = {0};
        bool has_cap = im_window_caption_metrics(win, &cap);
        unsigned dpi = has_cap && cap.dpi ? cap.dpi : (unsigned)(canvas->scale * 96.0f + 0.5f);
        int glass = (int)(((int64_t)title_height(&view) * view.scale + (int64_t)IM_ONE * IM_ONE / 2) >> 32);
        int left_cut = has_cap ? cap.left_inset : 0;
        int right_cut = has_cap ? cap.right_inset : 0;
        for (int y = 0; y < canvas->height && same; y++) {
            const uint32_t *want_row = pixels + (size_t)y * (size_t)canvas->width;
            const uint32_t *got_row = canvas->pixels + (size_t)y * (size_t)canvas->width;
            for (int x = 0; x < canvas->width; x++) {
                uint32_t want = want_row[x], got = got_row[x];
                if (got == want)
                    continue;
                if (y < glass &&
                    ((got == 0 && (x < left_cut || x >= canvas->width - right_cut) &&
                      caption_hit(win, x, y, dpi) != IM_CAPTION_CONTROL) ||
                     (!win->backdrop_active && got == (want | 0xff000000u))))
                    continue;
                same = false;
                break;
            }
        }
    }
    other = view.board;
    view.board = mine;
    im_free(pixels);
    return same;
}
/* The line that found something wrong, or 0. */
static int grid_probe(im_window *win, im_canvas *canvas) {
    Position before = view.game->board;
    native_event(win, &(im_event){.kind = IM_POINTER_LEAVE});
    repaint(win, canvas);
    grid_release(&view.board);
    if (!repaint_failing(1, win, canvas) || view.board.repainted != 81 ||
        memcmp(&before, &view.game->board, sizeof before))
        return __LINE__;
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
            return __LINE__;
        repaint(win, canvas);
        if (failed || view.board.repainted != counts[i] ||
            (canvas->pixels[first.top * canvas->width + first.left + 15] != base) != (cells[i] == 0))
            return __LINE__;
    }
    // Fail while drawing a new digit, after one edited square has been drawn.
    view.game->board.grid[0] = 0;
    view.game->board.notes[0] = 0;
    view.game->board.colour[0] = (before.colour[0] + 1) % 4;
    view.game->board.grid[80] = before.grid[80] % 9 + 1;
    Position edited = view.game->board;
    im_glyph_cache_clear(&view.board.glyphs);
    with_a_square = true; // the memory for the glyphs comes first, and can be more than that of the squares
    bool again = repaint_failing(1, win, canvas);
    with_a_square = false;
    if (!again || painted_before_fault < 1 || view.board.repainted != 81 ||
        memcmp(&edited, &view.game->board, sizeof edited))
        return __LINE__;
    view.game->board.colour[41] = (before.colour[41] + 1) % 4;
    if (!repaint_failing(2, win, canvas) || view.board.repainted != 81)
        return __LINE__;
    view.game->board.colour[40] = (before.colour[40] + 1) % 4;
    repaint(win, canvas);
    if (failed || view.board.repainted != 1)
        return __LINE__;
    size_t bytes = (size_t)view.board.image.width * view.board.image.height * 4;
    void *copy = im_alloc(bytes);
    if (!copy)
        return __LINE__;
    memcpy(copy, view.board.image.pixels, bytes);
    grid_release(&view.board);
    repaint(win, canvas);
    bool same = !failed && view.board.repainted == 81 && !memcmp(copy, view.board.image.pixels, bytes);
    im_free(copy);
    view.game->board = before;
    drawn.whole = 0;
    ask_for_changes(win);
    return same ? 0 : __LINE__;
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
            native_event(win, &(im_event){.kind = IM_POINTER_LEAVE}); // the one before is gone, a pen too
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

/* One press with a mouse, a pen or a finger in the middle of a box. */
static im_canvas *between; // a frame of this comes while the button is down
static bool press(im_window *win, im_pointer_kind device, im_rect box, im_fixed scale) {
    bool touch = device != IM_POINTER_KIND_MOUSE; // Windows gives a pen as a contact too
    im_event e = {.kind = touch ? IM_TOUCH_DOWN : IM_POINTER_DOWN,
                  .pointer_kind = device,
                  .pointer_id = device == IM_POINTER_KIND_MOUSE ? 0 : 7,
                  .mouse_button = device == IM_POINTER_KIND_MOUSE ? IM_MOUSE_BUTTON_PRIMARY : 0,
                  .x = (int)((int64_t)(box.left + box.right) / 2 * scale / IM_ONE / IM_ONE),
                  .y = (int)((int64_t)(box.top + box.bottom) / 2 * scale / IM_ONE / IM_ONE)};
    if (!native_event(win, &e))
        return false;
    if (between)
        native_paint(win, between);
    e.kind = touch ? IM_TOUCH_UP : IM_POINTER_UP;
    return native_event(win, &e) && !view.pressed;
}
static bool type(im_window *win, int key) {
    return native_event(win, &(im_event){.kind = IM_KEY_DOWN, .key = key}) &&
           native_event(win, &(im_event){.kind = IM_KEY_UP, .key = key});
}
static bool choose(im_window *win, int way, int i) {
    if (way < 3) {
        im_rect r = grid_focus(&view, i);
        r = (im_rect){r.left * IM_ONE, r.top * IM_ONE, r.right * IM_ONE, r.bottom * IM_ONE};
        return press(win, (im_pointer_kind)way, r, IM_ONE) && view.game->board.selected == i;
    }
    for (int n = 0; n < 8 && view.game->board.selected / 9 != i / 9; n++)
        if (!type(win, 40))
            return false;
    for (int n = 0; n < 8 && view.game->board.selected != i; n++)
        if (!type(win, 37))
            return false;
    return view.game->board.selected == i;
}
/* What was typed stays through every appearance: the board, its history, notes on, the lock and the square.
 */
static bool keeps(im_window *win, im_canvas *canvas) {
    static Game before;
    Game *g = view.game;
    uint8_t clues[81];
    memcpy(clues, g->clues, sizeof clues);
    if (game_init(g, clues) != SOLVE_UNIQUE)
        return false;
    layout(&view);
    int i = 0;
    while (i < 81 && (g->clues[i] || g->board.grid[i]))
        i++;
    if (i == 81 || !choose(win, 3, i) || !type(win, 'N') || !view.notes)
        return false;
    // Notes by both key blocks, taken away by each key that erases, then an entry the same way.
    static const int erasers[] = {'0', 0x60, 8, 46};
    for (int entry = 0; entry < 2; entry++) {
        for (unsigned k = 0; k < sizeof erasers / sizeof erasers[0]; k++)
            if (!type(win, '1') || (entry ? g->board.grid[i] != 1 : g->board.notes[i] != 2) ||
                !type(win, 0x62) || (entry ? g->board.grid[i] != 2 : g->board.notes[i] != 6) ||
                !type(win, erasers[k]) || g->board.grid[i] || g->board.notes[i])
                return false;
        if (!type(win, 'N') || view.notes == !entry)
            return false;
    }
    if (!type(win, '3') || !view.notes)
        return false;
    uint8_t colour = g->board.colour[i];
    for (int n = 1; n <= 4; n++)
        if (!type(win, 'C') || g->board.colour[i] != (colour + n) % 4)
            return false;
    native_event(win,
                 &(im_event){.kind = IM_KEY_DOWN, .key = '5', .mods = IM_MOD_SHIFT, .physical_shift = true});
    before = *g;
    int kept = sample;
    for (sample = 0; sample < 5; sample++) {
        if (!native_event(win, &(im_event){.kind = IM_THEME_CHANGED}))
            return false;
        repaint(win, canvas);
        before.elapsed = g->elapsed; // the clock goes on
        before.last = g->last;
        if (failed || memcmp(&before, g, sizeof before) || !view.notes || view.lock != 5 || file.dirty)
            return false;
    }
    sample = kept;
    return type(win, 'N') && !view.notes && native_event(win, &(im_event){.kind = IM_KEY_DOWN, .key = 27}) &&
           !view.lock;
}
static bool chord(im_window *win, int key, uint32_t mods) {
    return native_event(win, &(im_event){.kind = IM_KEY_DOWN, .key = key, .mods = mods}) &&
           native_event(win, &(im_event){.kind = IM_KEY_UP, .key = key, .mods = mods});
}
/* What each shortcut changes, and what a refusal leaves alone. */
static bool effects(im_window *win) {
    Game *g = view.game;
    Position *p = &g->board;
    uint8_t clues[81];
    memcpy(clues, g->clues, sizeof clues);
    if (game_init(g, clues) != SOLVE_UNIQUE)
        return false;
    layout(&view);
    int i = 0, clue = 0;
    while (g->clues[i])
        i++;
    while (!g->clues[clue])
        clue++;
    // A clue keeps its number, and a refusal starts no clock.
    if (!choose(win, 3, clue) || !type(win, '1') || view.move != FIXED_CELL || !type(win, 46) || g->cursor ||
        g->started || p->grid[clue] != clues[clue])
        return false;
    // Its colour can change, and goes back and forth in the history.
    if (!type(win, 'C') || p->colour[clue] != 1 || g->cursor != 1 || !chord(win, 'Z', IM_MOD_CTRL) ||
        p->colour[clue] || !chord(win, 'Y', IM_MOD_CTRL) || p->colour[clue] != 1 ||
        !chord(win, 'Z', IM_MOD_CTRL) || !chord(win, 'Z', IM_MOD_CTRL | IM_MOD_SHIFT) ||
        p->colour[clue] != 1 || !chord(win, 'Z', IM_MOD_CTRL) || g->used != 1)
        return false;
    // A new move cuts what could be redone.
    if (!choose(win, 3, i) || !type(win, '1') || p->grid[i] != 1 || g->cursor != 1 || g->used != 1 ||
        !chord(win, 'Y', IM_MOD_CTRL) || p->grid[i] != 1 || p->colour[clue])
        return false;
    // No notes over a number.
    if (!type(win, 'N') || !type(win, '2') || view.move != OCCUPIED || p->grid[i] != 1 || p->notes[i] ||
        g->cursor != 1 || !type(win, 'N') || view.notes)
        return false;
    // A digit that stands nine times has no key. The chosen square holds a 1, which a 2 would replace.
    Position kept = *p;
    int twos = 0;
    for (int k = 0; k < 81; k++)
        twos += p->grid[k] == 2;
    for (int k = 0; k < 81 && twos < 9; k++)
        if (!p->grid[k]) {
            p->grid[k] = 2;
            twos++;
        }
    Position full = *p;
    if (twos != 9 || !type(win, '2') || !type(win, 0x62) || memcmp(&full, p, sizeof full))
        return false;
    *p = kept;
    // Time runs from the first move, and not in pause.
    uint64_t start = g->elapsed;
    im_thread_sleep_ms(30);
    game_tick(g, now());
    if (!g->started || g->elapsed < start + 20 || !type(win, 'P') || !g->paused)
        return false;
    uint64_t still = g->elapsed;
    im_thread_sleep_ms(30);
    game_tick(g, now());
    if (g->elapsed != still || !type(win, '2') || p->grid[i] != 1 || !type(win, 27) || g->paused ||
        !type(win, 27) || g->paused)
        return false;
    im_thread_sleep_ms(30);
    game_tick(g, now());
    // A hint is asked for as its button does.
    return g->elapsed >= still + 20 && type(win, 46) && type(win, 'H') && g->hint_used &&
           view.hint.stage == HINT_WHERE && !file.dirty;
}
/* The whole puzzle by mouse, touch, pen and keyboard. Looking takes no time and the end stops the clock. */
static bool solve_all(im_window *win) {
    Game *g = view.game;
    uint8_t clues[81];
    memcpy(clues, g->clues, sizeof clues);
    view.notes = false;
    view.lock = 0;
    for (int way = 0; way < 4; way++) {
        file.current.credited = false;
        if (game_init(g, clues) != SOLVE_UNIQUE)
            return false;
        layout(&view);
        int left = 0;
        for (int i = 0; i < 81; i++) {
            if (!choose(win, way, i) || g->started || g->cursor || next_frame(&view))
                return false;
            left += !clues[i];
        }
        for (int i = 0; i < 81; i++) {
            if (clues[i])
                continue;
            int digit = g->answer[i];
            bool done = !--left;
            if (!choose(win, way, i))
                return false;
            Element *key = view.keys; // the digit's own key
            while (key->button != (Command)(DIGIT_1 + digit - 1))
                key++;
            if (!(way < 3 ? press(win, (im_pointer_kind)way, key->box, view.scale)
                          : type(win, (i % 2 ? 0x60 : '0') + digit)))
                return false;
            if (g->board.grid[i] != digit || !g->started || file.dirty ||
                view.move != (done ? FINISHED : CHANGED))
                return false;
        }
        // Undo goes on with the puzzle, redo ends it again and it counts once.
        uint64_t count = file.current.stats[file.current.level].solved;
        if (!chord(win, 'Z', IM_MOD_CTRL) || g->board.solved || !chord(win, 'Y', IM_MOD_CTRL) ||
            view.move != FINISHED || file.current.stats[file.current.level].solved != count)
            return false;
        uint64_t elapsed = g->elapsed;
        game_tick(g, now() + 5000);
        layout(&view);
        if (!g->board.solved || g->elapsed != elapsed || next_frame(&view) || !file.current.credited)
            return false;
    }
    return true;
}

/* Any button of the page: by mouse, touch and pen on its middle, or by Tab and then Enter or Space. */
static bool act(im_window *win, int way, Command c) {
    if (way < 3) {
        for (int i = 0; i < view.count + view.key_count; i++) {
            if (element(&view, i)->button != c)
                continue;
            offer("page", label(i), way);
            if (!element(&view, i)->pinned && page_show(&view, element(&view, i)->box))
                layout(&view); // a small window is scrolled to it first
            return press(win, (im_pointer_kind)way, element(&view, i)->box, view.scale);
        }
        return false;
    }
    static int turn;
    for (int i = 0; view.focus != c; i++)
        if (i == 40 || !type(win, 9))
            return false;
    for (int i = 0; i < view.count + view.key_count; i++)
        if (element(&view, i)->button == c)
            offer("page", label(i), way);
    return type(win, turn++ % 2 ? 13 : 32);
}
static bool said(im_window *win, const char *text, int height) {
    im_rect grid = {16 * IM_ONE, 76 * IM_ONE, 434 * IM_ONE, 494 * IM_ONE};
    return im_equal(view.said, text) && (!height || view.height == height) &&
           !memcmp(&view.grid, &grid, sizeof grid) && win->height == view.height && win->width == 450;
}
static bool same(const Position *a, const Position *b) {
    return !memcmp(a->grid, b->grid, 81) && !memcmp(a->notes, b->notes, sizeof a->notes) &&
           !memcmp(a->excluded, b->excluded, sizeof a->excluded);
}
/* Feed the real recorded pending invalidations into native_paint(), looping if paint requests follow-ups. */
static bool deliver(im_window *win, im_canvas *canvas) {
    static im_dirty_rect rects[32];
    for (int round = 0; round < 4 && wishes.pending_count > 0; round++) {
        int n = wishes.pending_count;
        im_dirty_rect box = wishes.pending[0];
        for (int i = 0; i < n; i++) {
            rects[i] = wishes.pending[i];
            if (rects[i].left < box.left)
                box.left = rects[i].left;
            if (rects[i].top < box.top)
                box.top = rects[i].top;
            if (rects[i].right > box.right)
                box.right = rects[i].right;
            if (rects[i].bottom > box.bottom)
                box.bottom = rects[i].bottom;
        }
        wishes.pending_count = 0;
        im_canvas part = *canvas;
        part.full_redraw = false;
        part.dirty_rects = rects;
        part.dirty_count = n;
        part.dirty = box;
        native_paint(win, &part);
    }
    return wishes.pending_count == 0;
}
static bool moved_to(im_window *win, int cell) {
    im_rect at = grid_focus(&view, cell);
    wishes.asked = wishes.frames = 0;
    wishes.pixels = 0;
    return native_event(win, &(im_event){.kind = IM_POINTER_MOVE, .x = at.left + 9, .y = at.top + 9});
}
static im_dirty_rect dev_rect(im_rect r, im_fixed scale, int w, int h) {
    int64_t one = (int64_t)IM_ONE * IM_ONE;
    im_dirty_rect out = {(int32_t)(((int64_t)r.left * scale) >> 32),
                         (int32_t)(((int64_t)r.top * scale) >> 32),
                         (int32_t)(((int64_t)r.right * scale + one - 1) >> 32),
                         (int32_t)(((int64_t)r.bottom * scale + one - 1) >> 32)};
    if (out.left < 0)
        out.left = 0;
    if (out.top < 0)
        out.top = 0;
    if (out.right > w)
        out.right = w;
    if (out.bottom > h)
        out.bottom = h;
    return out;
}
static bool rects_overlap(im_dirty_rect a, im_dirty_rect b) {
    return a.left < b.right && a.right > b.left && a.top < b.bottom && a.bottom > b.top;
}
/* Which line failed, or 0. */
static int parts_probe(im_window *win, im_canvas *canvas) {
#define EXPECT(x)                                                                                            \
    if (!(x))                                                                                                \
    return __LINE__
    int64_t all = (int64_t)canvas->width * canvas->height;
    wishes.refuse = 0;
    wishes.pending_count = 0;
    if (recovery.armed) {
        if (recovery.require_paint)
            EXPECT(recovery.saw_paint);
        EXPECT(!recovery.pending_full);
        if (recovery.saw_paint) {
            EXPECT(recovery.first_ok && recovery.all_ok);
        } else {
            EXPECT(!failed && drawn.whole && as_whole(win, canvas));
        }
        recovery = (RecoveryCheck){0};
    } else {
        EXPECT(!failed && drawn.whole && as_whole(win, canvas));
    }
    wishes.pending_count = 0;
    // Two squares far apart are asked for, and nothing else, also when several events come before a frame.
    EXPECT(moved_to(win, 0) && wishes.asked == 1);
    EXPECT(deliver(win, canvas) && as_whole(win, canvas));
    EXPECT(moved_to(win, 80) && wishes.asked == 2 && wishes.pixels < all / 10);
    EXPECT(moved_to(win, 40) && moved_to(win, 8) && wishes.asked == 2);
    EXPECT(deliver(win, canvas) && as_whole(win, canvas));
    // One of the two is refused: all of the window is asked for. When that is refused too, a frame is.
    wishes.refuse = 2;
    wishes.pending_count = 0;
    EXPECT(moved_to(win, 72) && wishes.asked == 3 && wishes.last.right == win->last_width &&
           wishes.last.bottom == win->last_height && !wishes.last.left && !wishes.last.top && !wishes.frames);
    EXPECT(deliver(win, canvas) && as_whole(win, canvas));
    wishes.refuse = 7;
    wishes.pending_count = 0;
    EXPECT(moved_to(win, 0) && wishes.frames == 1 && !failed);
    wishes.refuse = 0;
    wishes.asked = wishes.pending_count = 0;
    win->tick(win);
    EXPECT(wishes.asked == 1 && !wishes.last.left && !wishes.last.top &&
           wishes.last.right == win->last_width && wishes.last.bottom == win->last_height);
    EXPECT(deliver(win, canvas) && as_whole(win, canvas));
    // Without a frame either the program says that it cannot show anything, and ends.
    wishes.refuse = 7;
    wishes.no_frame = true;
    moved_to(win, 80);
    EXPECT(failed && wishes.closed);
    failed = wishes.no_frame = wishes.closed = false;
    wishes.refuse = 0;
    wishes.pending_count = 0;
    repaint(win, canvas);
    EXPECT(!failed && as_whole(win, canvas));
    // Two refusals of memory leave the picture, and the next frame is a whole one. Not saved moves stay.
    Position before = view.game->board;
    EXPECT(moved_to(win, 30) && repaint_failing(2, win, canvas) && as_whole(win, canvas));
    EXPECT(!memcmp(&before, &view.game->board, sizeof before));
    // Rapid input during retry backoff must not burn retry budget or trigger immediate invalidations.
    {
        im_allocator saved = view.allocator;
        view.allocator.alloc = fault;
        refusals = 2;
        grid_release(&view.board);
        im_canvas full_c = *canvas;
        full_c.full_redraw = true;
        native_paint(win, &full_c);
        view.allocator = saved;
        EXPECT(!failed && retrying && faults == 1);
        wishes.asked = wishes.pending_count = 0;
        for (int c = 0; c < 8; c++)
            EXPECT(moved_to(win, c * 10));
        EXPECT(!failed && !wishes.closed && wishes.asked == 0 && retrying && faults == 1);
        im_thread_sleep_ms(60);
        win->tick(win);
        EXPECT(!failed && !retrying && wishes.pending_count > 0);
        EXPECT(deliver(win, canvas) && as_whole(win, canvas));
    }
    // Disjoint two-rect paint (Difficulty and More) with clock advancing in the gap between them:
    // pixels outside dirty_rects stay untouched, and follow-up invalidation covers the clock box.
    {
        im_rect diff_r = {0}, more_r = {0}, clk_r = {0};
        for (int i = 0; i < view.count; i++) {
            const Element *e = &view.nodes[i];
            if (e->button == DIFFICULTY)
                diff_r = e->box;
            else if (e->button == MORE)
                more_r = e->box;
            else if (e->name == view.clock)
                clk_r = e->box;
        }
        EXPECT(diff_r.right && more_r.right && clk_r.right);
        im_dirty_rect d[2] = {dev_rect(diff_r, view.scale, canvas->width, canvas->height),
                              dev_rect(more_r, view.scale, canvas->width, canvas->height)};
        im_dirty_rect cbox = dev_rect(clk_r, view.scale, canvas->width, canvas->height);
        EXPECT(!rects_overlap(d[0], cbox) && !rects_overlap(d[1], cbox));
        int cw = cbox.right - cbox.left, ch = cbox.bottom - cbox.top;
        uint32_t *saved_clk = im_alloc((size_t)cw * ch * 4);
        EXPECT(saved_clk);
        for (int y = 0; y < ch; y++)
            memcpy(saved_clk + (size_t)y * cw,
                   canvas->pixels + (size_t)(cbox.top + y) * canvas->width + cbox.left, (size_t)cw * 4);
        uint8_t saved_started = view.game->started, saved_paused = view.game->paused,
                saved_solved = view.game->board.solved;
        uint64_t saved_elapsed = view.game->elapsed, saved_last = view.game->last;
        view.game->started = 1;
        view.game->paused = 0;
        view.game->board.solved = 0;
        view.game->last = now() - 1500;
        im_dirty_rect box = {d[0].left < d[1].left ? d[0].left : d[1].left,
                             d[0].top < d[1].top ? d[0].top : d[1].top,
                             d[0].right > d[1].right ? d[0].right : d[1].right,
                             d[0].bottom > d[1].bottom ? d[0].bottom : d[1].bottom};
        im_canvas split = *canvas;
        split.full_redraw = false;
        split.dirty_rects = d;
        split.dirty_count = 2;
        split.dirty = box;
        wishes.pending_count = 0;
        native_paint(win, &split);
        bool untouched = true;
        for (int y = 0; y < ch && untouched; y++)
            untouched =
                !memcmp(saved_clk + (size_t)y * cw,
                        canvas->pixels + (size_t)(cbox.top + y) * canvas->width + cbox.left, (size_t)cw * 4);
        im_free(saved_clk);
        bool covers_clk = false;
        for (int i = 0; i < wishes.pending_count; i++)
            covers_clk = covers_clk || rects_overlap(wishes.pending[i], cbox);
        EXPECT(untouched && covers_clk);
        EXPECT(deliver(win, canvas) && as_whole(win, canvas));
        view.game->started = saved_started;
        view.game->paused = saved_paused;
        view.game->board.solved = saved_solved;
        view.game->elapsed = saved_elapsed;
        view.game->last = saved_last;
        wishes.pending_count = 0;
        ask_for_changes(win);
        EXPECT(deliver(win, canvas) && as_whole(win, canvas));
    }
    // What the time changes comes without an event: a digit that is held, and then the clock.
    bool was_active = win->active;
    if (!was_active) {
        win->active = true;
        wishes.pending_count = 0;
        drawn.whole = 0;
        ask_for_changes(win);
        EXPECT(deliver(win, canvas));
    }
    wishes.pending_count = 0;
    native_event(win, &(im_event){.kind = IM_POINTER_LEAVE});
    EXPECT(deliver(win, canvas));
    EXPECT(send_button(win, DIGIT_1, false));
    EXPECT(deliver(win, canvas));
    im_thread_sleep_ms(600);
    wishes.asked = wishes.pending_count = 0;
    win->tick(win);
    EXPECT(view.held && view.lock == 1 && wishes.asked > 0);
    EXPECT(deliver(win, canvas) && as_whole(win, canvas));
    native_event(win, &(im_event){.kind = IM_POINTER_CANCEL});
    native_event(win, &(im_event){.kind = IM_KEY_DOWN, .key = 27});
    EXPECT(deliver(win, canvas) && !view.lock && as_whole(win, canvas));
    if (!was_active) {
        win->active = false;
        wishes.pending_count = 0;
        drawn.whole = 0;
        ask_for_changes(win);
        EXPECT(deliver(win, canvas) && as_whole(win, canvas));
    }
#undef EXPECT
    return 0;
}
/* A new board has no message, and the window follows with the next event. */
static void settle(im_window *win) {
    message_clear(&view);
    layout(&view);
    native_event(win, &(im_event){.kind = IM_THEME_CHANGED});
}
/* What a hint has to leave of the notes: `gone` leaves the square, and a number its row, column and box. */
static bool notes_after(const Position *a, const Position *b, int cell, int digit) {
    for (int i = 0; i < 81; i++) {
        bool near =
            i / 9 == cell / 9 || i % 9 == cell % 9 || (i / 27 == cell / 27 && i % 9 / 3 == cell % 9 / 3);
        unsigned want = a->notes[i];
        if (digit)
            want = i == cell ? 0 : near ? want & ~(1u << digit) : want;
        else if (i == cell)
            want &= ~(unsigned)(b->excluded[i] & ~a->excluded[i]);
        if (b->notes[i] != want || (i != cell && a->excluded[i] != b->excluded[i]))
            return false;
    }
    return true;
}

static SaveFile restored;
/* The puzzle that was kept, with what is said of a finished one. */
static void begin(void) {
    flow_identity(&flow);
    message_result(&view);
    layout(&view);
}
static bool save_same(int i) {
    memset(&restored, 0, sizeof restored);
    return save_open(&restored, 0) == SAVE_RESTORED && !file.dirty &&
           setting_get(&restored.current, i) == setting_get(&file.current, i);
}
static bool on_disk(void) {
    memset(&restored, 0, sizeof restored);
    return save_open(&restored, 0) == SAVE_RESTORED && !file.dirty &&
           same(&restored.current.game.board, &view.game->board) &&
           restored.current.game.cursor == view.game->cursor && restored.current.game.used == view.game->used;
}
/* The puzzle that was asked for is on the page and in the file, from the stock or once it is made. */
static bool arrives(int origin, int level) {
    uint64_t start = now();
    while (flow.step == FLOW_MAKING && now() - start < 12000) {
        im_thread_sleep_ms(5);
        if (!flow_tick(&flow))
            return false;
    }
    layout(&view); // as the frame does that shows the new puzzle: its title has another width
    const Save *s = &file.current;
    return flow.step == FLOW_REST && !question_shown(&view) && s->origin == origin &&
           (origin == DAILY_PUZZLE || s->level == level) && !s->game.used && !s->game.elapsed &&
           !s->game.started &&
           view.title == (origin == DAILY_PUZZLE ? LEVELS
                          : origin == OWN_PUZZLE ? LEVELS + 1
                                                 : level) &&
           !failed && on_disk() && restored.current.origin == origin && restored.current.seed == s->seed &&
           restored.current.level == s->level && !memcmp(restored.current.game.clues, s->game.clues, 81);
}
static Save kept_save;
static Proof kept_proofs[2];
static void keep_game(void) {
    kept_save = file.current;
    memcpy(kept_proofs, file.proofs, sizeof kept_proofs);
}
static bool bring_back(void) {
    file.current = kept_save;
    memcpy(file.proofs, kept_proofs, sizeof kept_proofs);
    flow_identity(&flow);
    return save_publish(&file) == SAVE_WRITTEN;
}
/* New puzzle at the end asks nothing. The solved one comes back for the rest of the test. */
static bool another(im_window *win, int way) {
    keep_game();
    int origin = file.current.origin, level = origin == GENERATED ? file.current.level : EASY;
    return act(win, way, SAY_NEW) && view.feedback == NEW_GAME && arrives(GENERATED, level) && !view.result &&
           !view.said[0] && bring_back();
}
/* A whole puzzle by hints: where, why, the change, and its undo and redo. */
static bool told(im_window *win, im_canvas *canvas, int way, Command c);
static bool hinted(im_window *win, im_canvas *canvas, int way) {
    if (!flow.maker.started) // from the first frame on, before anything is asked for
        return false;
    static const char puzzle[] =
        "070006000006000000100009304002010706080907050704030800503100007000000900000400010";
    Game *g = view.game;
    uint8_t clues[81];
    for (int i = 0; i < 81; i++)
        clues[i] = puzzle[i] - '0';
    OwnResult own;
    if (own_check(clues, DEFAULT_WORK, &own) != OWN_READY)
        return false;
    Save *s = &file.current;
    s->origin = OWN_PUZZLE;
    s->level = own.level;
    s->seed = 0;
    s->selected = s->opened = (Date){0};
    view.level = -1;
    file.current.credited = false;
    if (game_init(g, clues) != SOLVE_UNIQUE)
        return false;
    view.notes = view.lock = 0;
    if (game_edit(g, FILL, 0, now()) != CHANGED)
        return false;
    settle(win);
    bool placed = false, removed = false;
    while (!g->board.solved) {
        static Position before, after;
        before = g->board;
        unsigned cursor = g->cursor;
        view.notes = true;
        if (!act(win, way, TOOL_HINT) || view.hint.stage != HINT_WHERE || !g->hint_used ||
            view.hint_cell < 0 || g->board.selected != view.hint_cell || !same(&before, &g->board) ||
            !said(win, view.hint.text, 752))
            return false;
        int cell = view.hint_cell;
        if (!act(win, way, SAY_NEXT) || view.hint.stage != HINT_WHY || !same(&before, &g->board) ||
            !said(win, view.hint.text, 0) || (way == 3 && view.focus != SAY_NEXT))
            return false;
        if (!act(win, way, SAY_NEXT) || !same(&before, &g->board) || g->cursor != cursor ||
            !said(win, view.hint.text, 0) || view.hint_cell != cell)
            return false;
        bool place = view.hint.stage == HINT_PLACE;
        if (!place && view.hint.stage != HINT_REMOVE)
            return false;
        if (!act(win, way, SAY_NEXT) || view.hint_cell != -1 || view.notes == place || view.focus ||
            file.dirty || g->cursor != cursor + 1)
            return false;
        after = g->board;
        for (int i = 0; i < 81; i++)
            if (i != cell && after.grid[i] != before.grid[i])
                return false;
        if (place
                ? after.grid[cell] != g->answer[cell]
                : after.excluded[cell] == before.excluded[cell] || after.grid[cell] ||
                      after.notes[cell] == before.notes[cell] || !(after.notes[cell] >> g->answer[cell] & 1))
            return false;
        if (!notes_after(&before, &after, cell, place ? g->answer[cell] : 0))
            return false;
        placed |= place;
        removed |= !place;
        if (g->board.solved)
            break;
        if (!said(win, "", 656) || !chord(win, 'Z', IM_MOD_CTRL) || !same(&before, &g->board) ||
            !chord(win, 'Y', IM_MOD_CTRL) || !same(&after, &g->board))
            return false;
    }
    // The end, by a hint. Its commands reach the program.
    return placed && removed && view.result && file.current.credited && said(win, view.said, 0) &&
           told(win, canvas, way, SAY_STATISTICS) && view.result && g->board.solved && another(win, way);
}
/* What another program does that has the saved game open. */
static im_file_lock *hold(void) {
    char *folder = NULL;
    im_file_lock *lock = NULL;
    im_text path = {0};
    if (im_app_data_dir("Sudoku", &folder) != IM_OK)
        return NULL;
    im_add(&path, folder);
    im_add(&path, "\\puzzle.sdk");
    im_free(folder);
    if (path.failed || im_file_lock_acquire(path.data, 0, &lock) != IM_OK)
        lock = NULL;
    im_text_free(&path);
    return lock;
}
/* The hint of a board that has none: its sentence and Close alone, no ring, and the chosen square stays. */
static bool no_hint(im_window *win, int way, HintStatus status, const char *text) {
    Game *g = view.game;
    int chosen = g->board.selected;
    unsigned used = g->hint_used, cursor = g->cursor;
    static Game copy;
    static Hint hint;
    copy = *g;
    if (hint_start(&copy, &hint, hint_budget) != status)
        return false;
    return act(win, way, TOOL_HINT) && said(win, text, 752) && view.hint_cell == -1 &&
           message_has(&view, SAY_CLOSE) && !message_has(&view, SAY_NEXT) && !message_has(&view, SAY_NEW) &&
           g->board.selected == chosen && g->hint_used == used && g->cursor == cursor &&
           act(win, way, SAY_CLOSE) && said(win, "", 656);
}
static bool no_hints(im_window *win) {
    static const char puzzle[] =
        "100007090030020008009600500005300900010080002600004000300000010040000007007000300";
    static Game kept;
    Game *g = view.game;
    kept = *g;
    uint8_t clues[81];
    for (int i = 0; i < 81; i++)
        clues[i] = puzzle[i] - '0';
    if (game_init(g, clues) != SOLVE_UNIQUE)
        return false;
    settle(win);
    // Asked for until the reasoning ends.
    for (int i = 0; i < 81; i++) {
        if (!type(win, 'H'))
            return false;
        if (view.hint.stage != HINT_WHERE)
            break;
        for (int k = 0; k < 3; k++)
            if (!act(win, 0, SAY_NEXT))
                return false;
    }
    // No making gives this puzzle, so it cannot be saved. That is said when the hint is closed, until it is
    // closed.
    bool good = !g->board.solved && g->hint_used && act(win, 0, SAY_CLOSE) &&
                said(win, "Your last changes are not saved yet. Sudoku keeps trying.", 0) &&
                act(win, 0, SAY_CLOSE) && said(win, "", 656);
    for (int way = 0; good && way < 4; way++)
        good = no_hint(win, way, HINT_STALLED, "No next step was found.");
    hint_budget = 0; // what is left on this board needs a chain
    for (int way = 0; good && way < 4; way++)
        good = no_hint(win, way, HINT_LIMIT, "No next step was found.");
    hint_budget = CHAIN_BUDGET;
    int empty = 0;
    while (g->board.grid[empty])
        empty++;
    unsigned was = g->board.excluded[empty];
    g->board.excluded[empty] |= 1u << g->answer[empty]; // a file can hold what no play makes
    for (int way = 0; good && way < 4; way++)
        good = no_hint(win, way, HINT_INVALID, "This hint could not be shown.");
    g->board.excluded[empty] = was;
    int clue = 0;
    while (!g->clues[clue])
        clue++;
    g->board.grid[clue] = 0;
    for (int way = 0; good && way < 4; way++)
        good = no_hint(win, way, HINT_CONTRADICTION, "This hint could not be shown.");
    *g = kept;
    settle(win);
    return good;
}
/* What takes a message away, what leaves it, and what is said to each mistake. */
static bool messages(im_window *win) {
    Game *g = view.game;
    Position *p = &g->board;
    uint8_t clues[81];
    // Undo takes the result away, and redo brings it back with the time of now.
    if (!chord(win, 'Z', IM_MOD_CTRL) || !said(win, "", 656) || !chord(win, 'Y', IM_MOD_CTRL) || !view.result)
        return false;
    memcpy(clues, g->clues, sizeof clues);
    if (game_init(g, clues) != SOLVE_UNIQUE)
        return false;
    settle(win);
    int a = 0, clue = 0;
    while (g->clues[a])
        a++;
    int b = a + 1;
    while (g->clues[b])
        b++;
    while (!g->clues[clue])
        clue++;
    for (int step = 0; step < 3; step++) { // Close at every step of a hint, and Check without a mistake
        if (!type(win, 'H'))
            return false;
        for (int k = 0; k < step; k++)
            if (!act(win, 3, SAY_NEXT))
                return false;
        if (!act(win, step, SAY_CLOSE) || !said(win, "", 656) || view.hint_cell != -1 || g->cursor)
            return false;
    }
    if (!no_hints(win))
        return false;
    // A hint whose save cannot be written changes the board and stays unsaved, and the next change saves
    // both.
    if (!type(win, 'H') || !act(win, 0, SAY_NEXT) || !act(win, 0, SAY_NEXT))
        return false;
    im_file_lock *lock = hold();
    bool kept = lock && act(win, 0, SAY_NEXT) && file.dirty && g->cursor == 1 && said(win, "", 656);
    im_file_lock_release(lock);
    if (!kept || !chord(win, 'Z', IM_MOD_CTRL) || file.dirty || g->cursor)
        return false;
    if (game_init(g, clues) != SOLVE_UNIQUE)
        return false;
    settle(win);
    if (!act(win, 0, TOOL_CHECK) || !said(win, "Everything is right so far.", 752) || !act(win, 1, SAY_CLOSE))
        return false;
    // These leave a hint where it is.
    if (!choose(win, 3, a) || !type(win, 'H') || !type(win, 'N') || !type(win, 'N') ||
        !native_event(
            win,
            &(im_event){.kind = IM_KEY_DOWN, .key = '5', .mods = IM_MOD_SHIFT, .physical_shift = true}) ||
        !type(win, 27) || !type(win, 'P') || !type(win, 'P') || !type(win, 46) ||
        !native_event(win, &(im_event){.kind = IM_THEME_CHANGED}) || view.hint.stage != HINT_WHERE ||
        !said(win, view.hint.text, 752))
        return false;
    native_event(win, &(im_event){.kind = IM_WINDOW_FOCUS_LOST});
    native_event(win, &(im_event){.kind = IM_WINDOW_ACTIVE_CHANGED, .active = true});
    if (view.hint.stage != HINT_WHERE || !said(win, view.hint.text, 752))
        return false;
    // A board that is no longer the hint's starts it again, at each of its steps.
    int target = view.hint_cell;
    for (int step = 0; step < 3; step++) {
        for (int k = 0; k < step; k++)
            if (!act(win, 0, SAY_NEXT))
                return false;
        Position other = *p;
        other.notes[target] = p->notes[target] ^= 2;
        view.notes = true; // which only a number that is placed turns off
        if (!act(win, 0, SAY_NEXT) || !view.notes || view.hint.stage != HINT_WHERE ||
            view.hint_cell != target || !said(win, view.hint.text, 752) || !same(&other, p) || g->cursor)
            return false;
    }
    p->notes[target] ^= 2;
    view.notes = false;
    // These take it away.
    if (!choose(win, 0, a) || !said(win, "", 656) || !type(win, 'H') || !type(win, 'C') ||
        !said(win, "", 656) || !type(win, 'H') || !chord(win, 'Z', IM_MOD_CTRL) || !said(win, "", 656) ||
        !type(win, 'H') || !chord(win, 'Y', IM_MOD_CTRL) || !said(win, "", 656))
        return false;
    // A refusal, and a wrong number with and without "Check as I go".
    if (!choose(win, 3, clue) || !type(win, '1') || !said(win, "That number is part of the puzzle.", 752))
        return false;
    int bad = g->answer[a] % 9 + 1;
    if (!choose(win, 3, a) || !type(win, '0' + bad) || !said(win, "", 656) || !type(win, 'N') ||
        !type(win, '1') || !said(win, "Erase the number before adding notes.", 752) || !type(win, 'N') ||
        !type(win, 46))
        return false;
    g->auto_check = 1;
    if (!type(win, '0' + bad) || !said(win, "That number does not fit here.", 752))
        return false;
    // Another mistake is the one that is told and stays chosen, not the first one of the grid.
    if (!choose(win, 3, b) || !type(win, '0' + g->answer[b] % 9 + 1) ||
        !said(win, "That number does not fit here.", 752) || p->selected != b || !type(win, 46))
        return false;
    g->auto_check = 0;
    // Check and Hint name the first mistake and choose it. No hint is counted for it.
    g->hint_used = 0;
    static const char *found[] = {"One number is wrong. The first is at row 1, column 1.",
                                  "2 numbers are wrong. The first is at row 1, column 1."};
    if (a) // the first square of this puzzle is empty
        return false;
    for (int n = 0; n < 2; n++) {
        if (!choose(win, 3, b) || (n && !type(win, '0' + g->answer[b] % 9 + 1)) || !act(win, 2, TOOL_CHECK) ||
            !said(win, found[n], 752) || p->selected != a || view.hint_cell != -1 || !choose(win, 3, b) ||
            !type(win, 'H') || !said(win, found[n], 752) || p->selected != a || g->hint_used)
            return false;
    }
    return act(win, 0, TOOL_CHECK) && said(win, found[1], 752) && act(win, 0, SAY_CLOSE) &&
           said(win, "", 656) && !failed;
}

static SaveFile restored;
// Open a menu as a person does: by mouse, touch or pen on its button, or with Alt and the arrows.
static bool open_menu(im_window *win, int way, Command owner) {
    if (way < 3) {
        im_rect at = {0};
        for (int i = 0; i < view.count; i++)
            if (view.nodes[i].button == owner)
                at = view.nodes[i].box;
        if (!press(win, (im_pointer_kind)way, at, view.scale) || !menu_shown(&view))
            return false;
    } else {
        native_event(win, &(im_event){.kind = IM_KEY_DOWN, .key = 0x12, .mods = IM_MOD_ALT});
        if (!native_event(win, &(im_event){.kind = IM_KEY_UP, .key = 0x12}) || view.focus != DIFFICULTY ||
            (owner == MORE && !type(win, 39)) || !type(win, 40) || !menu_shown(&view))
            return false;
    }
    return true;
}
// Open a menu as a person does and choose the entry that sends `c`, its date for the calendar.
static bool pick(im_window *win, int way, Command owner, int c, int level, bool date) {
    if (!open_menu(win, way, owner))
        return false;
    Menus *m = &view.menus;
    size_t i = 0;
    while (i < m->menu.count && (m->sends[i] != c || m->items[i].kind == IM_MENU_SEPARATOR ||
                                 (c == PICK_LEVEL && m->levels[i] != level)))
        i++;
    if (i == m->menu.count || m->owner != (int)owner)
        return false;
    for (int k = 0; k < view.count; k++)
        if (view.nodes[k].button == owner)
            offer("page", label(k), way);
    offer("menu", m->items[i].label, way);
    if (way == 3) {
        while (m->menu.focus != i)
            if (!type(win, 40))
                return false;
        return type(win, date ? 39 : 13);
    }
    im_rect r = date ? m->rows[i].hint : m->rows[i].label;
    im_fixed x = m->box.left, y = m->box.top;
    return press(win, (im_pointer_kind)way, (im_rect){r.left + x, r.top + y, r.right + x, r.bottom + y},
                 view.scale);
}
static bool reply(im_window *win, int way, im_dialog_button b) {
    const __auto_type *ask = &view.question.ask;
    offer(ask->title, b == IM_DIALOG_CLOSE ? ask->no : ask->yes, way);
    if (way == 3) {
        while (view.question.dialog.focus != b)
            if (!type(win, 9))
                return false;
        return type(win, 13);
    }
    im_rect r = view.question.dialog.layout.buttons[b];
    r.top += title_height(&view);
    r.bottom += title_height(&view);
    return press(win, (im_pointer_kind)way, r, view.scale);
}
static bool stocked(int level) {
    for (int i = 0; i < 12000; i += 5) {
        im_mutex_lock(&flow.maker.lock);
        bool ready = flow.maker.stock.count[level] > 0;
        im_mutex_unlock(&flow.maker.lock);
        if (ready)
            return true;
        im_thread_sleep_ms(5);
    }
    return false;
}
/* A making that does not end before the test says so. */
static _Atomic bool slow, fails, caught;
static _Atomic uint64_t slow_until;
static MakeStatus slow_fill(Stock *stock, int level) {
    caught = true;
    while (slow && (!slow_until || now() < slow_until))
        im_thread_sleep_ms(1);
    return fails ? MAKE_EXHAUSTED : stock_idle(stock, level);
}
/* Nothing in stock, and the maker held at the next one. What it was making before may take any time to come.
 */
static bool empty_stock(void) {
    caught = false;
    slow = true;
    for (int i = 0; i < 12000; i++) {
        im_mutex_lock(&flow.maker.lock);
        flow.maker.fill = slow_fill;
        bool held = caught;
        for (int k = 0; k < LEVELS; k++)
            flow.maker.stock.count[k] = 0;
        im_cond_signal(&flow.maker.wake);
        im_mutex_unlock(&flow.maker.lock);
        if (held)
            return true;
        im_thread_sleep_ms(5);
    }
    return false;
}
static bool answered(void) {
    for (int i = 0; i < 12000; i += 5) {
        im_mutex_lock(&flow.maker.lock);
        bool made = flow.maker.asked == flow.maker.answered;
        im_mutex_unlock(&flow.maker.lock);
        if (made)
            return true;
        im_thread_sleep_ms(5);
    }
    return false;
}
/* A game that has begun is asked for. From the press of Start to the painted puzzle a stock takes no time. */
static bool levels(im_window *win, im_canvas *canvas, int way) {
    static Position before;
    Game *g = view.game;
    for (int level = 0; level < LEVELS; level++) {
        uint64_t ms = 0, disk = 0;
        int a = 0;
        while (g->clues[a])
            a++;
        if (!stocked(level) || !choose(win, 3, a) || !type(win, '0' + g->answer[a]) || g->used != 1)
            return false;
        before = g->board;
        for (int start = 0; start < 2; start++) {
            if (!pick(win, way, DIFFICULTY, PICK_LEVEL, level, false) || view.picked_level != level ||
                !question_shown(&view) || g->started)
                return false;
            repaint(win, canvas);
            uint64_t from = now();
            written_for = 0;
            if (!reply(win, way, start ? IM_DIALOG_PRIMARY : IM_DIALOG_CLOSE))
                return false;
            if (!start && (question_shown(&view) || !g->started || !same(&before, &g->board) || !on_disk()))
                return false;
            if (!start)
                continue;
            if (flow.step != FLOW_REST)
                return false;
            repaint(win, canvas);
            ms = now() - from;
            disk = written_for;
        }
        if (!arrives(GENERATED, level))
            return false;
        // Each level by each way, once and with its save. The disk's part is told, and excuses nothing.
        if (ms > 50) {
            im_text why = {0};
            im_add(&why, "a start took ");
            im_add_number(&why, ms, 1);
            im_add(&why, " ms, and the disk had ");
            im_add_number(&why, disk, 1);
            im_add(&why, " of them\n");
            im_print(why.data);
            im_text_free(&why);
            return false;
        }
    }
    // Nothing in stock: it shows that it is made, and Cancel leaves the game.
    if (!empty_stock())
        return false;
    int a = 0;
    while (g->clues[a])
        a++;
    bool shown = choose(win, 3, a) && type(win, '0' + g->answer[a]) &&
                 pick(win, way, DIFFICULTY, PICK_LEVEL, MASTER, false) && question_shown(&view);
    before = g->board;
    repaint(win, canvas);
    shown = shown && reply(win, way, IM_DIALOG_PRIMARY) && flow.step == FLOW_MAKING;
    repaint(win, canvas);
    im_thread_sleep_ms(20);
    repaint(win, canvas);
    shown = shown && view.question.ask.moving && next_frame(&view) && next_frame(&view) <= 100;
    // It is made now, and no frame has shown it: a digit is nobody's, and Cancel is not too late.
    slow = false;
    between = canvas;
    shown = shown && answered() && type(win, '5') && flow.step == FLOW_MAKING &&
            reply(win, way, IM_DIALOG_CLOSE) && !question_shown(&view) && same(&before, &g->board) &&
            g->started && on_disk();
    between = NULL;
    // And once more, until it comes.
    shown = shown && empty_stock() && pick(win, way, DIFFICULTY, PICK_LEVEL, MASTER, false);
    repaint(win, canvas);
    shown = shown && reply(win, way, IM_DIALOG_PRIMARY) && flow.step == FLOW_MAKING;
    slow = false;
    if (!shown || !arrives(GENERATED, MASTER))
        return false;
    return !failed;
}
/* Nobody's clipboard: whoever is at this computer keeps theirs. */
static im_clipboard_error copied(char *text, size_t *length) {
    static const char own[] =
        "000000010400000000020000000000050407008000300001090000300400200050100000000806000";
    memcpy(text, own, 81);
    *length = 81;
    return IM_CLIPBOARD_OK;
}
static uint32_t edge(im_window *win, im_canvas *canvas) {
    im_canvas seen = repaint(win, canvas);
    uint32_t sum = 0; // of what is seen of the page to both sides of the dialog
    int side = scaled(43, view.scale), wide = seen.width;
    for (int y = scaled(title_height(&view), view.scale) / IM_ONE; y < seen.height; y++)
        for (int x = 0; x < wide; x++)
            if (x < side || x >= wide - side)
                sum = sum * 31 + seen.pixels[y * seen.width + x];
    return sum;
}
static bool control(im_window *win, int way, int i) {
    im_rect r = view.cards.control[i];
    im_fixed x = view.question.dialog.layout.content.left;
    im_fixed y = view.question.dialog.layout.content.top + title_height(&view) - view.question.dialog.offset;
    return press(win, (im_pointer_kind)way, (im_rect){r.left + x, r.top + y, r.right + x, r.bottom + y},
                 view.scale);
}
/* The whole page behind the dialog, with two digits alike and a note of the same digit. */
static uint32_t behind(im_window *win, im_canvas *canvas) {
    static Game other;
    Game *real = view.game;
    other = *real;
    memset(&other.clues, 0, sizeof other.clues);
    memset(&other.board, 0, sizeof other.board);
    other.board.grid[0] = other.board.grid[1] = 5;
    other.board.notes[80] = 1u << 5;
    view.game = &other;
    view.question.open = false;
    im_canvas seen = native_paint(win, canvas);
    uint32_t sum = 0;
    for (int i = seen.width * (scaled(title_height(&view), view.scale) / IM_ONE);
         i < seen.width * seen.height; i++)
        sum = sum * 31 + seen.pixels[i];
    view.question.open = true;
    view.game = real;
    return sum;
}
/* Settings from More: each one both ways, seen at once behind the dialog and in the file before it is closed.
 */
static bool settings(im_window *win, im_canvas *canvas, int way) {
    static Game before;
    Game *g = view.game;
    const Save *s = &file.current;
    bool entering = view.entering, running = g->started;
    if (!pick(win, way, MORE, PICK_SETTINGS, 0, false) || flow.step != FLOW_SETTINGS || g->started)
        return false;
    before = *g;
    for (int i = SET_CLASHES; i < SETTINGS; i++) {
        repaint(win, canvas);
        if (way == 3)
            for (int k = 0; view.question.dialog.focus != IM_DIALOG_CONTENT || view.cards.at != i; k++)
                if (k == 9 || !type(win, 9))
                    return false;
        for (int turn = 0; turn < 2; turn++) {
            unsigned was = setting_get(s, i);
            uint32_t page = behind(win, canvas), seen = edge(win, canvas);
            if (!(way == 3 ? type(win, 32) : control(win, way, i)) || setting_get(s, i) == was ||
                !question_shown(&view) || !save_same(i))
                return false;
            if ((behind(win, canvas) != page) != (i != SET_CHECK && !(i == SET_LEFT && entering)))
                return false;
            bool shows = i == SET_PEERS || (i == SET_LEFT && !entering); // the rest lies under the dialog
            if (shows && edge(win, canvas) == seen)
                return false;
            if (i == SET_CHECK && !entering)
                before.auto_check = !was;
        }
    }
    static const im_window_theme_mode frame[] = {IM_WINDOW_THEME_AUTO, IM_WINDOW_THEME_LIGHT,
                                                 IM_WINDOW_THEME_DARK};
    if (way == 3 && !type(win, 9)) // to Close, from which the round begins again
        return false;
    for (int next = 1; next <= 3; next++) {
        repaint(win, canvas);
        if (way == 3 && next == 1 && !type(win, 9))
            return false;
        if (!(way == 3 ? type(win, 40) : control(win, way, SET_THEME)) || !menu_shown(&view))
            return false;
        repaint(win, canvas);
        const Menus *m = &view.menus;
        offer("menu", m->items[next % 3].label, way);
        if (way == 3) {
            while (m->menu.focus != (size_t)(next % 3))
                if (!type(win, 40))
                    return false;
            if (!type(win, 13))
                return false;
        } else {
            im_rect r = m->rows[next % 3].label;
            im_fixed x = m->box.left, y = m->box.top;
            if (!press(win, (im_pointer_kind)way, (im_rect){r.left + x, r.top + y, r.right + x, r.bottom + y},
                       view.scale))
                return false;
        }
        if (s->prefs.theme != next % 3 || win->theme_mode != frame[next % 3] || menu_shown(&view) ||
            !question_shown(&view) || !save_same(SET_THEME))
            return false;
    }
    repaint(win, canvas);
    before.last = g->last; // each look at the clock moves it
    return !memcmp(&before, g, sizeof before) && reply(win, way, IM_DIALOG_CLOSE) && !question_shown(&view) &&
           view.entering == entering && g->started == running && !failed;
}
/* Type a puzzle of one's own over the one that waits, go back to that, and then start it. */
static bool own_puzzles(im_window *win, im_canvas *canvas, int way) {
    Game *saved = view.game;
    flow.own.read = copied;
    static Save waits;
    for (int start = 0; start < 2; start++) {
        waits = file.current;
        if (!pick(win, way, DIFFICULTY, PICK_OWN, 0, false))
            return false;
        repaint(win, canvas);
        if (question_shown(&view) && !reply(win, way, IM_DIALOG_PRIMARY))
            return false;
        repaint(win, canvas);
        Game *g = view.game;
        if (!view.entering || g == saved || !told(win, canvas, way, start ? PICK_HELP : PICK_STATISTICS))
            return false;
        if (view.height != 752 || (start && !settings(win, canvas, way)))
            return false;
        for (int digit = 1; digit < 10; digit++) {
            if (!choose(win, way, digit * 7) ||
                (way < 3 ? !act(win, way, (Command)(DIGIT_1 + digit - 1)) : !type(win, '0' + digit)) ||
                g->clues[digit * 7] != digit)
                return false;
            if (digit & 1 && (way < 3 ? !act(win, way, TOOL_ERASE) : !type(win, 46)))
                return false;
        }
        if (!chord(win, 'V', IM_MOD_CTRL) || g->clues[7] != 1 || g->clues[9] != 4 || g->clues[14])
            return false;
        repaint(win, canvas);
        if (!start) {
            if (!act(win, way, OWN_CANCEL) || view.entering || view.game != saved || !on_disk() ||
                memcmp(waits.game.clues, saved->clues, 81) || !same(&waits.game.board, &saved->board) ||
                file.current.seed != waits.seed)
                return false;
            repaint(win, canvas);
            continue;
        }
        if (!act(win, way, OWN_START) || view.entering || view.game != saved || view.title != LEVELS + 1 ||
            !arrives(OWN_PUZZLE, file.current.level) || restored.current.seed || saved->clues[7] != 1 ||
            !said(win, "It has exactly one solution. Good luck.", 752))
            return false;
        repaint(win, canvas);
        if (!act(win, way, SAY_CLOSE) || !choose(win, way, 0) || !type(win, '0' + saved->answer[0]) ||
            !saved->started || !on_disk() || !chord(win, 'Z', IM_MOD_CTRL) || saved->board.grid[0])
            return false;
    }
    return !failed;
}
/* A finger that moves a long text by a pixel has it drawn again while it is still down. */
static bool dragged(im_window *win, im_canvas *canvas) {
    text_size = 225;
    native_paint(win, canvas);
    im_rect b = view.question.dialog.layout.content;
    im_event e = {.kind = IM_TOUCH_DOWN,
                  .pointer_kind = IM_POINTER_KIND_TOUCH,
                  .pointer_id = 7,
                  .x = scaled((b.left + b.right) / (2 * IM_ONE), view.scale),
                  .y = scaled((b.top + b.bottom) / (2 * IM_ONE) + title_height(&view) / IM_ONE, view.scale)};
    bool moved = view.question.dialog.layout.limit > 0 && native_event(win, &e);
    e.kind = IM_TOUCH_MOVE;
    e.y--;
    moved = moved && native_event(win, &e) && view.question.dialog.offset > 0;
    e.kind = IM_TOUCH_UP;
    moved = native_event(win, &e) && moved;
    text_size = 0;
    native_paint(win, canvas);
    return moved && !view.question.dialog.offset;
}
/* Open one of the two dialogs that are read, try the page behind it, and close it. */
static bool told(im_window *win, im_canvas *canvas, int way, Command c) {
    static Game before;
    Game *g = view.game;
    bool help = c == PICK_HELP, entering = view.entering, result = view.result, running = g->started;
    int hint = view.hint_cell;
    if (c == SAY_STATISTICS ? !act(win, way, c) : !pick(win, way, MORE, (int)c, 0, false))
        return false;
    repaint(win, canvas);
    if (failed || flow.step != FLOW_READING || !question_shown(&view) || g->started ||
        !im_equal(view.question.ask.title, help ? "How to play" : "Statistics"))
        return false;
    before = *g;
    im_thread_sleep_ms(30);
    Command focus = view.focus;
    for (int i = 0; i < 3; i++)
        if (!press(win, (im_pointer_kind)i, view.keys[0].box, view.scale))
            return false;
    if (!type(win, '5') || !type(win, 'N') || !type(win, 'P') || !type(win, 9) || !type(win, 9) ||
        !type(win, 40) || !type(win, 34) || !question_shown(&view) || view.focus != focus ||
        memcmp(&before, g, sizeof before))
        return false;
    repaint(win, canvas);
    if (way == IM_POINTER_KIND_TOUCH && !dragged(win, canvas))
        return false;
    if (!reply(win, way, IM_DIALOG_CLOSE) || question_shown(&view) || g->started != running)
        return false;
    return g->elapsed == before.elapsed && same(&before.board, &g->board) && view.entering == entering &&
           view.result == result && view.hint_cell == hint && !failed;
}
static bool step_to(im_window *win, im_canvas *canvas, int way, FlowStep step) {
    if (way == 3 && !type(win, 9))
        return false;
    repaint(win, canvas);
    offer(view.question.ask.title, view.question.ask.yes, way);
    return (way == 3 ? type(win, step == FLOW_RESET ? 32 : 13) : reply(win, way, IM_DIALOG_PRIMARY)) &&
           flow.step == step;
}
/* Reset asks, a stale or a refused answer keeps every number, and then they are gone from the file too. */
static bool cleared(im_window *win, im_canvas *canvas, int way) {
    Save *s = &file.current;
    s->stats[MASTER] = (Statistics){2, 1, 60000, 200000};
    s->streak = (Streak){ordinal((Date){2026, 12, 17}), 3};
    if (save_publish(&file) != SAVE_WRITTEN || !told(win, canvas, way, PICK_STATISTICS) ||
        !pick(win, way, MORE, PICK_STATISTICS, 0, false))
        return false;
    repaint(win, canvas);
    im_rect place = view.question.dialog.layout.buttons[IM_DIALOG_PRIMARY];
    place.top += title_height(&view);
    place.bottom += title_height(&view);
    if (!step_to(win, canvas, way, FLOW_RESET))
        return false;
    repaint(win, canvas);
    if (way < 3 && (!press(win, (im_pointer_kind)way, place, view.scale) || flow.step != FLOW_RESET))
        return false; // the second of two quick clicks
    if (!reply(win, way, IM_DIALOG_CLOSE) || flow.step != FLOW_READING || s->stats[MASTER].solved != 2)
        return false;
    if (!step_to(win, canvas, way, FLOW_RESET))
        return false;
    repaint(win, canvas);
    im_thread_sleep_ms(520);
    if (way == 0) {
        im_file_lock *lock = hold();
        bool kept = lock && step_to(win, canvas, way, FLOW_RESET) && view.question.ask.warning &&
                    s->stats[MASTER].solved == 2 && s->streak.count == 3;
        im_file_lock_release(lock);
        if (!kept)
            return false;
    }
    if (!step_to(win, canvas, way, FLOW_READING) ||
        !im_equal(flow.reading.lines[MASTER + 1].value, "Not yet"))
        return false;
    repaint(win, canvas);
    static const Statistics none[LEVELS];
    return !failed && on_disk() && !memcmp(restored.current.stats, none, sizeof none) &&
           !restored.current.streak.count && reply(win, way, IM_DIALOG_CLOSE) && !question_shown(&view);
}
/* What How to play promises, tried after it is closed. */
static bool promised(im_window *win, im_canvas *canvas, int way) {
    Game *g = view.game;
    Position *p = &g->board;
    if (!told(win, canvas, way, PICK_HELP))
        return false;
    int a = 0, b;
    while (p->grid[a] || p->notes[a])
        a++;
    b = a + 1;
    while (p->grid[b])
        b++;
    unsigned cursor = g->cursor;
    Position start = *p;
    int digit = g->answer[a], other = digit % 9 + 1;
    if (!choose(win, way, a) || !type(win, 'N') || !view.notes || !type(win, '0' + other) ||
        p->notes[a] != (1u << other) || p->grid[a] || !chord(win, 'Z', IM_MOD_CTRL) || p->notes[a] ||
        !type(win, 'N') || view.notes)
        return false;
    if (!type(win, 'H') || view.hint_cell < 0 || view.hint.stage != HINT_WHERE || !act(win, way, SAY_NEXT) ||
        view.hint.stage != HINT_WHY || !act(win, way, SAY_NEXT) ||
        (view.hint.stage != HINT_PLACE && view.hint.stage != HINT_REMOVE) || !act(win, way, SAY_CLOSE))
        return false;
    int clue = 0;
    while (!g->clues[clue])
        clue++;
    Command lock = DIGIT_1 + digit - 1; // by two taps of the pen: a mouse's double click comes from Windows
    if (!choose(win, way, clue) || !act(win, 2, lock) || !act(win, 2, lock) || view.lock != digit ||
        !tap_cell(win, a) || p->grid[a] != digit || !tap_cell(win, b) || p->grid[b] != digit)
        return false;
    while (g->cursor > cursor)
        if (!chord(win, 'Z', IM_MOD_CTRL))
            return false;
    if (!type(win, 27) || view.lock)
        return false;
    return !memcmp(p->grid, start.grid, 81) && !memcmp(p->notes, start.notes, sizeof start.notes);
}
/* The button or P hides the grid and stops the clock; Resume, P or Escape gives back what was there. */
static bool paused(im_window *win, im_canvas *canvas, int way) {
    Game *g = view.game;
    int a = 0;
    while (g->clues[a])
        a++;
    if (!choose(win, 3, a) || !type(win, 'N') || !type(win, '5') || !type(win, 'N') || !g->started)
        return false;
    static Position before;
    before = g->board;
    unsigned used = g->used;
    repaint(win, canvas);
    if (way == 3 ? !type(win, 'P') : !act(win, way, PAUSE))
        return false;
    uint64_t stopped = g->elapsed;
    repaint(win, canvas);
    im_rect button = {0};
    for (int i = 0; i < view.count; i++)
        if (view.nodes[i].button == RESUME)
            button = view.nodes[i].box;
    if (!g->paused || !button.right || view.focus != RESUME)
        return false;
    for (int d = '1'; d <= '9'; d++)
        type(win, d);
    if (way < 3) // a square, a digit and the button of a menu, under the cover
        for (int i = 0; i < 3; i++) {
            im_rect r = i == 0   ? grid_cell(view.grid, a)
                        : i == 1 ? element(&view, view.count + 12)->box
                                 : view.nodes[0].box;
            press(win, (im_pointer_kind)way, r, view.scale);
        }
    im_thread_sleep_ms(30);
    repaint(win, canvas);
    if (!g->paused || g->elapsed != stopped || !same(&before, &g->board) || g->used != used ||
        menu_shown(&view))
        return false;
    if (way == 3 ? !type(win, 27) : !press(win, (im_pointer_kind)way, button, view.scale))
        return false;
    if (g->paused || !g->started)
        return false;
    if (g->elapsed != stopped)
        return false;
    g->last = 1; // asleep since the computer was started, and then a key before the next frame
    uint64_t slept = g->elapsed;
    if (!type(win, 'N') || !g->paused || g->elapsed != slept || view.notes || !type(win, 'P') || g->paused)
        return false;
    if (!same(&before, &g->board) || g->used != used)
        return false;
    return !failed;
}
/* Every way to close a menu and the calendar without choosing: nothing is sent or played, and the focus is
   back where it was. */
static bool dismissed(im_window *win, int way) {
    enum { ESCAPE, LOST, INACTIVE, MINIMIZED, LOCKED, SCALE, OWN, OTHER, SQUARE, DIGIT, ENDS };
    static const im_event gone[] = {[LOST] = {.kind = IM_WINDOW_FOCUS_LOST},
                                    [INACTIVE] = {.kind = IM_WINDOW_ACTIVE_CHANGED},
                                    [MINIMIZED] = {.kind = IM_WINDOW_MINIMIZED_CHANGED},
                                    [LOCKED] = {.kind = IM_SESSION_LOCK_CHANGED},
                                    [SCALE] = {.kind = IM_DPI_CHANGED}};
    Game *g = view.game;
    static Position before;
    int a = 0;
    while (g->clues[a])
        a++;
    if (!choose(win, 3, a) || !type(win, '0' + g->answer[a]) || g->cursor != 1)
        return false;
    before = g->board;
    for (int k = 0; k < 2 * 2 * ENDS; k++) {
        int end = k / 4;
        Command owner = k % 2 ? MORE : DIFFICULTY;
        bool days = k % 4 > 1;
        if ((way == 3 && end >= OWN) || (days && owner == MORE))
            continue;
        view.focus = NONE;
        view.feedback = NONE;
        if (days ? !pick(win, way, owner, PICK_DAY, 0, true) || !view.calendar.open
                 : !open_menu(win, way, owner))
            return false;
        im_rect at = {0};
        for (int i = 0; i < view.count; i++)
            if (view.nodes[i].button == (end == OWN ? owner : owner == MORE ? DIFFICULTY : MORE))
                at = view.nodes[i].box;
        if (end == SQUARE || end == DIGIT) {
            im_rect r = grid_focus(&view, 79); // under neither menu
            at = (im_rect){r.left * IM_ONE, r.top * IM_ONE, r.right * IM_ONE, r.bottom * IM_ONE};
            if (end == DIGIT)
                at = (im_rect){view.digits.left, view.digits.top, view.digits.left + 20 * IM_ONE,
                               view.digits.top + 20 * IM_ONE};
        }
        bool done;
        if (end == ESCAPE) { // out of the calendar first, and out of the two buttons last
            done = (!days || (type(win, 27) && !view.calendar.open && menu_shown(&view))) && type(win, 27) &&
                   view.focus == owner && view.keyboard && !menu_shown(&view);
            if (done && way == 3)
                done = type(win, 27);
        } else if (end < OWN) {
            native_event(win, &gone[end]);
            done = view.keyboard == (way == 3);
        } else
            done =
                press(win, (im_pointer_kind)way, at, end == SQUARE ? IM_ONE : view.scale) && !view.keyboard;
        if (!done || menu_shown(&view) || view.calendar.open || view.feedback ||
            view.focus != (way < 3 ? owner : NONE) || !same(&before, &g->board) || g->board.selected != a ||
            g->cursor != 1 || g->used != 1 || !on_disk())
            return false;
        native_event(win, &(im_event){.kind = IM_WINDOW_ACTIVE_CHANGED, .active = true});
    }
    return true;
}
// One way each paint, so that a question has its place before it is answered.
/* Each control of the page, one after the other, and what comes of it. */
static bool controls(im_window *win, im_canvas *canvas, int way) {
    Game *g = view.game;
    static uint8_t clues[81];
    memcpy(clues, g->clues, sizeof clues);
    if (game_init(g, clues) != SOLVE_UNIQUE)
        return false;
    settle(win);
    int a = 0;
    while (clues[a])
        a++;
    if (!choose(win, 3, a))
        return false;
    repaint(win, canvas);
    const uint8_t *in = &g->board.grid[a];
    for (int d = 1; d <= 9; d++) {
        Command digit = (Command)(DIGIT_1 + d - 1);
        if (!act(win, way, digit) || *in != d || !act(win, way, TOOL_UNDO) || *in)
            return false;
        if (d == 9 && (!act(win, way, TOOL_REDO) || *in != d || !act(win, way, TOOL_ERASE) || *in))
            return false;
        if (d == 9 && (!act(win, way, TOOL_NOTES) || !view.notes || !act(win, way, digit) ||
                       g->board.notes[a] != 1u << d || !act(win, way, TOOL_NOTES) || view.notes ||
                       !act(win, way, TOOL_ERASE) || g->board.notes[a]))
            return false;
    }
    if (!act(win, way, TOOL_CHECK) || !message_shown(&view))
        return false;
    repaint(win, canvas);
    if (!act(win, way, SAY_CLOSE) || message_shown(&view))
        return false;
    repaint(win, canvas);
    if (!act(win, way, PAUSE) || !g->paused)
        return false;
    repaint(win, canvas);
    return act(win, way, RESUME) && !g->paused;
}
static bool menus(im_window *win, im_canvas *canvas, int way) {
    Game *g = view.game;
    Position *p = &g->board;
    static uint8_t clues[81];
    if (!way)
        memcpy(clues, g->clues, sizeof clues);
    if (game_init(g, clues) != SOLVE_UNIQUE)
        return false;
    view.focus = NONE; // on the grid, where Alt takes it from
    settle(win);
    if (!dismissed(win, way) || game_init(g, clues) != SOLVE_UNIQUE)
        return false;
    view.focus = NONE;
    settle(win);
    keep_game();
    const Date days[] = {{2024, 2, 29}, {2025, 1, 1}};
    const char *names[] = {"29 Feb", "1 Jan"};
    for (int k = 0; k < 2; k++) { // the day comes from Windows' clock
        local = (im_local_date){days[k].year, days[k].month, days[k].day};
        if (!pick(win, way, DIFFICULTY, PICK_DAY, 0, false) || view.feedback != PICK_DAY ||
            ordinal(view.picked_day) != ordinal(days[k]) || !im_equal(view.menus.day, names[k]) ||
            !arrives(DAILY_PUZZLE, 0) || ordinal(file.current.selected) != ordinal(days[k]) ||
            ordinal(file.current.opened) != ordinal(days[k]) ||
            !pick(win, way, DIFFICULTY, PICK_DAY, 0, true) || !view.calendar.open ||
            ordinal(view.calendar.today) != ordinal(days[k]))
            return false;
        view.feedback = NONE;
        Date first = {days[k].year, days[k].month, 1};
        if (k) // the first of January is that day: take one of the month before
            first = (Date){2024, 12, 1};
        if (k && !type(win, 0x21))
            return false;
        int part = 2 + (int)((ordinal(first) - 1) % 7);
        if (way < 3 ? !press(win, (im_pointer_kind)way, calendar_box(&view.calendar, part), view.scale)
                    : (view.calendar.focus = first, !type(win, 13)))
            return false;
        uint32_t streak = file.current.streak.count, last = file.current.streak.last;
        if (view.feedback != PICK_DAY || ordinal(view.picked_day) != ordinal(first) || view.calendar.open ||
            !arrives(DAILY_PUZZLE, 0) || ordinal(file.current.selected) != ordinal(first) ||
            ordinal(file.current.opened) != ordinal(days[k]) || file.current.streak.count != streak ||
            file.current.streak.last != last)
            return false;
    }
    if (!levels(win, canvas, way) || !own_puzzles(win, canvas, way))
        return false;
    if (!bring_back())
        return false;
    if (!paused(win, canvas, way))
        return false;
    view.lock = 0;
    view.notes = false;
    if (!cleared(win, canvas, way) || !promised(win, canvas, way))
        return false;
    if (!settings(win, canvas, way) || !pick(win, way, DIFFICULTY, PICK_OWN, 0, false))
        return false;
    repaint(win, canvas);
    if (!question_shown(&view) || !reply(win, way, IM_DIALOG_CLOSE) || question_shown(&view) || view.entering)
        return false;
    if (!bring_back() || game_init(g, clues) != SOLVE_UNIQUE)
        return false;
    layout(&view);
    if (g->cursor || menu_shown(&view) || view.focus != (way < 3 ? DIFFICULTY : NONE) ||
        view.keyboard != (way == 3))
        return false;
    int a = 0;
    while (clues[a])
        a++;
    // Every candidate of every empty square, in one step, and none again.
    if (!choose(win, 3, a) || !pick(win, way, MORE, FILL_CELLS, 0, false) || g->cursor != 1 || g->hint_used ||
        p->selected != a)
        return false;
    for (int i = 0; i < 81; i++) {
        unsigned want = clues[i] ? 0 : 0x3fe;
        for (int k = 0; k < 81; k++)
            if (k != i && clues[k] && want &&
                (k / 9 == i / 9 || k % 9 == i % 9 || (k / 27 == i / 27 && k % 9 / 3 == i % 9 / 3)))
                want &= ~(1u << clues[k]);
        if (p->notes[i] != want)
            return false;
    }
    if (!on_disk() || !pick(win, way, MORE, FILL_CELLS, 0, false) || g->cursor != 1 ||
        !chord(win, 'Z', IM_MOD_CTRL) || p->notes[a] || !chord(win, 'Y', IM_MOD_CTRL) || !p->notes[a])
        return false;
    for (int i = 1; i <= 4; i++)
        if (!pick(win, way, MORE, COLOUR_CELL, 0, false) || p->colour[a] != i % 4 ||
            g->cursor != 1 + (unsigned)i || p->selected != a || g->hint_used || !on_disk())
            return false;
    if (!chord(win, 'Z', IM_MOD_CTRL) || p->colour[a] != 3 || !type(win, '0' + g->answer[a]) || !g->started)
        return false;
    // Start again: the clock stands still, and nothing changes until Start and a written file.
    static Position before;
    before = *p;
    unsigned cursor = g->cursor;
    for (int no = 0; no < 2; no++) {
        if (!pick(win, way, MORE, START_AGAIN, 0, false) || !question_shown(&view) || g->started)
            return false;
        repaint(win, canvas);
        type(win, '5');
        type(win, 'P');
        if (no)
            break;
        if (!reply(win, way, IM_DIALOG_CLOSE) || question_shown(&view) || !g->started || !same(&before, p) ||
            g->cursor != cursor || !on_disk())
            return false;
    }
    im_file_lock *lock = hold();
    bool kept = lock && reply(win, way, IM_DIALOG_PRIMARY) && question_shown(&view) &&
                view.question.ask.warning && same(&before, p) && g->cursor == cursor && !g->started;
    im_file_lock_release(lock);
    if (!kept || !on_disk())
        return false;
    repaint(win, canvas);
    view.lock = 5;
    view.notes = true;
    file.current.credited = false;
    Save *s = &file.current;
    uint32_t streak = s->streak.count;
    uint64_t solved = s->stats[s->level].solved;
    if (!reply(win, way, IM_DIALOG_PRIMARY) || question_shown(&view) || g->cursor || g->used || g->elapsed ||
        g->started || view.lock || view.notes || memcmp(p->grid, clues, 81) || memcmp(g->clues, clues, 81) ||
        p->selected != a || s->streak.count != streak || s->stats[s->level].solved != solved || !on_disk())
        return false;
    for (int i = 0; i < 81; i++)
        if (p->notes[i] || p->colour[i] || p->excluded[i])
            return false;
    return !failed && restored.current.origin == s->origin && restored.current.level == s->level &&
           restored.current.seed == s->seed;
}
/* By a finger on the page, until the box that `i` names is between the row and the foot. */
static im_rect page_box(int i) {
    if (i < 81)
        return grid_cell(view.grid, i);
    for (int k = 0; k < view.count + view.key_count; k++)
        if (element(&view, k)->button == (Command)(i - 81))
            return element(&view, k)->box;
    return (im_rect){0};
}
static bool in_room(im_rect r) {
    im_rect room = view.page.room;
    return r.bottom && r.top >= room.top && r.bottom <= room.bottom;
}
static int size_fail;
#define FAIL_SIZE() do { if (!size_fail) size_fail = __LINE__; return false; } while (0)
static bool bring(im_window *win, im_canvas *canvas, int i) {
    for (int n = 0; n < 12 && !in_room(page_box(i)); n++) {
        int way = page_box(i).top < view.page.room.top ? 8 : -8;
        uint32_t t = (uint32_t)now();
        if (!t)
            t = 1;
        im_event e = {.kind = IM_TOUCH_DOWN,
                      .pointer_kind = IM_POINTER_KIND_TOUCH,
                      .pointer_id = 7,
                      .timestamp_ms = t,
                      .x = (int)(160LL * view.scale / IM_ONE),
                      .y = (int)(240LL * view.scale / IM_ONE)};
        native_event(win, &e);
        e.kind = IM_TOUCH_MOVE;
        for (int k = 0; k < 6; k++) {
            im_fixed before = view.page.offset;
            e.timestamp_ms += 40;
            e.y += (int)((int64_t)way * view.scale / IM_ONE);
            bool paints = native_event(win, &e);
            if (view.page.offset != before && !paints)
                FAIL_SIZE(); // the page has moved, and nobody would see it
        }
        e.kind = IM_TOUCH_UP;
        e.timestamp_ms += 40;
        if (!native_event(win, &e) || view.pressed)
            FAIL_SIZE();
        repaint(win, canvas);
        // A tap on a page that still glides only stops it, so the next one comes when it stands.
        for (int k = 0; view.page.run.active; k++) {
            if (k == 500)
                FAIL_SIZE();
            im_thread_sleep_ms(5);
            repaint(win, canvas);
        }
    }
    if (!in_room(page_box(i)) || failed)
        FAIL_SIZE();
    return true;
}
/* While one device has the window, an event of any other is a fault of the test. */
static bool (*any_event)(im_window *, const im_event *);
static int only;
static bool mixed;
static bool one_device(im_window *win, const im_event *e) {
    bool key = e->kind == IM_KEY_DOWN || e->kind == IM_KEY_UP;
    bool finger = (e->kind == IM_TOUCH_DOWN || e->kind == IM_TOUCH_MOVE || e->kind == IM_TOUCH_UP) &&
                  e->pointer_kind == IM_POINTER_KIND_TOUCH;
    mixed = mixed || !(only == 3 ? key : finger);
    return any_event(win, e);
}
/* The commands that this device has given, and those that the page has shown it and would have taken. */
static uint64_t reached, offered;
static void take_stock(im_window *win, im_canvas *canvas) {
    repaint(win, canvas);
    if (question_shown(&view) || menu_shown(&view))
        return;
    for (int i = 0; i < view.count + view.key_count; i++) {
        Command c = element(&view, i)->button;
        if (c && c != CELL && command_enabled(&view, c))
            offered |= 1ULL << c;
    }
}
/* A finger scrolls to the control and taps it. The keyboard goes there with Tab, and then it is in view. */
static bool use(im_window *win, im_canvas *canvas, int way, Command c) {
    take_stock(win, canvas);
    if (way == 3) {
        for (int i = 0; view.focus != c; i++) {
            if (i == 40 || !type(win, 9))
                FAIL_SIZE();
            take_stock(win, canvas);
        }
    }
    bool pinned = false;
    for (int i = 0; i < view.count; i++)
        pinned = pinned || (view.nodes[i].button == c && view.nodes[i].pinned);
    if (!pinned && !(way == 3 ? in_room(page_box(81 + c)) : bring(win, canvas, 81 + c)))
        FAIL_SIZE();
    if (!(way == 3 ? type(win, 13) : act(win, way, c)))
        FAIL_SIZE();
    take_stock(win, canvas);
    reached |= 1ULL << c;
    if (failed)
        FAIL_SIZE();
    return true;
}
static bool square(im_window *win, im_canvas *canvas, int way, int i) {
    if (way != 3 && !bring(win, canvas, i))
        FAIL_SIZE();
    if (way == 3 && view.game->board.selected == i && !type(win, i % 9 == 8 ? 37 : 39))
        FAIL_SIZE(); // it is chosen already, and keys show the square that they come to
    // What the last digit had to say waited for a second tap. It is shown after this one, and a finger comes
    // back.
    bool waited = page_waits(&view), there = choose(win, way, i);
    take_stock(win, canvas);
    if (!(there && (in_room(page_box(i)) || (way != 3 && waited && bring(win, canvas, i)))))
        FAIL_SIZE();
    return true;
}
/* A tap beside the menu, or Escape. */
static bool leave_menu(im_window *win, int way) {
    if (way == 3)
        return type(win, 27);
    im_rect m = view.menus.box, r = {4 * IM_ONE, view.client_height - 12 * IM_ONE, 12 * IM_ONE, 0};
    if (m.bottom > r.top && m.left < r.right)
        r.top = title_height(&view) + 2 * IM_ONE;
    r.bottom = r.top + 8 * IM_ONE;
    return !(m.bottom > r.top && m.top < r.bottom && m.left < r.right) &&
           press(win, IM_POINTER_KIND_TOUCH, r, view.scale);
}
/* Each command that the page can show, given by one device and nothing else, in a window of 320 x 480. */
static bool every_control(im_window *win, im_canvas *canvas, int way) {
    static const Command tools[] = {TOOL_UNDO, TOOL_REDO, TOOL_ERASE, TOOL_NOTES, TOOL_NOTES};
    static Save save;
    static Proof proofs[2];
    Game *g = view.game;
    Position *p = &g->board;
    reached = offered = 0;
    bool been[81] = {0};
    if (way == 3) // the arrows through every square: 81 different ones are all of them
        for (int i = 0; i < 81; i++) {
            if (!type(win, i % 9 == 8 ? 40 : 39) || !in_room(page_box(p->selected)) || been[p->selected])
                FAIL_SIZE();
            been[p->selected] = true;
            take_stock(win, canvas);
        }
    int free = -1;
    for (int i = 80; i >= 0; i--) {
        if (way != 3 && !square(win, canvas, way, i))
            FAIL_SIZE();
        free = g->clues[i] ? free : i;
    }
    if (free < 0 || !square(win, canvas, way, free) || (p->grid[free] && !use(win, canvas, way, TOOL_ERASE)))
        FAIL_SIZE();
    for (int d = 1; d <= 9; d++)
        if (key_enabled(&view, DIGIT_1 + d - 1) &&
            (!use(win, canvas, way, DIGIT_1 + d - 1) || p->grid[free] != d))
            FAIL_SIZE();
    for (int i = 0; i < 5; i++)
        if (!use(win, canvas, way, tools[i]) || view.feedback != tools[i])
            FAIL_SIZE();
    if (p->grid[free] || view.notes)
        FAIL_SIZE();
    // A message and each of its buttons: Close, and the next step of a hint.
    if (!use(win, canvas, way, TOOL_CHECK) || !message_shown(&view) || !use(win, canvas, way, SAY_CLOSE) ||
        message_shown(&view) || !use(win, canvas, way, TOOL_HINT) || view.hint.stage != HINT_WHERE ||
        !use(win, canvas, way, SAY_NEXT) || view.hint.stage != HINT_WHY ||
        !use(win, canvas, way, SAY_CLOSE) || message_shown(&view))
        FAIL_SIZE();
    // New puzzle asks first, and Cancel keeps this one.
    if (!use(win, canvas, way, NEW_GAME) || !question_shown(&view) || !reply(win, way, IM_DIALOG_CLOSE) ||
        question_shown(&view))
        FAIL_SIZE();
    static const Command rows[] = {DIFFICULTY, MORE};
    for (int i = 0; i < 2; i++)
        if (!use(win, canvas, way, rows[i]) || !menu_shown(&view) || !leave_menu(win, way) ||
            menu_shown(&view))
            FAIL_SIZE();
    if (!use(win, canvas, way, PAUSE) || !g->paused || !in_room(page_box(81 + RESUME)) ||
        !use(win, canvas, way, RESUME) || g->paused)
        FAIL_SIZE();
    // To the end, for the two buttons of the result. The puzzle comes back for what follows.
    save = file.current;
    memcpy(proofs, file.proofs, sizeof proofs);
    for (int i = 0; i < 81; i++) {
        int d = g->answer[i];
        if (g->clues[i] || p->grid[i] == d)
            continue;
        if (!square(win, canvas, way, i) ||
            !(way == 3 ? type(win, '0' + d) : use(win, canvas, way, DIGIT_1 + d - 1)) || p->grid[i] != d)
            FAIL_SIZE();
    }
    int level = file.current.origin == GENERATED ? file.current.level : EASY;
    if (!view.result || !use(win, canvas, way, SAY_STATISTICS) || !question_shown(&view) ||
        !reply(win, way, IM_DIALOG_CLOSE) || question_shown(&view) || !use(win, canvas, way, SAY_NEW) ||
        !arrives(GENERATED, level))
        FAIL_SIZE();
    // A puzzle of one's own: every digit and Cancel, and then the clues of the first puzzle and Start.
    for (int start = 0; start < 2; start++) {
        if (!pick(win, way, DIFFICULTY, PICK_OWN, 0, false))
            FAIL_SIZE();
        take_stock(win, canvas);
        if (question_shown(&view) && !reply(win, way, IM_DIALOG_PRIMARY))
            FAIL_SIZE();
        take_stock(win, canvas);
        if (!view.entering)
            FAIL_SIZE();
        for (int i = 0; i < (start ? 81 : 9); i++) {
            int d = start ? save.game.clues[i] : i + 1;
            if (d && (!square(win, canvas, way, i) || !use(win, canvas, way, DIGIT_1 + d - 1) ||
                      view.game->clues[i] != d))
                FAIL_SIZE();
        }
        if (!use(win, canvas, way, start ? OWN_START : OWN_CANCEL) || view.entering)
            FAIL_SIZE();
    }
    if (!arrives(OWN_PUZZLE, file.current.level) || memcmp(g->clues, save.game.clues, 81) ||
        !use(win, canvas, way, SAY_CLOSE))
        FAIL_SIZE();
    file.current = save;
    memcpy(file.proofs, proofs, sizeof proofs);
    flow_identity(&flow);
    bool back = save_publish(&file) == SAVE_WRITTEN;
    take_stock(win, canvas);
    // All that the page has shown on the way, and every command that the program has for it.
    uint64_t wanted = offered | 1ULL << RESUME;
    for (int c = DIFFICULTY; c < PICK_LEVEL; c++)
        if (c != LOCK_CELL && c != CELL && c != COLOUR_CELL) // what is done to a square, and not controls
            wanted |= 1ULL << c;
    if (!(back && !failed && !(wanted & ~reached)))
        FAIL_SIZE();
    return true;
}
static bool reaches(im_window *win, im_canvas *canvas) {
    settle(win);
    repaint(win, canvas);
    if (canvas->width != 320 || canvas->height != 480 || !page_scrolls(&view))
        FAIL_SIZE();
    any_event = native_event;
    native_event = one_device;
    mixed = false;
    bool all = true;
    for (int i = 0; i < 2 && all; i++) {
        only = i ? 3 : IM_POINTER_KIND_TOUCH;
        all = every_control(win, canvas, only);
    }
    native_event = any_event;
    if (!(all && !mixed))
        FAIL_SIZE();
    return true;
}
/* The largest frame that Windows asked for since the test began to count, and how often it was frames_of. */
static struct {
    bool on;
    int width, height, times;
} frames_of;
static void count_frame(const im_canvas *canvas) {
    if (!frames_of.on || canvas->width < frames_of.width || canvas->height < frames_of.height)
        return;
    if (canvas->width != frames_of.width || canvas->height != frames_of.height)
        frames_of.times = 0;
    frames_of.width = canvas->width;
    frames_of.height = canvas->height;
    frames_of.times++;
}
/* What the test does with the window comes between the turns. The digit played in the first stands in all. */
static bool every_size(im_window *win, im_canvas *canvas, int turn) {
    static Position kept;
    size_fail = 0;
    repaint(win, canvas);
    if (!turn) {
        if (!reaches(win, canvas))
            return false;
        int i = 0;
        while (view.game->clues[i])
            i++;
        if (!choose(win, 3, i) || (view.game->board.grid[i] && !type(win, 8)) || !type(win, '5'))
            FAIL_SIZE();
        settle(win);
        native_event(win, &(im_event){.kind = IM_KEY_DOWN, .key = 0x23});
        repaint(win, canvas);
        kept = view.game->board;
        if (!(kept.grid[i] == 5 && view.page.limit && view.page.offset == view.page.limit))
            FAIL_SIZE();
        return true;
    }
    if (memcmp(&kept, &view.game->board, sizeof kept))
        FAIL_SIZE();
    if (turn == 1) { // higher, and still too low
        if (!(page_scrolls(&view) && view.page.offset == view.page.limit))
            FAIL_SIZE();
        return true;
    }
    if (turn == 2) { // maximised, or as high as the page
        if (!(!page_scrolls(&view) && !view.page.offset))
            FAIL_SIZE();
        return true;
    }
    // The page's own size on a screen that is too low for a message, and then without the message.
    low_screen = true;
    bool ok = act(win, 0, TOOL_CHECK) && message_shown(&view);
    native_event(win, &(im_event){.kind = IM_THEME_CHANGED});
    repaint(win, canvas);
    ok = ok && win->height == 656 && page_scrolls(&view) && own_size && !failed &&
         bring(win, canvas, 81 + SAY_CLOSE) && act(win, 0, SAY_CLOSE);
    native_event(win, &(im_event){.kind = IM_THEME_CHANGED});
    repaint(win, canvas);
    low_screen = false;
    if (!(ok && win->height == 656 && !page_scrolls(&view) && own_size && !failed))
        FAIL_SIZE();
    return true;
}
/* A change of Windows in the middle of something. The next frame is the one that a new page would have, and
   what was typed, played or being made is as before. */
enum { HELD, FINGER, RUNNING, MENU, DAYS, DIALOG, MAKING, TYPING, MOMENTS };
enum { BY_TEXT, BY_CONTRAST, BY_STILL, BY_SCALE, BY_ROOM };
/* What the person has done and been told, copied before the change. The page that is drawn anew to compare
   gets these from the window itself, so it cannot tell that the change has lost one. */
typedef struct {
    Game *at, game; /* with its whole history */
    int lock, title, level, hint_cell;
    bool notes, result, entering;
    char said[sizeof view.said], strong[sizeof view.strong];
    Hint hint;
} Play;
static struct {
    Play play, now; /* before the moment, and in it */
    Command focus;
    FlowStep step;
    int owner, row, year, month, answer, picked_level;
    Date chosen, picked_day;
    const char *question;
    im_rect at;
} stood;
static void keep_play(Play *p) {
    memset(p, 0, sizeof *p);
    p->at = view.game;
    memcpy(&p->game, view.game, sizeof p->game);
    p->game.elapsed = p->game.last = 0; // the clock goes on
    p->lock = view.lock;
    p->title = view.title;
    p->level = view.level;
    p->hint_cell = view.hint_cell;
    p->notes = view.notes;
    p->result = view.result;
    p->entering = view.entering;
    memcpy(p->said, view.said, sizeof p->said);
    memcpy(p->strong, view.strong, sizeof p->strong);
    memcpy(&p->hint, &view.hint, sizeof p->hint);
}
static const char *lost; /* what the change has taken, for the message of the test */
static bool stays(bool ok, const char *what) {
    if (!ok && !lost)
        lost = what;
    return ok;
}
static bool play_stands(const Play *before) {
    static Play is;
    keep_play(&is);
    // A digit held for half a second locks, change or no change.
    if (view.hold_locked && view.lock == view.lock_held && view.lock_before == before->lock)
        is.lock = before->lock;
    return stays(is.at == before->at && !memcmp(&is.game, &before->game, sizeof is.game), "the game") &&
           stays(is.notes == before->notes, "notes") && stays(is.lock == before->lock, "the lock") &&
           stays(!memcmp(is.said, before->said, sizeof is.said), "the message") &&
           stays(!memcmp(&is.hint, &before->hint, sizeof is.hint) && is.hint_cell == before->hint_cell,
                 "the hint") &&
           stays(!memcmp(&is, before, sizeof is), "the rest of the play");
}
/* A number played, a hint that is told, notes on and a digit locked. Without `told` the page has its own
 * height. */
static bool in_play(im_window *win, bool told) {
    Game *g = view.game;
    int a = 0, n = 1;
    while (g->clues[a])
        a++;
    for (int i = 0; i < HISTORY && game_check(g).wrong; i++)
        if (!stays(chord(win, 'Z', IM_MOD_CTRL), "undo before it"))
            return false;
    if (!stays(choose(win, 3, a), "the square before it"))
        return false;
    if ((view.notes && !type(win, 'N')) || (!g->board.grid[a] && !type(win, '0' + g->answer[a])) ||
        !type(win, 'N') || !view.notes)
        return stays(false, "notes before it"); // a game that has begun is asked for
    while (n < 9 && !key_enabled(&view, DIGIT_1 + n))
        n++;
    im_event lock = {.kind = IM_KEY_DOWN, .key = '1' + n, .mods = IM_MOD_SHIFT, .physical_shift = true};
    if (view.lock != n + 1 && !native_event(win, &lock))
        return stays(false, "the lock before it");
    if (told ? !type(win, 'H') : message_shown(&view) && !act(win, 3, SAY_CLOSE))
        return stays(false, "the message before it");
    return stays(view.lock == n + 1 && g->cursor && message_shown(&view) == told &&
                     (view.hint_cell >= 0) == told,
                 "the play before it");
}
static im_event finger;
static int pulled; /* how far the finger has come */
static void drag(im_window *win, im_event_kind kind, int up) {
    finger.kind = kind;
    finger.pointer_kind = IM_POINTER_KIND_TOUCH;
    finger.pointer_id = 7;
    finger.x = (int)(160LL * view.scale / IM_ONE);
    finger.y = (int)((int64_t)(300 - up) * view.scale / IM_ONE);
    finger.timestamp_ms = (uint32_t)now();
    native_event(win, &finger);
}
static bool set_up(im_window *win, im_canvas *canvas, int moment, bool told) {
    if (!in_play(win, told))
        return false;
    repaint(win, canvas);
    keep_play(&stood.play);
    if (moment <= RUNNING)
        native_event(win, &(im_event){.kind = IM_KEY_DOWN, .key = moment == HELD ? 0x23 : 0x24});
    repaint(win, canvas);
    bool ok = true;
    if (moment == HELD) {
        im_rect b = page_box(81 + DIGIT_1);
        im_event e = {.kind = IM_POINTER_DOWN, .pointer_kind = IM_POINTER_KIND_PEN, .pointer_id = 7};
        e.x = (int)((int64_t)(b.left + b.right) / 2 * view.scale / IM_ONE / IM_ONE);
        e.y = (int)((int64_t)(b.top + b.bottom) / 2 * view.scale / IM_ONE / IM_ONE);
        ok = native_event(win, &e) && view.pressed == DIGIT_1;
    } else if (moment <= RUNNING) {
        drag(win, IM_TOUCH_DOWN, 0);
        pulled = 40;
        for (int i = 1; i <= 5; i++) {
            im_thread_sleep_ms(8);
            drag(win, IM_TOUCH_MOVE, 8 * i);
        }
        ok = view.page.moving && view.page.offset > 0;
        if (moment == RUNNING) {
            drag(win, IM_TOUCH_UP, 40);
            ok = ok && view.page.run.active;
        }
    } else if (moment == MENU)
        ok = act(win, 1, DIFFICULTY) && menu_shown(&view);
    else if (moment == DAYS) {
        local = (im_local_date){2026, 12, 17};
        ok = pick(win, 1, DIFFICULTY, PICK_DAY, 0, true) && view.calendar.open;
    } else if (moment == TYPING) {
        ok = pick(win, 3, DIFFICULTY, PICK_OWN, 0, false);
        repaint(win, canvas);
        ok = ok && (!question_shown(&view) || reply(win, 3, IM_DIALOG_PRIMARY)) && view.entering &&
             choose(win, 3, 40) && type(win, '5') && view.game->clues[40] == 5;
        while (ok && view.focus != DIGIT_9)
            ok = type(win, 9);
    } else {
        im_mutex_lock(&flow.maker.lock);
        flow.maker.fill = slow_fill;
        slow = moment == MAKING;
        im_mutex_unlock(&flow.maker.lock);
        ok = pick(win, 3, DIFFICULTY, PICK_LEVEL, MASTER, false) && question_shown(&view);
        repaint(win, canvas);
        for (int i = 0; i < 40 && moment == MAKING; i++) { // what was still being made may have come
            im_mutex_lock(&flow.maker.lock);
            flow.maker.stock.count[MASTER] = 0;
            im_mutex_unlock(&flow.maker.lock);
            im_thread_sleep_ms(5);
        }
        if (moment == MAKING)
            ok = ok && reply(win, 3, IM_DIALOG_PRIMARY) && flow.step == FLOW_MAKING;
    }
    repaint(win, canvas);
    keep_play(&stood.now);
    stood.focus = view.focus;
    stood.step = flow.step;
    stood.owner = view.menus.owner;
    stood.row = view.menus.chosen;
    stood.year = view.calendar.year;
    stood.month = view.calendar.month;
    stood.chosen = view.calendar.focus;
    stood.question = view.question.ask.title;
    stood.answer = view.question.dialog.focus;
    stood.picked_level = view.picked_level;
    stood.picked_day = view.picked_day;
    stood.at = page_box(81 + DIGIT_1);
    return ok && !failed;
}
/* The first frame after the change is the one of a view that has never drawn another: only what the game, the
   person and Windows have said is given to it, and what it has laid out, found under the pointer, cut or kept
   of its own is left out. Both have the same moment, so that the clock and what moves are the same too. */
static bool as_new(im_window *win, const im_canvas *one) {
    static View fresh;
    static uint32_t *pixels;
    static size_t room;
    size_t n = (size_t)one->width * one->height;
    if (n > room) {
        im_free(pixels);
        pixels = im_alloc((room = n) * 4);
    }
    if (!pixels || !view_init(&fresh, view.game))
        return false;
#define GIVE(what) fresh.what = view.what
    GIVE(check), GIVE(hint), GIVE(feedback), GIVE(hint_cell), GIVE(peers), GIVE(same), GIVE(clashes);
    GIVE(hide_counts), GIVE(hide_timer), GIVE(title), GIVE(level), GIVE(lock), GIVE(notes), GIVE(entering);
    GIVE(result), GIVE(vacant), GIVE(best_ms), GIVE(times_said), GIVE(day), GIVE(picked_level),
        GIVE(picked_day);
    memcpy(fresh.said, view.said, sizeof view.said);
    memcpy(fresh.strong, view.strong, sizeof view.strong);
    GIVE(focus), GIVE(keyboard), GIVE(grid_keyboard), GIVE(focus_lost), GIVE(last_tap), GIVE(last_device);
    GIVE(down_ms);
    GIVE(hovers), GIVE(hover_x), GIVE(hover_y), GIVE(hover_contact), GIVE(hover_device);
    GIVE(native_left), GIVE(native_right), GIVE(now_ms), GIVE(text_scale), GIVE(reduced), GIVE(own_size);
    GIVE(menus), GIVE(calendar), GIVE(question), GIVE(cards), GIVE(setting), GIVE(setting_to);
    GIVE(page.offset), GIVE(page.run), GIVE(page.touch), GIVE(page.touched), GIVE(page.moving);
    GIVE(page.dragged), GIVE(page.contact);
    GIVE(page.known), GIVE(page.paused), GIVE(page.played), GIVE(page.said), GIVE(page.focus);
    GIVE(page.square), GIVE(page.seen), GIVE(page.was), GIVE(page.stood); // what it has shown so far
    memset(fresh.menus.rows, 0, sizeof fresh.menus.rows);
    fresh.menus.box = fresh.calendar.box = (im_rect){0};
    fresh.question.laid_for = (im_rect){0};
    im_appearance system;
    if (!snapshot(win, &system)) // what this test lets Windows say
        return false;
    Style style;
    Preferences prefs = {0};
    known_settings(&prefs);
    appearance(&style, &system, prefs.theme);
    im_surface s = {.pixels = pixels,
                    .width = one->width,
                    .height = one->height,
                    .stride = one->width,
                    .scale = (im_fixed)(one->scale * IM_ONE)};
    // What is pressed was pressed on what stands here, so the view has to have that first.
    bool active = im_window_is_active(win);
    bool drawn_once = render(&fresh, &s, &style, active, win->backdrop_active);
    GIVE(pressed), GIVE(held), GIVE(key), GIVE(contact), GIVE(device), GIVE(target);
#undef GIVE
    bool same_frame = drawn_once && render(&fresh, &s, &style, active, win->backdrop_active) &&
                      !memcmp(pixels, one->pixels, n * 4);
    view_release(&fresh);
    return same_frame;
}
static bool stands(im_window *win, im_canvas *canvas, int moment, int kind) {
    im_canvas first = repaint(win, canvas);
    if (!stays(as_new(win, &first), "the frame of a new page"))
        return false;
    bool closes = kind == BY_SCALE, menu = moment == MENU || moment == DAYS;
    bool asked = moment == DIALOG || moment == MAKING;
    const Calendar *days = &view.calendar;
    if (failed || !play_stands(&stood.now) || !stays(flow.step == stood.step, "the step") ||
        !stays(view.picked_level == stood.picked_level &&
                   !memcmp(&view.picked_day, &stood.picked_day, sizeof stood.picked_day),
               "what was picked") ||
        !stays((menu && closes) || view.focus == stood.focus, "the focus") ||
        !stays(!menu || closes || (view.menus.owner == stood.owner && view.menus.chosen == stood.row),
               "the menu") ||
        !stays(moment != DAYS || closes ||
                   (days->year == stood.year && days->month == stood.month &&
                    !memcmp(&days->focus, &stood.chosen, sizeof stood.chosen)),
               "the calendar") ||
        !stays(!asked || (view.question.ask.title == stood.question &&
                          (int)view.question.dialog.focus == stood.answer),
               "the question"))
        return false;
    im_rect at = page_box(81 + DIGIT_1);
    switch (moment) {
    case HELD:
        if ((view.pressed == DIGIT_1) != (!closes && !memcmp(&at, &stood.at, sizeof at)))
            return stays(false, "the moment");
        break;
    case FINGER:
        if (kind < BY_SCALE) { // the finger goes on
            im_fixed was = view.page.offset;
            drag(win, IM_TOUCH_MOVE, pulled += 10);
            if (view.page.offset <= was && view.page.offset != view.page.limit)
                return stays(false, "the moment");
        } else if (kind == BY_SCALE && view.page.touched)
            return stays(false, "the moment");
        break;
    case RUNNING:
        if (kind >= BY_STILL && view.page.run.active)
            return stays(false, "the moment");
        break;
    case MENU:
    case DAYS:
        if ((moment == MENU ? menu_shown(&view) : view.calendar.open) == closes)
            return stays(false, "the moment");
        break;
    case DIALOG:
        if (!question_shown(&view) || view.question.ask.moving)
            return stays(false, "the moment");
        break;
    case MAKING:
        if (!question_shown(&view) || !view.question.ask.moving || flow.step != FLOW_MAKING)
            return stays(false, "the moment");
        break;
    case TYPING:
        if (!view.entering || view.game->clues[40] != 5 || view.focus != DIGIT_9 ||
            !in_room(page_box(81 + DIGIT_9)))
            return stays(false, "the moment");
    }
    return stays((kind == BY_ROOM) == !page_scrolls(&view), "the height");
}
static bool put_away(im_window *win, im_canvas *canvas, int moment, bool last) {
    if (moment == HELD) {
        native_event(
            win,
            &(im_event){.kind = IM_POINTER_CANCEL, .pointer_kind = IM_POINTER_KIND_PEN, .pointer_id = 7});
    } else if (moment == FINGER)
        drag(win, IM_TOUCH_CANCEL, pulled);
    else if (moment == RUNNING)
        native_event(win, &(im_event){.kind = IM_KEY_DOWN, .key = 0x24});
    else if (moment == MENU || moment == DAYS) {
        for (int i = 0; i < 2 && (menu_shown(&view) || view.calendar.open); i++)
            type(win, 27); // the calendar goes back to its menu
    } else if (moment == TYPING) {
        if (!act(win, 3, OWN_CANCEL) || view.entering)
            return false;
    } else if (moment == MAKING && last) { // it ends once, with its puzzle
        slow = false;
        if (!arrives(GENERATED, MASTER))
            return false;
    } else if (!reply(win, 3, IM_DIALOG_CLOSE))
        return false;
    slow = false;
    repaint(win, canvas);
    if (!(moment == MAKING && last) && !play_stands(&stood.play))
        return false; // what was put aside has come back whole
    return stays(!menu_shown(&view) && !view.calendar.open && !question_shown(&view) && !view.pressed,
                 "the page after it") &&
           !failed;
}
/* Three of the changes are made here. The other two are made by the test between the phases. */
static bool amid(im_window *win, im_canvas *canvas, int moment, int phase) {
    if (phase == 0) {
        for (int kind = BY_TEXT; kind <= BY_STILL; kind++) {
            if (!set_up(win, canvas, moment, true))
                return false;
            for (int back = 0; back < 2; back++) {
                text_size = kind == BY_TEXT && !back ? 200 : 0;
                in_contrast = kind == BY_CONTRAST && !back;
                stands_still = kind == BY_STILL && !back;
                native_event(win, &(im_event){.kind = IM_THEME_CHANGED});
                if (!stands(win, canvas, moment, kind == BY_STILL && back ? BY_CONTRAST : kind))
                    return false;
                if (moment == HELD && !view.pressed)
                    stood.at = (im_rect){0}; // it was given up, and does not come back
            }
            if (!put_away(win, canvas, moment, false))
                return false;
        }
        return set_up(win, canvas, moment, true);
    }
    if (phase == 2) // in a window as high as the page without a message
        return set_up(win, canvas, moment, false);
    return stands(win, canvas, moment, phase == 1 ? BY_SCALE : BY_ROOM) &&
           put_away(win, canvas, moment, phase == 3);
}
/* From a new game to each of the 14 states of the design, by input alone. */
static bool start_level(im_window *win, im_canvas *canvas, int level) {
    if (!stocked(level) || !pick(win, 3, DIFFICULTY, PICK_LEVEL, level, false))
        return false;
    repaint(win, canvas);
    if (question_shown(&view) && !reply(win, 3, IM_DIALOG_PRIMARY))
        return false;
    bool ok = arrives(GENERATED, level) && !message_shown(&view);
    repaint(win, canvas);
    return ok;
}
static bool reach(im_window *win, im_canvas *canvas, int state) {
    Game *g = view.game;
    Position *p = &g->board;
    if (!start_level(win, canvas, state == 1 || state == 2 ? MEDIUM : EASY))
        return false;
    int empty[81], n = 0, i = 0;
    for (; i < 81; i++)
        if (!g->clues[i])
            empty[n++] = i;
    if (!choose(win, 3, empty[1]) || !type(win, '0' + g->answer[empty[1]]) || !g->started)
        return false;
    switch (state) {
    case 0: // three notes in a square, and a chosen square with its number
        if (!choose(win, 0, empty[0]) || !act(win, 0, TOOL_NOTES) || !act(win, 1, DIGIT_1) ||
            !act(win, 2, (Command)(DIGIT_1 + 1)) || !act(win, 0, TOOL_NOTES) || p->notes[empty[0]] != 6)
            return false;
        return choose(win, 1, empty[1]) && p->grid[p->selected] == g->answer[empty[1]];
    case 1:
        if (!pick(win, 0, MORE, FILL_CELLS, 0, false))
            return false;
        for (i = 0; i < n; i++)
            if (!p->notes[empty[i]] != (i == 1))
                return false;
        return true;
    case 2:
        return act(win, 1, TOOL_HINT) && view.hint_cell >= 0 && p->selected == view.hint_cell &&
               act(win, 0, SAY_NEXT) && view.hint_cell >= 0 && message_shown(&view);
    case 3: { // a digit that its own row has already
        int row = empty[0] / 9, k = row * 9;
        while (!g->clues[k] || !key_enabled(&view, DIGIT_1 + g->clues[k] - 1))
            k++;
        if (!choose(win, 2, empty[0]) || !type(win, '0' + g->clues[k]) || !act(win, 0, TOOL_CHECK))
            return false;
        return grid_clash(&view, empty[0]) >= 0 && message_shown(&view);
    }
    case 4:
        for (i = 0; i < n; i++)
            if (i != 1 && (!choose(win, 3, empty[i]) || !type(win, '0' + g->answer[empty[i]])))
                return false;
        return p->solved && view.result && message_shown(&view);
    case 5:
        return act(win, 0, PAUSE) && g->paused;
    case 6:
        if (!pick(win, 1, DIFFICULTY, PICK_OWN, 0, false))
            return false;
        repaint(win, canvas);
        return reply(win, 1, IM_DIALOG_PRIMARY) && view.entering && choose(win, 0, 1) && type(win, '3') &&
               choose(win, 0, 2) && type(win, '4') && view.game->clues[1] == 3 && view.game->clues[2] == 4;
    case 7:
        for (i = 0; i < 3; i++) {
            if (!choose(win, 0, empty[2 + i]))
                return false;
            for (int k = 0; k <= i; k++)
                if (!type(win, 'C'))
                    return false;
        }
        for (i = 0; !key_enabled(&view, DIGIT_1 + i);)
            i++;
        native_event(
            win,
            &(im_event){.kind = IM_KEY_DOWN, .key = '1' + i, .mods = IM_MOD_SHIFT, .physical_shift = true});
        return view.lock == i + 1 && p->colour[empty[2]] == 1 && p->colour[empty[3]] == 2 &&
               p->colour[empty[4]] == 3;
    case 8:
        return act(win, 0, NEW_GAME) && question_shown(&view) && !g->started;
    case 9:
    case 10:
        return act(win, 1, state == 9 ? DIFFICULTY : MORE) && menu_shown(&view) &&
               view.menus.owner == (state == 9 ? DIFFICULTY : MORE);
    default:
        return pick(win, 2, MORE,
                    state == 11   ? PICK_STATISTICS
                    : state == 12 ? PICK_HELP
                                  : PICK_SETTINGS,
                    0, false) &&
               question_shown(&view) && !g->started;
    }
}
/* The switches as the drawing has them, by input as well. */
static bool as_drawn(im_window *win, im_canvas *canvas) {
    if (!pick(win, 0, MORE, PICK_SETTINGS, 0, false))
        return false;
    repaint(win, canvas);
    for (int i = SET_CLASHES; i < SETTINGS; i++)
        if (view.cards.switches[i].is_on != (i != SET_CHECK) &&
            (!control(win, 0, i) || view.cards.switches[i].is_on != (i != SET_CHECK)))
            return false;
    return reply(win, 0, IM_DIALOG_CLOSE);
}
/* What the state shows, for the test to compare with the design. */
static void show(im_window *win, im_canvas *canvas, int state) {
    static Element over[MENU_NODES + 1 + QUESTION_NODES];
    im_text line = {0};
    bool ok = (state || as_drawn(win, canvas)) && reach(win, canvas, state);
    repaint(win, canvas);
    if (ok && !failed) {
        int n = menu_elements(&view, over);
        n += question_elements(&view, over + n);
        for (int i = 0; i < view.count + view.key_count; i++) {
            im_add(&line, element(&view, i)->name);
            im_add(&line, "\t");
        }
        for (int i = 0; i < n; i++) {
            im_add(&line, over[i].name);
            im_add(&line, "\t");
        }
    }
    im_add(&line, "\n");
    im_print(line.data);
    im_text_free(&line);
    // And back to the game, in which the next one begins.
    for (int i = 0; i < 2; i++)
        if (menu_shown(&view) || question_shown(&view) || view.game->paused)
            type(win, 27);
    if (view.entering)
        act(win, 0, OWN_CANCEL);
    view.lock = 0;
    repaint(win, canvas);
}
static int daily_fail;
#define FAIL_DAILY() do { daily_fail = __LINE__; return false; } while (0)
static bool daily_probe(im_window *win, bool tomorrow, bool by_hint) {
    daily_fail = 0;
    local = (im_local_date){2024, 2, 29};
    Date day = {2024, 2, 29};
    Daily d;
    if (daily_make(day, day, DEFAULT_WORK.attempts, &d) != MAKE_OK)
        FAIL_DAILY();
    Save *s = &file.current;
    memset(s, 0, sizeof *s);
    s->origin = DAILY_PUZZLE;
    s->seed = d.puzzle.seed;
    s->level = view.level = d.puzzle.level;
    s->opened = s->selected = day;
    Game *g = &s->game;
    if (game_init(g, d.puzzle.grid) != SOLVE_UNIQUE)
        FAIL_DAILY();
    int last = 80;
    while (last >= 0 && g->clues[last])
        last--;
    if (last < 0)
        FAIL_DAILY();
    for (int i = 0; i < last; i++)
        if (!g->clues[i]) {
            g->board.selected = i;
            if (game_edit(g, PLACE, g->answer[i], now()) != CHANGED)
                FAIL_DAILY();
        }
    int earlier = 0;
    while (earlier < last && (g->clues[earlier] || g->answer[earlier] == g->answer[last]))
        earlier++;
    if (earlier == last)
        FAIL_DAILY();
    g->board.selected = earlier;
    if (game_edit(g, PLACE, g->answer[last], now()) != CHANGED)
        FAIL_DAILY();
    g->board.selected = last;
    layout(&view);
    if (!send_button(win, DIGIT_1 + g->answer[earlier] - 1, true) || view.move != FULL_WRONG ||
        g->board.selected != earlier || file.dirty || memcmp(view.said, "2 numbers are wrong. ", 21))
        FAIL_DAILY();
    if (!send_button(win, TOOL_UNDO, true) || !send_button(win, TOOL_UNDO, true))
        FAIL_DAILY();
    g->board.selected = last;
    if (save_publish(&file) != SAVE_WRITTEN)
        FAIL_DAILY();
    memset(&restored, 0, sizeof restored);
    if (save_open(&restored, 0) != SAVE_RESTORED)
        FAIL_DAILY();
    file = restored;
    unsigned history = g->cursor;
    view.lock = g->answer[last];
    layout(&view);
    local = (im_local_date){0};
    if (tomorrow)
        g->board.selected = earlier; // a refused tap does not even choose the square
    if (!(tomorrow ? tap_cell(win, last) : choose(win, 3, last) && type(win, '0' + g->answer[last])) ||
        view.move != NO_DATE || g->board.solved || g->cursor != history || file.dirty || s->credited ||
        !view.lock || g->board.selected != (tomorrow ? earlier : last))
        FAIL_DAILY();
    if (by_hint) { // where, why and the digit, and then a refusal that leaves the digit to be placed again
        view.notes = true;
        for (int i = 0; i < 4; i++)
            if (!act(win, i % 3, i ? SAY_NEXT : TOOL_HINT) || !view.notes || g->board.solved ||
                g->cursor != history)
                FAIL_DAILY();
        if (view.hint.stage != HINT_PLACE || view.hint_cell != last || s->credited || file.dirty ||
            !im_equal(view.said, "Windows gave no date. Place the last number again."))
            FAIL_DAILY();
    }
    local = tomorrow ? (im_local_date){2024, 3, 1} : (im_local_date){2024, 2, 29};
    unsigned streak = tomorrow ? 0 : 1;
    // Statistics without room for another time refuse it too, and nobody blames the date for that.
    Statistics had = s->stats[s->level];
    s->stats[s->level] = (Statistics){1, 0, UINT64_MAX, UINT64_MAX};
    if (by_hint    ? !act(win, 3, SAY_NEXT) || view.hint.stage != HINT_PLACE
        : tomorrow ? !tap_cell(win, last)
                   : !choose(win, 3, last) || !type(win, '0' + g->answer[last]))
        FAIL_DAILY();
    if ((!by_hint && view.move != BAD_MOVE) || g->board.solved || g->cursor != history || s->credited ||
        !im_equal(view.said, "This result could not be saved."))
        FAIL_DAILY();
    s->stats[s->level] = had;
    if (by_hint    ? !act(win, 3, SAY_NEXT)
        : tomorrow ? !tap_cell(win, last)
                   : !choose(win, 3, last) || !type(win, '0' + g->answer[last]))
        FAIL_DAILY();
    if ((!by_hint && view.move != FINISHED) || view.notes || !view.result || g->cursor != history + 1 ||
        view.lock || file.dirty || !s->credited || s->streak.count != streak)
        FAIL_DAILY();
    // The first of its level is the best, by hand and by a hint.
    uint64_t best_ms = s->stats[s->level].best_ms;
    if (view.best_ms != best_ms || memcmp(view.said, "That is your best ", 18))
        FAIL_DAILY();
    // After undo the clock goes on. The later end has its own time, beside the best that stands.
    if (!send_button(win, TOOL_UNDO, true) || view.move != CHANGED || view.result)
        FAIL_DAILY();
    g->elapsed += 65000;
    if (!send_button(win, TOOL_REDO, true) || view.move != FINISHED || file.dirty)
        FAIL_DAILY();
    char solved[sizeof view.strong], said[80], time[24], *end = clock_time(time, best_ms);
    memcpy(end, ".", 2);
    memcpy(solved, view.strong, sizeof solved);
    memcpy(said, view.said, sizeof said);
    if (g->elapsed < best_ms + 65000 || memcmp(said, "Your best ", 10) ||
        !im_equal(said + im_length(said) - im_length(time), time))
        FAIL_DAILY();
    end = clock_time(time, g->elapsed);
    memcpy(end, ".", 2);
    if (memcmp(solved, "Solved in ", 10) || !im_equal(solved + 10, time))
        FAIL_DAILY();
    memset(&restored, 0, sizeof restored);
    if (save_open(&restored, 0) != SAVE_RESTORED || !restored.current.credited ||
        restored.current.streak.count != streak || restored.current.stats[s->level].solved != 1 ||
        restored.current.stats[s->level].best_ms != best_ms)
        FAIL_DAILY();
    // Opened again it says the same.
    file = restored;
    message_clear(&view);
    begin();
    if (!im_equal(view.strong, solved) || !im_equal(view.said, said))
        FAIL_DAILY();
    // A record of no time at all is a record, and a level without one, as after a reset, has none.
    Statistics *stats = &file.current.stats[file.current.level], kept = *stats;
    stats->best_ms = 0;
    begin();
    bool good = im_equal(view.said + im_length(view.said) - 9, "is 00:00.");
    *stats = (Statistics){0};
    begin();
    good = good && im_equal(view.strong, solved) && im_equal(view.said, " ");
    *stats = kept;
    begin();
    if (!good)
        FAIL_DAILY();
    return true;
}

/* The drawn grid is the same, pixel for pixel, with a message as it was without one. */
static int device(im_fixed x, float scale) { return (int)((int64_t)x * (im_fixed)(scale * IM_ONE) >> 32); }
static bool same_grid(const im_canvas *canvas, bool shown) {
    enum { MOST = 2160 }; // as high as the screens are
    static uint32_t kept[MOST * MOST];
    static int side;
    int left = device(view.grid.left, canvas->scale), top = device(view.grid.top, canvas->scale);
    int wide = device(view.grid.right - view.grid.left, canvas->scale);
    if (wide > MOST)
        return false;
    if (shown && wide != side)
        return true; // on another screen since
    side = wide;
    // The background shows through the round corners, and it goes with the height of the window.
    int round = device(8 * IM_ONE, canvas->scale) + 1;
    // A window sized by hand has no room for both, and its page scrolls: only what is in sight is compared.
    im_rect room = view.page.room;
    int from = device(room.top, canvas->scale) + 1 - top, to = device(room.bottom, canvas->scale) - 1 - top;
    if (to < wide / 2 || from > wide / 2)
        return false;
    for (int y = from < 0 ? 0 : from; y < wide && y < to; y++) {
        int in = y < round || y >= wide - round ? round : 0;
        const uint32_t *row = canvas->pixels + (top + y) * canvas->width + left;
        if (!shown)
            memcpy(kept + y * wide, row, (size_t)wide * 4);
        else if (memcmp(kept + y * wide + in, row + in, (size_t)(wide - 2 * in) * 4))
            return false;
    }
    return true;
}

static void observe(im_window *win, im_canvas *canvas) {
    asked = canvas;
    asked_height = win->height;
    if (sample < 0) {
        native_paint(win, canvas);
        count_frame(canvas);
        if (recovery.armed) {
            bool transient_partial = !failed && !canvas->full_redraw && !drawn.whole;
            if (transient_partial) {
                recovery.pending_full = true;
            } else {
                bool ok = !failed && drawn.whole && as_whole(win, canvas);
                if (!recovery.saw_paint) {
                    recovery.saw_paint = true;
                    recovery.first_ok = ok;
                }
                if (ok)
                    recovery.pending_full = false;
                else
                    recovery.all_ok = false;
            }
        }
        if (alone && flow.step != FLOW_MAKING) {
            alone = false;
            im_print(flow.step == FLOW_UNMADE && question_shown(&view)                   ? "not made\n"
                     : flow.step == FLOW_REST && file.current.level == MASTER && !failed ? "arrived\n"
                                                                                         : "lost\n");
        }
        return;
    }
    int step = sample;
    came_wide = win->width;
    came_high = win->height;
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
        repaint(win, canvas);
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
    if (step == 10) {
        im_print(keeps(win, canvas) && effects(win) && solve_all(win) ? "solved in every way\n"
                                                                      : "not solved\n");
        sample = -1;
        win->active = active;
        win->backdrop_active = mica;
        return;
    }
    if (step == 13) { // the first drawing after another screen, and a message that has room only on the next
        view.scale = view.scale * 3 / 2;
        repaint(win, canvas);
        bool ok = im_window_set_max_size(win, 0, 700) && act(win, 0, TOOL_CHECK) && message_shown(&view) &&
                  win->height == 656 && im_window_set_max_size(win, 0, 0) &&
                  native_event(win, &(im_event){.kind = IM_THEME_CHANGED}) && win->height == 656 &&
                  native_event(win, &(im_event){.kind = IM_WINDOW_MOVED}) && win->height == 752 &&
                  act(win, 0, SAY_CLOSE) && win->height == 656;
        im_print(ok ? "room ok\n" : "room failed\n");
        sample = -1;
        win->active = active;
        win->backdrop_active = mica;
        return;
    }
    if (step == 12) {          // a message comes or goes, whatever size the window has
        view.keyboard = false; // the ring of the keyboard goes with the first press of the mouse
        native_event(win, &(im_event){.kind = IM_POINTER_LEAVE}); // and no square is under the pointer
        repaint(win, canvas);
        bool shown = message_shown(&view);
        if (!same_grid(canvas, shown)) {
            im_print("the grid moved\n");
            sample = -1;
            return;
        }
        bool ok = act(win, 0, shown ? SAY_CLOSE : TOOL_CHECK) && message_shown(&view) == !shown;
        im_print(!ok ? "refused\n" : shown ? "closed\n" : "shown\n");
        sample = -1;
        win->active = active;
        win->backdrop_active = mica;
        return;
    }
    if (step == 11) { // one device at a time, and then the rest
        static int turn;
        repaint(win, canvas);
        im_print((turn < 4 ? hinted(win, canvas, turn) : messages(win)) ? "messages ok\n"
                                                                        : "messages failed\n");
        turn++;
        sample = -1;
        win->active = active;
        win->backdrop_active = mica;
        return;
    }
    if (step == 14) { // begin and go on, and the next time say what the test did to the window meanwhile
        static bool begun;
        static uint64_t elapsed;
        Game *g = view.game;
        repaint(win, canvas);
        int a = 0;
        while (g->clues[a] || g->board.grid[a])
            a++;
        bool ok = begun
                      ? g->paused && g->elapsed - elapsed < 400 && type(win, 'P') && !g->paused
                      : choose(win, 3, a) && type(win, 'N') && type(win, '5') && type(win, 'N') && g->started;
        im_print(!ok ? "pause failed\n" : begun ? "paused\n" : "running\n");
        game_tick(g, now());
        elapsed = g->elapsed;
        begun = !begun;
        sample = -1;
        return;
    }
    if (step == 22 && flow.step == FLOW_UNMADE) { // once more, and this time it comes
        fails = false;
        slow_until = now() + 700;
        alone = type(win, 13) && flow.step == FLOW_MAKING;
        repaint(win, canvas); // as after a key that comes from outside: it asks for the next frame
        im_print(alone ? "making\n" : "making failed\n");
        sample = -1;
        return;
    }
    if (step == 15 || step == 22) { // a making that goes on when the window is closed, or that ends by itself
        repaint(win, canvas);
        slow_until = 0;
        bool ok = empty_stock() && pick(win, 3, DIFFICULTY, PICK_LEVEL, MASTER, false);
        repaint(win, canvas);
        ok = ok && (!question_shown(&view) || view.question.ask.moving || reply(win, 3, IM_DIALOG_PRIMARY));
        if (step == 22) {
            fails = true;
            slow_until = now() + 700;
            alone = ok && flow.step == FLOW_MAKING;
            native_paint(win, canvas);
        }
        im_print(ok && flow.step == FLOW_MAKING ? "making\n" : "making failed\n");
        sample = -1;
        return;
    }
    if (step == 16) { // a puzzle that is half typed when the program ends
        repaint(win, canvas);
        bool ok = pick(win, 3, DIFFICULTY, PICK_OWN, 0, false);
        repaint(win, canvas);
        ok = ok && (!question_shown(&view) || reply(win, 3, IM_DIALOG_PRIMARY)) && view.entering &&
             type(win, '5') && view.game->clues[0] == 5;
        im_print(ok ? "typing\n" : "typing failed\n");
        sample = -1;
        return;
    }
    if (step == 23 || step == 24) { // Cancel or Close to "Close without saving?", one device after the other
        static int turn;
        int way = turn++ % 4;
        native_paint(win, canvas);
        bool asks = question_shown(&view) && flow.step == FLOW_LEAVING && file.dirty && !flow.over;
        sample = -1;
        if (step == 23)
            asks = asks && reply(win, way, IM_DIALOG_CLOSE) && !question_shown(&view) && !flow.over &&
                   flow.step == FLOW_REST && file.dirty && !file.sealed;
        else
            asks = asks && reply(win, way, IM_DIALOG_PRIMARY) && flow.over && file.sealed;
        im_print(asks ? "answered\n" : "answer failed\n");
        return;
    }
    if (step == 21) { // the menus, one device at a time
        static int way;
        repaint(win, canvas);
        im_print(menus(win, canvas, way) ? "menus ok\n" : "menus failed\n");
        way++;
        sample = -1;
        win->active = active;
        win->backdrop_active = mica;
        return;
    }
    if (step == 20) {
        static int way;
        repaint(win, canvas);
        im_print(controls(win, canvas, way++) ? "controls ok\n" : "controls failed\n");
        sample = -1;
        win->active = active;
        win->backdrop_active = mica;
        return;
    }
    if (step == 17) {
        static int turn;
        im_text line = {0};
        if (turn == 5) { // the test sizes the window now, and asks afterwards what was drawn
            repaint(win, canvas);
            frames_of.on = true;
            im_add(&line, "counting");
        } else if (turn == 6) {
            frames_of.on = false;
            im_add(&line, "drawn ");
            im_add_number(&line, (unsigned)frames_of.width, 1);
            im_add(&line, " ");
            im_add_number(&line, (unsigned)frames_of.height, 1);
            im_add(&line, " ");
            im_add_number(&line, (unsigned)frames_of.times, 1);
        } else {
            int arg = turn == 4 ? 3 : turn == 3 ? 2 : turn;
            if (every_size(win, canvas, arg))
                im_add(&line, "sizes ok");
            else {
                im_add(&line, "sizes failed line=");
                im_add_number(&line, (unsigned)size_fail, 1);
                im_add(&line, " turn=");
                im_add_number(&line, (unsigned)arg, 1);
                im_add(&line, " pressed=");
                im_add_number(&line, (unsigned)view.pressed, 1);
                im_add(&line, " held=");
                im_add_number(&line, (unsigned)view.held, 1);
                im_add(&line, " lock=");
                im_add_number(&line, (unsigned)view.lock, 1);
                im_add(&line, " dt=");
                im_add_number(&line, (unsigned)(view.now_ms - view.down_ms), 1);
                im_add(&line, " dirty=");
                im_add_number(&line, (unsigned)file.dirty, 1);
                im_add(&line, " err=");
                im_add_number(&line, (unsigned)file.error, 1);
                im_add(&line, " limit=");
                im_add_number(&line, (unsigned)view.page.limit, 1);
                im_add(&line, " off=");
                im_add_number(&line, (unsigned)view.page.offset, 1);
            }
        }
        im_add(&line, "\n");
        im_print(line.data);
        im_text_free(&line);
        turn++;
        sample = -1;
        win->active = active;
        win->backdrop_active = mica;
        return;
    }
    if (step == 18) {
        static int turn;
        repaint(win, canvas);
        lost = NULL;
        bool ok = amid(win, canvas, turn / 4, turn % 4);
        im_print(ok ? "change ok" : lost ? "change took " : "change failed");
        im_print(!ok && lost ? lost : "");
        im_print("\n");
        turn++;
        sample = -1;
        win->active = active;
        win->backdrop_active = mica;
        return;
    }
    if (step == 19) {
        static int state;
        repaint(win, canvas);
        if (state < 14)
            show(win, canvas, state++);
        else { // what was shown, with a sign for each way that has not used it
            im_text line = {0};
            for (int i = 0; i < 96 && offers[i].name; i++)
                if (offers[i].ways != 15) {
                    im_add(&line, offers[i].where);
                    im_add(&line, ": ");
                    im_add(&line, offers[i].name);
                    for (int way = 0; way < 4; way++)
                        im_add(&line, offers[i].ways >> way & 1 ? " +" : " -");
                    im_add(&line, "\t");
                }
            im_add(&line, "\n");
            im_print(line.data);
            im_text_free(&line);
        }
        sample = -1;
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
        int which = !daily_probe(win, false, false)  ? 1
                    : !daily_probe(win, true, false) ? 2
                    : !daily_probe(win, false, true) ? 3
                                                     : 0;
        if (!which)
            im_print("daily credit ok\n");
        else {
            im_text line = {0};
            im_add(&line, "daily credit failed case=");
            im_add_number(&line, (unsigned)which, 1);
            im_add(&line, " line=");
            im_add_number(&line, (unsigned)daily_fail, 1);
            im_add(&line, " dirty=");
            im_add_number(&line, (unsigned)file.dirty, 1);
            im_add(&line, " err=");
            im_add_number(&line, (unsigned)file.error, 1);
            im_add(&line, " move=");
            im_add_number(&line, (unsigned)view.move, 1);
            im_add(&line, " pressed=");
            im_add_number(&line, (unsigned)view.pressed, 1);
            im_add(&line, " held=");
            im_add_number(&line, (unsigned)view.held, 1);
            im_add(&line, " lock=");
            im_add_number(&line, (unsigned)view.lock, 1);
            im_add(&line, " dt=");
            im_add_number(&line, (unsigned)(view.now_ms - view.down_ms), 1);
            im_add(&line, " h=");
            im_add_number(&line, (unsigned)win->height, 1);
            im_add(&line, " vh=");
            im_add_number(&line, (unsigned)view.height, 1);
            im_add(&line, " off=");
            im_add_number(&line, (unsigned)view.page.offset, 1);
            im_add(&line, "\n");
            im_print(line.data);
            im_text_free(&line);
        }
        sample = -1;
        win->active = active;
        win->backdrop_active = mica;
        return;
    }
    if (step == 25) {
        win->active = active;
        win->backdrop_active = mica;
        RecoveryCheck seen = recovery;
        bool was_failed = failed;
        int whole_before = drawn.whole;
        int line = parts_probe(win, canvas);
        im_text said = {0};
        im_add(&said, line ? "parts failed at " : "parts ok");
        if (line) {
            im_add_number(&said, line, 1);
            im_add(&said, " failed=");
            im_add_number(&said, was_failed, 1);
            im_add(&said, " whole=");
            im_add_number(&said, whole_before, 1);
            im_add(&said, " saw=");
            im_add_number(&said, seen.saw_paint, 1);
            im_add(&said, " pend=");
            im_add_number(&said, seen.pending_full, 1);
            im_add(&said, " first=");
            im_add_number(&said, seen.first_ok, 1);
            im_add(&said, " all=");
            im_add_number(&said, seen.all_ok, 1);
        }
        im_add(&said, "\n");
        im_print(said.data);
        im_text_free(&said);
        sample = -1;
        return;
    }
    if (step == 7) {
        int line = grid_probe(win, canvas);
        im_text said = {0};
        im_add(&said, line ? "grid probe failed at " : "grid recovered and repainted");
        if (line)
            im_add_number(&said, line, 1);
        im_add(&said, "\n");
        im_print(said.data);
        im_text_free(&said);
        sample = -1;
        win->active = active;
        win->backdrop_active = mica;
        recovery = (RecoveryCheck){.armed = true, .require_paint = true, .all_ok = true};
        return;
    }
    if (step == 6) {
        target.full_redraw = true;
        grid_release(&view.board);
        view.allocator.alloc = fault;
        refusals = 1000;
        int frames = 0;
        while (!failed && frames++ < 20) {
            uint64_t t;
            while (retrying && (t = now()) < retry_at)
                im_thread_sleep_ms((uint32_t)(retry_at - t + 1));
            native_paint(win, &target);
        }
        if (failed && frames == MOST_FAULTS + 1)
            im_print("draw failed\n");
        return;
    }
    native_paint(win, &target);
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
    target.full_redraw = true;
    native_paint(win, &target);
}

static bool open_probe(im_window *win, bool activate) {
    program_paint = win->paint;
    native_event = win->event;
    win->paint = observe;
    win->event = change;
    return im_window_open(win, activate);
}
