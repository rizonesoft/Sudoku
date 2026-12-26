#include "window.h"
#include <button.h>
#include <png.h>
#include <impossible/base.h>
#include <impossible/text.h>
#include <input.h>
#include <layer.h>

#define PX(n) ((n) * IM_ONE)
enum { NATIVE_BUTTONS = 3 * 46 }; // minimise, maximise and close, until Windows has measured them
const char *const level_names[] = {"Easy",        "Medium", "Hard", "Expert", "Master", "Puzzle of the day",
                                   "Your puzzle", "Sudoku"};

static char *append(char *s, const char *text) {
    while (*text)
        *s++ = *text++;
    *s = 0;
    return s;
}
char *clock_number(char *s, uint64_t n, int width) {
    if (n >= 10 || width > 1)
        s = clock_number(s, n / 10, width - 1);
    *s++ = '0' + n % 10;
    *s = 0;
    return s;
}
char *clock_time(char *s, uint64_t ms) {
    uint64_t t = ms / 1000;
    return clock_number(append(clock_number(s, t / 60, 2), ":"), t % 60, 2);
}
static int labels(View *v) {
    const Position *p = &v->game->board;
    int full = 0;
    for (int i = 0; i < 81; i++)
        full += p->grid[i] != 0;
    v->place[0] = v->left[0] = 0;
    if (v->vacant)
        return full;
    if (p->solved)
        append(v->place, "Solved");
    else if (v->entering)
        append(v->place, "Your own puzzle");
    else if (v->lock)
        clock_number(append(v->place, "Tap squares to place "), v->lock, 1);
    else if (v->notes)
        append(v->place, "Writing notes");
    else {
        char *s = clock_number(append(v->place, "Row "), p->selected / 9 + 1, 1);
        clock_number(append(s, ", column "), p->selected % 9 + 1, 1);
    }
    append(clock_number(v->left, v->entering ? full : 81 - full, 1), !v->entering ? " to go"
                                                                     : full == 1  ? " number"
                                                                                  : " numbers");
    clock_time(v->clock, v->game->elapsed);
    return full;
}

size_t utf8_length(const char *p) {
    uint32_t c;
    return im_utf8_decode(p, im_length(p), &c);
}
im_fixed text_step(const im_font *font, const char *p, im_fixed size, bool tabular) {
    uint32_t c, next;
    p += im_utf8_decode(p, im_length(p), &c);
    im_fixed dx = advance(font, c, size, tabular);
    if (*p) {
        im_utf8_decode(p, im_length(p), &next);
        dx += im_font_scale_units(
            font, im_font_kerning(font, im_font_glyph_index(font, c), im_font_glyph_index(font, next)), size);
    }
    return dx;
}
im_fixed grown(const View *v, int size) { return (im_fixed)((int64_t)PX(size) * v->text_scale / 100); }
/* At least so high, and as high as a line of text. */
static im_fixed holds(const View *v, int least, int line) {
    im_fixed high = grown(v, line);
    return high > PX(least) ? high : PX(least);
}
im_fixed title_height(const View *v) {
    return (holds(v, 32, small.line_height) + IM_ONE - 1) / IM_ONE * IM_ONE;
}
im_fixed text_width(View *v, const char *s, Face face, int size) {
    im_fixed w = 0;
    while (*s)
        w += text_step(&v->fonts.face[face], s++, grown(v, size), true);
    return w;
}
static im_rect box(im_fixed x, im_fixed y, im_fixed w, im_fixed h) { return (im_rect){x, y, x + w, y + h}; }
/* What a control looks like. A pause takes the page's input and leaves its look. */
static bool available(const View *v, Command cmd) {
    return cmd >= TOOL_UNDO ? key_available(v, cmd)
                            : cmd != PAUSE || (!v->game->board.solved && !v->entering);
}
bool command_enabled(const View *v, Command cmd) {
    return cmd >= TOOL_UNDO ? key_enabled(v, cmd) : !v->game->paused && available(v, cmd);
}
Element *node(View *v, const char *name, im_rect rect, Role ink) {
    Element *e = &v->nodes[v->count++];
    *e = (Element){.name = name, .box = rect, .ink = ink, .fill = ROLE_COUNT, .face = REGULAR};
    return e;
}
static void symbol(View *v, im_icon_id icon, im_fixed x, im_fixed mid, int size, Role ink) {
    node(v, "symbol", box(x, mid - PX(size / 2), PX(size), PX(size)), ink)->icon = icon;
}
static bool pressed(View *v, Command cmd) { return v->pressed == cmd && (v->key || v->hover == cmd); }
/* Around `mid`. New puzzle in 40 has its symbol alone. */
static void control(View *v, const char *name, Command cmd, im_fixed x, im_fixed mid, im_fixed w,
                    im_icon_id icon, int size) {
    Role ink = !available(v, cmd) ? DISABLED : pressed(v, cmd) ? SECONDARY : PRIMARY;
    im_fixed h = cmd == NEW_GAME && w > PX(40) ? holds(v, 32, body.line_height)
                 : cmd == DIFFICULTY           ? holds(v, 36, heading.line_height)
                                               : PX(36);
    Element *e = node(v, name, box(x, mid - h / 2, w, h), ink);
    e->button = cmd;
    e->radius = 4;
    if (cmd == NEW_GAME && w > PX(40)) {
        e->size = body.size;
        e->face = body.face;
        e->fill = CONTROL;
        symbol(v, icon, x + PX(12), mid, 16, ink);
    } else if (cmd == DIFFICULTY) {
        Element *label = node(v, level_names[v->title],
                              box(x + PX(10), mid - grown(v, heading.line_height) / 2, w - PX(46),
                                  grown(v, heading.line_height)),
                              ink);
        label->face = heading.face;
        label->size = size;
        symbol(v, icon, x + w - PX(28), mid, 18, ink);
    } else
        symbol(v, icon, x + PX(11), mid, 18, ink);
}

const char *cover_line(View *v, const char *p, char *line, im_fixed *width) {
    im_fixed room = v->grid.right - v->grid.left - PX(16);
    size_t n = 0;
    *width = 0;
    while (p[n] && (!n || p[n - 1] != '.')) {
        size_t end = n + 1;
        while (p[end] && p[end] != ' ')
            end++;
        char words[sizeof v->hidden];
        memcpy(words, p, end);
        words[end] = 0;
        im_fixed w = text_width(v, words, body.face, body.size);
        if (n && w > room)
            break;
        n = end;
        *width = w;
    }
    memcpy(line, p, n);
    line[n] = 0;
    p += n;
    return *p ? p + 1 : NULL;
}
/* The text and the button over the hidden grid, as the design centres them. */
static void cover(View *v) {
    char *s = append(v->hidden, "Your puzzle is hidden."), line[sizeof v->hidden];
    if (!v->hide_timer)
        append(append(append(s, " Time stopped at "), v->clock), ".");
    im_fixed w = 0, h = 0, high = holds(v, 32, body.line_height);
    for (const char *p = v->hidden; p; h += grown(v, body.line_height)) {
        im_fixed one;
        p = cover_line(v, p, line, &one);
        w = one > w ? one : w;
    }
    im_fixed mid = (v->grid.left + v->grid.right) / 2;
    im_fixed top = (v->grid.top + v->grid.bottom - h - PX(14 + 14) - high) / 2 + PX(14);
    Element *text = node(v, v->hidden, box(mid - w / 2, top, w, h), SECONDARY);
    text->size = body.size;
    text->wrapped = true;
    w = text_width(v, "Resume", SEMIBOLD, body.size);
    top += h + PX(14);
    Element *button = node(v, "Resume", box(mid - w / 2 - PX(12), top, w + PX(24), high), ACTION_TEXT);
    button->caption = box(mid - w / 2, top, w, high);
    button->size = body.size;
    button->face = SEMIBOLD;
    button->radius = 4;
    button->fill = ACTION_TOP;
    button->button = RESUME;
}
/* The width of the grid in a window of this size, where so much of its height does not grow. */
static im_fixed grid_width(im_fixed width, im_fixed height, im_fixed rest) {
    int64_t high = ((int64_t)height - rest) * 1000 / 1124, wide = width - PX(32);
    high = high < PX(418) ? PX(418) : high;
    return (im_fixed)((wide < high ? wide : high) / IM_ONE * IM_ONE);
}
/* The level with its time and the three buttons, from left to right. What has no room side by side first has
   the time in a second line, then New puzzle without its words, then the level in the size of the text, and
   last a line of its own. Returns the height. */
static im_fixed row_layout(View *v, im_fixed width, im_fixed top) {
    im_fixed nw = text_width(v, "New puzzle", body.face, body.size) + PX(48);
    im_fixed timer = v->hide_timer ? 0 : text_width(v, v->clock, REGULAR, 16);
    int size = heading.size;
    im_fixed title = text_width(v, level_names[v->title], heading.face, size);
    im_fixed pause = width - PX(50 + 42) - nw;
    bool wrap = title + PX(56) + timer > pause;
    im_fixed column = wrap && timer > title ? timer : title;
    if (column + PX(6 + 46) > pause) {
        nw = PX(40);
        pause = width - PX(50 + 42) - nw;
    }
    if (column + PX(6 + 46) > pause) {
        size = body.size;
        title = text_width(v, level_names[v->title], heading.face, size);
        column = timer > title ? timer : title;
    }
    bool alone = column + PX(6 + 46) > pause;
    im_fixed line = grown(v, 20), first = holds(v, 36, heading.line_height),
             high = holds(v, 40, heading.line_height);
    if (alone)
        high = holds(v, 40, 20) + first;
    else if (wrap && 2 * line > high)
        high = 2 * line;
    im_fixed mid = top + high / 2;
    control(v, "Difficulty", DIFFICULTY, PX(6), alone ? top + first / 2 : mid,
            (alone ? title : column) + PX(46), IM_ICON_CHEVRON_DOWN_SMALL, size);
    if (alone)
        mid = top + (first + high) / 2;
    if (!v->hide_timer) {
        im_rect time = box(pause - PX(2) - timer, mid - line / 2, timer, line);
        if (alone)
            time.left = PX(16), time.right = PX(16) + timer;
        else if (wrap) {
            v->nodes[1].box = box(PX(16), mid - line, title, line);
            time = box(PX(16), mid, timer, line);
        }
        node(v, v->clock, time, SECONDARY)->size = 16;
    }
    control(v, "Pause (P)", PAUSE, pause, mid, PX(40), IM_ICON_PAUSE, 0);
    control(v, "New puzzle", NEW_GAME, width - PX(50) - nw, mid, nw, IM_ICON_ADD, 0);
    control(v, "More", MORE, width - PX(48), mid, PX(40), IM_ICON_MORE, 0);
    return high;
}
/* The place, the bar and how many are to go. Without room for a bar it goes, and then each has its line. */
static bool foot_wraps(View *v, im_fixed width) {
    return PX(32 + 32 + 4) + text_width(v, v->place, small.face, small.size) +
               text_width(v, v->left, small.face, small.size) >
           width;
}
static void foot_layout(View *v, im_fixed width, im_fixed top, im_fixed high, int full) {
    im_fixed w = text_width(v, v->place, small.face, small.size), line = grown(v, 20),
             remaining = text_width(v, v->left, small.face, small.size), mid = top + high / 2;
    bool wraps = foot_wraps(v, width);
    im_fixed first = wraps ? mid - line : mid - line / 2;
    Element *place = node(v, v->place, box(PX(18), first, w, line), SECONDARY);
    place->size = small.size;
    place->face = small.face;
    im_fixed x = PX(32) + w, bar = width - PX(32) - remaining - x;
    for (int i = 0; i < 2 && bar >= PX(32); i++) {
        Element *e =
            node(v, i ? "i" : "bar",
                 box(x, mid - PX(3) / 2, i ? (im_fixed)((int64_t)bar * full / 81) : bar, PX(3)), SECONDARY);
        e->radius = 2;
        e->fill = i ? CYAN : LINE;
    }
    Element *left = node(v, v->left,
                         wraps ? box(PX(18), mid, remaining, line)
                               : box(width - PX(18) - remaining, first, remaining, line),
                         SECONDARY);
    left->size = small.size;
    left->face = small.face;
}
static void place(View *v) {
    int full = labels(v);
    if (!command_enabled(v, v->hover))
        v->hover = NONE;
    if (!command_enabled(v, v->focus)) {
        // The buttons of a message leave the keyboard to the grid.
        v->grid_keyboard |= v->focus >= SAY_CLOSE && v->keyboard;
        v->focus = NONE;
    }
    if (!command_enabled(v, v->pressed))
        cancel_press(v);
    im_fixed width = v->own_size ? PX(450) : v->client_width, offset = v->own_size ? 0 : v->page.offset;
    im_fixed title = title_height(v), low = foot_wraps(v, width) ? holds(v, 40, 2 * 20) : holds(v, 40, 20);
    v->count = 0;
    im_fixed row = row_layout(v, width, title);
    int rows = v->count;
    // The foot goes with the page where too little is left between them, which only larger text brings.
    bool foot_stays = v->own_size || v->client_height - title - row - low >= PX(160);
    v->page.foot_stays = foot_stays;
    v->page.room = (im_rect){0, title + row, v->client_width, v->client_height - (foot_stays ? low : 0)};
    // A message of two lines comes without moving the grid.
    im_fixed two = PX(12 + 12 + 8 + 12) + 2 * grown(v, body.line_height) + holds(v, 32, body.line_height);
    im_fixed w = PX(418), tools = 0;
    for (int lines = 1; lines < 3; lines++) {
        tools = tools_height(v, lines);
        if (!v->own_size)
            w = grid_width(width, v->client_height,
                           title + row + PX(4 + 8 + 8 + 2) + tools + low + two + digit_extra(v));
        if (tools_fit(v, w))
            break;
    }
    im_fixed left = (width - w) / (2 * IM_ONE) * IM_ONE, top = title + row + PX(4) - offset;
    v->grid = box(left, top, w, w);
    v->tools = box(left, v->grid.bottom + PX(8), w, tools);
    v->digits = box(left, v->tools.bottom + PX(8), w, w * 31LL / 250 + digit_extra(v));
    im_fixed said = message_layout(v, v->digits.bottom, left, left + w);
    int foot = v->count;
    im_fixed end = v->digits.bottom + said + PX(2) + low;
    v->height = (v->digits.bottom + offset + said + PX(2) + low + IM_ONE - 1) / IM_ONE;
    // The foot is at the end of the window. The page is a part of a pixel lower than its window is high.
    im_fixed over = v->own_size ? 0 : end + offset - v->client_height;
    if (foot_stays || over <= 0)
        end = over > -IM_ONE && over <= 0 ? end : v->client_height;
    foot_layout(v, width, end - low, low, full);
    for (int i = 0; i < v->count; i++)
        v->nodes[i].pinned = i < rows || (i >= foot && foot_stays);
    if (v->game->paused)
        cover(v);
    key_layout(v);
    page_limit(v, over > 0 ? over + PX(2) : 0);
}
static void dismiss(View *v);
static Command hit(View *v, int x, int y);
static bool on_grid(Command c) { return c == LOCK_CELL || c == CELL; }
/* What is under a finger, a pen or the mouse button. */
static im_rect press_place(View *v) {
    if (on_grid(v->pressed))
        return grid_cell(v->grid, v->target);
    for (int i = 0; i < v->count + v->key_count; i++)
        if (element(v, i)->button == v->pressed)
            return element(v, i)->box;
    return (im_rect){0};
}
void layout(View *v) {
    bool held = v->pressed && !v->key;
    im_rect was = held ? press_place(v) : (im_rect){0};
    if (v->lock && !key_available(v, LOCK_CELL))
        v->lock = 0;
    im_fixed before = v->page.offset;
    place(v);
    if (page_follow(v) || v->page.offset != before)
        place(v);
    if (held && was.bottom) { // it has gone from under what holds it, as with another text size
        im_rect is = press_place(v);
        if (memcmp(&was, &is, sizeof is)) {
            cancel_press(v);
            layout(v); // the page need not wait for it any more
            return;
        }
    }
    for (int i = 0; v->tip_owner && i < v->count; i++) {
        const im_rect *was = &v->tip.owner_rect, *is = &v->nodes[i].box;
        if (v->nodes[i].button == v->tip_owner && (was->left != is->left || was->top != is->top))
            dismiss(v); // the button is elsewhere now, and its tip would be another one's
    }
    if (v->hovers && !v->pressed) { // the pointer stands still, and what is under it can be another thing now
        v->hover = hit(v, v->hover_x, v->hover_y);
        v->hovered_cell = grid_hit(v, v->hover_x, v->hover_y);
    }
    page_seen(v);
}
static const im_allocator alloc;
bool view_init(View *v, Game *game) {
    *v = (View){.game = game,
                .allocator = alloc,
                .native_right = PX(NATIVE_BUTTONS),
                .scale = IM_ONE,
                .hovered_cell = -1,
                .hint_cell = -1,
                .hint = {.target = -1},
                .level = -1,
                .clashes = true,
                .same = true,
                .text_scale = 100,
                .client_width = PX(450),
                .client_height = PX(656),
                .own_size = true,
                .peers = true};
    if (!typeface_init(&v->fonts))
        return false;
    im_tooltip_service_init(&v->tips);
    im_tooltip_init(&v->tip, NULL, &v->tips);
    im_title_bar_init(&v->caption);
    uint32_t *pixels = window_icon();
    v->brand = im_alloc(2 * ICON_SIZE * ICON_SIZE * sizeof *v->brand);
    layout(v);
    bool ok = pixels && v->brand &&
              im_picture_premultiply_straight((const uint8_t *)pixels, ICON_SIZE, ICON_SIZE, ICON_SIZE * 4,
                                              false, v->brand, ICON_SIZE);
    im_free(pixels);
    return ok;
}
void view_release(View *v) {
    im_title_bar_destroy(&v->caption);
    im_free(v->brand);
    v->brand = NULL;
    v->icon = (im_picture){0};
    grid_release(&v->board);
}

static im_fixed dips(int px, unsigned dpi) { return (int64_t)px * 96 * IM_ONE / dpi; }
/* Without a measurement the last one stands, in DIPs that hold at any scale, and next_frame asks again. */
void title_reserve(View *v, const im_caption_metrics *native) {
    v->native_unknown = !native;
    if (!native)
        return;
    v->native_left = dips(native->left_inset, native->dpi);
    v->native_right = dips(native->right_inset, native->dpi);
}
im_title_part title_hit(const View *v, int x, int y, unsigned dpi) {
    return im_title_bar_hit(&v->caption, dips(x, dpi), dips(y, dpi), IM_DEVICE_MOUSE);
}
/* How much of the ICON_SIZE long side of an output pixel lies in source pixel `at`, n long. */
static uint32_t overlap(int start, int at, int n) {
    int from = at * n > start ? at * n : start, to = (at + 1) * n;
    return (to < start + ICON_SIZE ? to : start + ICON_SIZE) - from;
}
/* The SDK samples a picture at single points, which loses most of one that shrinks to a quarter.
   So the icon is averaged to the size it has on this display and drawn pixel for pixel. */
static void title_icon(View *v, im_fixed scale) {
    int n = (16LL * scale + IM_ONE / 2) / IM_ONE;
    n = n < 1 ? 1 : n > ICON_SIZE ? ICON_SIZE : n;
    if (v->icon.width == n)
        return;
    uint32_t *out = v->brand + ICON_SIZE * ICON_SIZE;
    for (int i = 0; i < n * n; i++) {
        // In units of 1 / n of a source pixel, each side of the square is ICON_SIZE long.
        int left = i % n * ICON_SIZE, top = i / n * ICON_SIZE;
        uint32_t sum[4] = {0};
        for (int y = top / n; y * n < top + ICON_SIZE; y++)
            for (int x = left / n; x * n < left + ICON_SIZE; x++) {
                uint32_t share = overlap(left, x, n) * overlap(top, y, n);
                for (int c = 0; c < 4; c++)
                    sum[c] += (v->brand[y * ICON_SIZE + x] >> 8 * c & 255) * share;
            }
        out[i] = 0;
        for (int c = 0; c < 4; c++)
            out[i] |= (sum[c] + ICON_SIZE * ICON_SIZE / 2) / (ICON_SIZE * ICON_SIZE) << 8 * c;
    }
    v->icon = (im_picture){out, n, n, n};
}
/* The icon and the name. */
static bool title_layout(View *v, const im_surface *s, const Style *style, bool active) {
    im_fixed w = (int64_t)s->width * IM_ONE * IM_ONE / s->scale;
    im_fixed right = v->native_right < w ? v->native_right : w;
    im_fixed left = v->native_left + PX(2);
    title_icon(v, s->scale);
    im_title_bar_options options = {.width = w,
                                    .left_inset = left < w - right ? left : w - right,
                                    .right_inset = right,
                                    .title = "Sudoku",
                                    .name = "Sudoku",
                                    .icon_picture = &v->icon,
                                    .inactive = !active,
                                    .reduced_motion = true,
                                    .text_scale = v->text_scale,
                                    .palette = style->palette,
                                    .caption = {.font = &v->fonts.face[small.face],
                                                .font_size = PX(small.size),
                                                .line_height = PX(small.line_height),
                                                .kerning = true},
                                    .alloc = v->allocator};
    // Without memory for its words for a screen reader the bar lets go of them, and then it can be drawn.
    return im_title_bar_update(&v->caption, &options, v->now_ms) ||
           im_title_bar_update(&v->caption, &options, v->now_ms);
}

void cancel_press(View *v) {
    v->held = v->double_click = false;
    v->pressed = NONE;
    v->key = 0;
    v->contact = 0;
}
static Command hit(View *v, int at_x, int at_y) {
    if (v->scale <= 0)
        return NONE;
    im_fixed x = dip(v, at_x), y = dip(v, at_y);
    bool outside = page_scrolls(v) && (y < v->page.room.top || y >= v->page.room.bottom);
    for (int i = 0; i < v->count + v->key_count; i++) {
        Element *a = element(v, i);
        im_rect b = a->box;
        if (a->button && !(outside && !a->pinned) && command_enabled(v, a->button) && x >= b.left &&
            x < b.right && y >= b.top && y < b.bottom)
            return a->button;
    }
    if (grid_hit(v, at_x, at_y) >= 0 && key_enabled(v, CELL))
        return v->lock && key_enabled(v, LOCK_CELL) ? LOCK_CELL : CELL;
    return NONE;
}
static void dismiss(View *v) {
    im_tooltip_on_pointer_press(&v->tip, v->now_ms);
    v->tip_owner = NONE;
}

static void tooltip(View *v, const im_event *e) {
    Command owner = v->hover >= TOOL_UNDO ? NONE : v->hover;
    if (owner && owner != v->tip_owner) {
        dismiss(v);
        for (int i = 0; i < v->count; i++) {
            Element *a = &v->nodes[i];
            if (a->button != owner || (owner == NEW_GAME && a->fill == CONTROL)) // it says it itself
                continue;
            v->tip_owner = owner;
            v->tip.owner_rect = a->box;
            // Windows draws its buttons over the title bar, so a tip stays below it.
            v->tip.work_area = box(0, title_height(v), v->client_width, v->client_height);
            im_tooltip_set_text(&v->tip, &v->fonts.face[REGULAR], a->name, im_length(a->name));
            break;
        }
    }
    if (!v->tip_owner)
        return;
    im_fixed x = dip(v, e->x), y = dip(v, e->y);
    if (x < 0 || x >= v->client_width || y < 0 || y >= v->client_height)
        dismiss(v);
    else
        im_tooltip_on_pointer_move(&v->tip, x, y, v->now_ms);
}

/* The SDK uses one wake-up for both the clock and hover feedback. */
uint32_t next_frame(const View *v) {
    const Game *g = v->game;
    uint32_t delay = !g->started || g->paused || g->board.solved ? 0
                     : v->hide_timer                             ? 5000
                                                                 : 1000 - g->elapsed % 1000;
    uint32_t hold = hold_delay(v);
    if (hold && (!delay || hold < delay))
        delay = hold;
    uint32_t tip = 0;
    if (v->tip.is_pending)
        tip = v->tips.initial_delay_ms - (v->now_ms - v->tip.pending_since_ms);
    else if (v->tip.is_open && im_tooltip_open_progress(&v->tip, v->now_ms) < IM_ONE)
        tip = 16;
    if (v->native_unknown && (!tip || tip > 100))
        tip = 100;
    uint32_t menu = menu_frame(v);
    if (menu && (!tip || menu < tip))
        tip = menu;
    if (v->page.run.active)
        tip = 16;
    uint32_t click = page_scrolls(v) ? second_click(v) : 0; // the page follows then
    if (click && (!tip || click < tip))
        tip = click;
    uint32_t question = question_frame(v);
    if (question && (!tip || question < tip))
        tip = question;
    return tip && (!delay || tip < delay) ? tip : delay;
}

void track_square(View *v, const im_event *e, im_pointer_kind device) {
    if (device == IM_POINTER_KIND_TOUCH)
        return;
    v->hover_device = device;
    v->hover_contact = e->pointer_id;
    v->hovers = true;
    v->hover_x = e->x;
    v->hover_y = e->y;
    v->hovered_cell = grid_hit(v, e->x, e->y);
}
/* Nothing is under the pointer until it comes back. */
void hover_end(View *v) {
    v->hovers = false;
    v->hover = NONE;
    v->hovered_cell = -1;
}

/* Resume, P and Escape are all that the keyboard has during a pause. */
static Command paused_key(View *v, const im_event *e) {
    if (e->key_repeat || v->pressed || e->mods & ~(uint32_t)IM_MOD_SHIFT)
        return NONE;
    if (e->key == 9) {
        v->focus = RESUME;
        v->keyboard = true;
    } else if ((e->key == 13 || e->key == 32) && v->focus == RESUME) {
        v->pressed = RESUME;
        v->key = e->key;
        v->keyboard = true;
    } else if (e->key == 27 || e->key == 'P')
        return RESUME;
    return NONE;
}
Command handle(View *v, const im_event *e) {
    im_pointer_kind device = e->pointer_kind;
    if (device == IM_POINTER_KIND_MOUSE && e->kind >= IM_TOUCH_DOWN && e->kind <= IM_TOUCH_CANCEL)
        device = IM_POINTER_KIND_TOUCH;
    if (e->kind == IM_POINTER_DOWN || e->kind == IM_TOUCH_DOWN || e->kind == IM_KEY_DOWN ||
        e->kind == IM_POINTER_CANCEL || e->kind == IM_TOUCH_CANCEL)
        dismiss(v);
    if (device == IM_POINTER_KIND_MOUSE && (e->kind == IM_POINTER_DOWN || e->kind == IM_POINTER_UP) &&
        e->mouse_button != IM_MOUSE_BUTTON_PRIMARY)
        return NONE;
    bool owns = !v->key && v->device == device && v->contact == e->pointer_id;
    if (e->kind == IM_KEY_DOWN || e->kind == IM_WINDOW_FOCUS_LOST || e->kind == IM_DPI_CHANGED ||
        e->kind == IM_WINDOW_ACTIVE_CHANGED)
        v->last_tap = NONE;
    Command cmd = NONE;
    if (v->pressed >= TOOL_UNDO &&
        (e->kind == IM_DPI_CHANGED || e->kind == IM_WINDOW_MINIMIZED_CHANGED ||
         e->kind == IM_SESSION_LOCK_CHANGED || (e->kind == IM_POINTER_LEAVE && owns)))
        cancel_press(v);
    bool ends_hover =
        (e->kind == IM_POINTER_LEAVE || e->kind == IM_POINTER_CANCEL || e->kind == IM_TOUCH_CANCEL) &&
        v->hover_device == device && v->hover_contact == e->pointer_id;
    if (ends_hover || e->kind == IM_WINDOW_FOCUS_LOST ||
        (e->kind == IM_WINDOW_ACTIVE_CHANGED && !e->active)) {
        v->hovered_cell = -1;
        v->hovers = false;
    }
    if (e->kind == IM_WINDOW_FOCUS_LOST)
        v->focus_lost = true;
    if (e->kind == IM_WINDOW_ACTIVE_CHANGED && e->active)
        v->focus_lost = false;
    switch (e->kind) {
    case IM_WINDOW_FOCUS_LOST:
    case IM_WINDOW_ACTIVE_CHANGED:
        if (e->kind == IM_WINDOW_FOCUS_LOST || !e->active) {
            dismiss(v);
            cancel_press(v);
            v->hover = NONE;
        }
        break;
    case IM_KEY_DOWN:
        v->focus_lost = false;
        if (e->key == 27 && e->key_repeat) // it has done its one thing
            break;
        if (v->game->paused) {
            cmd = paused_key(v, e);
            break;
        }
        if (e->mods & IM_MOD_CTRL) { // undo and redo; every other one is for Windows
            if ((cmd = play_key(v, e)))
                v->page.played = true;
            break;
        }
        if (lock_shortcut(v, e))
            break;
        if ((cmd = play_key(v, e))) {
            v->page.played = true;
            break;
        }
        if (e->key == 9) {
            v->grid_keyboard = false;
            cancel_press(v);
            v->keyboard = true;
            // The controls of the page, then those of the message.
            enum { STOPS = DIGIT_9 + OWN_START - SAY_CLOSE + 1 };
            int step = e->mods & IM_MOD_SHIFT ? STOPS - 1 : 1;
            int at = !v->focus               ? (step == 1 ? STOPS : 1)
                     : v->focus >= SAY_CLOSE ? DIGIT_9 + 1 + v->focus - SAY_CLOSE
                                             : v->focus;
            do {
                at = 1 + (at - 1 + step) % STOPS;
                v->focus = at > DIGIT_9 ? SAY_CLOSE + at - DIGIT_9 - 1 : at;
            } while (!command_enabled(v, v->focus));
        } else if (e->key == 27)
            cancel_press(v);
        else if (!e->key_repeat && (e->key == 13 || e->key == 32) && !v->pressed && v->focus &&
                 command_enabled(v, v->focus)) {
            v->pressed = v->focus;
            v->key = e->key;
            v->keyboard = true;
        }
        break;
    case IM_KEY_UP:
        if (v->key && e->key == v->key) {
            if (v->pressed == v->focus && command_enabled(v, v->focus))
                cmd = v->focus;
            cancel_press(v);
        }
        break;
    case IM_POINTER_DOWN:
    case IM_TOUCH_DOWN:
        if (!v->pressed) {
            track_square(v, e, device);
            v->grid_keyboard = v->keyboard = false;
            v->contact = e->pointer_id;
            v->device = device;
            v->hover = v->pressed = hit(v, e->x, e->y);
            v->focus = v->game->paused ? RESUME : on_grid(v->pressed) ? NONE : v->pressed;
            v->down_ms = v->now_ms;
            v->hold_locked = false;
            key_contact(v, e, true);
            if (on_grid(v->pressed))
                v->target = grid_hit(v, e->x, e->y);
        }
        break;
    case IM_POINTER_LEAVE:
        dismiss(v);
        v->hover = NONE;
        break;
    case IM_POINTER_MOVE:
    case IM_TOUCH_MOVE:
        if (!v->pressed || owns) {
            v->hover = hit(v, e->x, e->y);
            if (v->pressed >= TOOL_UNDO &&
                (v->hover != v->pressed || (on_grid(v->pressed) && v->target != grid_hit(v, e->x, e->y))))
                cancel_press(v);
        }
        if (!v->pressed && device != IM_POINTER_KIND_TOUCH) {
            track_square(v, e, device);
            tooltip(v, e);
        }
        break;
    case IM_POINTER_UP:
    case IM_TOUCH_UP:
        if (owns) {
            track_square(v, e, device);
            if (v->pressed == hit(v, e->x, e->y) &&
                (!on_grid(v->pressed) || v->target == grid_hit(v, e->x, e->y))) {
                key_contact(v, e, false);
                cmd = v->pressed >= TOOL_UNDO ? key_release(v, v->pressed) : v->pressed;
            }
            v->hover = e->kind == IM_TOUCH_UP ? NONE : hit(v, e->x, e->y);
            cancel_press(v);
        }
        break;
    case IM_TOUCH_CANCEL:
    case IM_POINTER_CANCEL:
        if (owns) {
            cancel_press(v);
            v->hover = NONE;
        }
        break;
    default:
        break;
    }
    return cmd;
}

/* Bucket allocator requests like ../SDK/src/host.c so Windows LFH opens at most a fixed
   number of size-class stores instead of one permanent store per distinct allocation size. */
static size_t heap_size(size_t bytes) {
    if (!bytes || bytes > 17408u)
        return bytes;
    if (bytes > 8192u)
        return 17408u;
    size_t whole = 64u;
    while (whole < bytes)
        whole *= 2u;
    return whole;
}
static void *allocate(void *ctx, size_t bytes) {
    (void)ctx;
    return bytes ? im_alloc(heap_size(bytes)) : NULL;
}
static void *resize(void *ctx, void *ptr, size_t old, size_t size) {
    if (!size) {
        im_free(ptr);
        return NULL;
    }
    if (!ptr)
        return allocate(ctx, size);
    size_t had = heap_size(old), want = heap_size(size);
    if (had == want) {
        if (size > old)
            memset((unsigned char *)ptr + old, 0, size - old);
        return ptr;
    }
    void *next = im_alloc(want);
    if (!next)
        return NULL;
    memcpy(next, ptr, old < size ? old : size);
    im_free(ptr);
    return next;
}
static void release(void *ctx, void *ptr, size_t size) {
    (void)ctx;
    (void)size;
    im_free(ptr);
}
static const im_allocator alloc = {allocate, resize, release, NULL};

uint32_t *window_icon(void) {
    static const uint8_t png[] = {
#embed "../identity/icon-64.png"
    };
    im_png_alloc memory = {allocate, release, NULL};
    im_image image;
    if (im_png_decode(png, sizeof png, IM_PIXEL_BGRA8, NULL, &memory, &image) != IM_IMAGE_OK)
        return NULL;
    if (image.width != ICON_SIZE || image.height != ICON_SIZE || image.stride != ICON_SIZE * 4) {
        im_free(image.pixels);
        return NULL;
    }
    return (uint32_t *)image.pixels;
}

im_fixed scaled(im_fixed x, im_fixed scale) { return (int64_t)x * scale / IM_ONE; }
im_fixed rounded(im_fixed n) { return (n + IM_ONE / 2) / IM_ONE * IM_ONE; }
im_rect device_box(im_rect r, im_fixed scale) {
    return (im_rect){rounded(scaled(r.left, scale)), rounded(scaled(r.top, scale)),
                     rounded(scaled(r.right, scale)), rounded(scaled(r.bottom, scale))};
}
im_rect text_box(im_rect r, im_fixed scale) {
    im_rect b = device_box(r, scale);
    return (im_rect){scaled(r.left, scale), b.top, scaled(r.right, scale), b.bottom};
}
im_rect symbol_box(im_rect r, im_fixed scale) {
    im_rect b = device_box(r, scale);
    im_fixed wide = b.right - b.left, high = b.bottom - b.top, size = wide < high ? wide : high;
    return (im_rect){b.left, b.top, b.left + size, b.top + size};
}
/* The foot of a line of text in the middle of a box, on a whole pixel, with the letters' height and depth in
   whole pixels as in the design. */
im_fixed text_foot(const im_font *font, im_fixed size, im_fixed top, im_fixed bottom) {
    im_font_metrics metrics = im_font_get_metrics(font);
    im_fixed up = rounded(im_font_scale_units(font, metrics.ascent, size));
    im_fixed low = rounded(im_font_scale_units(font, -metrics.descent, size));
    return rounded(top) + ((bottom - top + up - low) / (2 * IM_ONE)) * IM_ONE;
}
static bool label(View *v, im_surface *surface, Element *e, im_rect b, uint32_t ink) {
    const im_font *font = &v->fonts.face[e->face];
    im_fixed size = scaled(e->digit_size ? e->digit_size : grown(v, e->size), v->scale);
    if (e->owner >= DIGIT_1 && pressed(v, e->owner)) {
        im_fixed mid = scaled((v->digits.top + v->digits.bottom) / 2, v->scale);
        b.left += (b.right - b.left) / 50;
        b.top += (mid - b.top) / 25;
        b.bottom += (mid - b.bottom) / 25;
        size -= size / 25;
    }
    im_fixed y = text_foot(font, size, b.top, b.bottom);
    im_fixed x = b.left + (e->button == NEW_GAME && e->size ? 36 * v->scale : 0);
    for (const char *p = e->name; *p; p++) {
        im_fixed cell = advance(font, *p, size, !e->owner), natural = advance(font, *p, size, false);
        if (!im_font_draw_glyph(surface, v->allocator, font, im_font_glyph_index(font, *p), x + (cell - natural) / 2,
                                y, size, ink))
            return false;
        x += e->owner ? cell : text_step(font, p, size, true);
    }
    return true;
}
/* The approved button border sits over the control fill. The SDK paints its
   border outside that fill, so supply their composite as the border brush. */
static uint32_t inset_brush(uint32_t fill, uint32_t stroke) {
    unsigned a = stroke >> 24, b = (fill >> 24) * (255 - a);
    unsigned alpha = a * 255 + b;
    if (!alpha)
        return 0;
    uint32_t colour = ((alpha + 127) / 255) << 24;
    for (unsigned shift = 0; shift < 24; shift += 8) {
        unsigned sum = ((stroke >> shift) & 255) * a * 255 + ((fill >> shift) & 255) * b;
        colour |= ((sum + alpha / 2) / alpha) << shift;
    }
    return colour;
}

uint32_t faded(uint32_t argb) { return (argb & ((1u << 24) - 1)) | (((argb >> 24) * 35 + 50) / 100) << 24; }
void plain_button(im_surface *s, const Style *style, im_rect b, im_button_state state) {
    if (state != IM_REST || style->palette.theme == IM_CONTRAST) {
        im_draw_button(s, b, IM_BUTTON, state);
        return;
    }
    im_resource_override border = {.kind = 1,
                                   .id = IM_BRUSH_ButtonBorderBrush,
                                   .argb = inset_brush(style->colour[CONTROL], style->colour[STROKE])};
    im_node button = {.kind = IM_ELEM_BUTTON, .res_overrides = &border, .res_override_count = 1};
    im_draw_button_for_node(s, &button, &s->palette, b, IM_BUTTON, state);
    im_fixed r = 4 * s->scale, unit = s->scale < IM_ONE ? IM_ONE : rounded(s->scale);
    im_stroke_edges_argb(s, b, (im_radii){r, r, r, r}, 0, 0, 0, unit, style->colour[STROKE_SECONDARY]);
}

static bool cover_text(View *v, im_surface *s, const Style *style) {
    for (int i = 0; i < v->count; i++) {
        const Element *e = &v->nodes[i];
        if (e->name != v->hidden)
            continue;
        const char *next = e->name;
        for (int line = 0; next; line++) {
            char words[sizeof v->hidden];
            im_fixed w, top = e->box.top + line * grown(v, body.line_height);
            next = cover_line(v, next, words, &w);
            Element one = {.name = words, .size = e->size, .face = e->face};
            one.box = box((e->box.left + e->box.right - w) / 2, top, w, grown(v, body.line_height));
            im_rect b = {scaled(one.box.left, v->scale), scaled(one.box.top, v->scale),
                         scaled(one.box.right, v->scale), scaled(one.box.bottom, v->scale)};
            if (!label(v, s, &one, b, style->colour[e->ink]))
                return false;
        }
    }
    return true;
}
/* What is written on a button. In a contrast theme Windows has a colour for it in each state. */
uint32_t button_ink(const Style *style, im_button_state state, uint32_t otherwise) {
    static const enum im_brush_id inks[] = {
        [IM_REST] = IM_BRUSH_ButtonForeground,
        [IM_HOVER] = IM_BRUSH_ButtonForegroundPointerOver,
        [IM_PRESSED] = IM_BRUSH_ButtonForegroundPressed,
        [IM_DISABLED] = IM_BRUSH_ButtonForegroundDisabled,
    };
    return style->palette.theme == IM_CONTRAST
               ? im_brush_over(&style->palette, inks[state], 0, IM_ONE, IM_ONE)
               : otherwise;
}
/* The approved page looks the same in a pause. Where Windows has a colour for what cannot be used, say so. */
static im_button_state button_state(View *v, Command c) {
    bool rests = v->palette.theme == IM_CONTRAST && v->game->paused && c != RESUME;
    return !c || rests || !available(v, c) ? IM_DISABLED
           : pressed(v, c)                 ? IM_PRESSED
           : v->hover == c                 ? IM_HOVER
                                           : IM_REST;
}
/* The command that an element belongs to: its own, or that of the button before it. */
static Command belongs(const View *v, const Element *e, Command *last) {
    bool on_last = !e->owner && (e->icon || e->name == level_names[v->title]); // it comes after its button
    Command is = e->button ? e->button : on_last ? *last : e->owner;
    *last = e->button ? e->button : *last;
    return is;
}
static bool ringed(const View *v, Command c) {
    bool covered = menu_shown(v) || v->calendar.open || question_shown(v); // the focus is in there
    return c && v->active && !v->focus_lost && v->focus == c && v->keyboard && !covered;
}
uint64_t element_look(View *v, int index, Command *last) {
    const Element *e = element(v, index);
    Command is = belongs(v, e, last);
    int state[] = {e->button,
                   e->icon,
                   e->size,
                   e->radius,
                   e->digit_size,
                   e->owner,
                   e->face,
                   e->ink,
                   e->fill,
                   e->wrapped,
                   e->pinned,
                   button_state(v, is),
                   ringed(v, e->button),
                   e->owner >= DIGIT_1 && !key_available(v, e->owner),
                   is == TOOL_NOTES && v->notes};
    uint64_t look = look_more(look_more(1, state, sizeof state), &e->box, sizeof e->box);
    look = look_more(look, &e->caption, sizeof e->caption);
    return look_more(look, e->name, im_length(e->name));
}
/* The row and the foot, or the page between them. */
static bool elements_draw(View *v, im_surface *s, const Style *style, bool pinned) {
    Command last = NONE;
    for (int i = 0; i < v->count + v->key_count; i++) {
        Element *e = element(v, i);
        Command is = belongs(v, e, &last);
        if (e->pinned != pinned || !surface_shows(s, element_reach(v, e)))
            continue;
        im_rect r = e->box;
        im_rect b = {scaled(r.left, v->scale), scaled(r.top, v->scale), scaled(r.right, v->scale),
                     scaled(r.bottom, v->scale)};
        uint32_t ink = style->colour[e->ink];
        im_rect text_box = b;
        if (e->caption.right)
            text_box = (im_rect){scaled(e->caption.left, v->scale), scaled(e->caption.top, v->scale),
                                 scaled(e->caption.right, v->scale), scaled(e->caption.bottom, v->scale)};
        im_button_state state = button_state(v, is);
        if (e->owner >= DIGIT_1 && !key_available(v, e->owner)) // the page fades the whole key
            ink = faded(ink);
        if (is)
            ink = notes_marked(v, style, is, state) ? style->colour[state == IM_REST ? SELECTED_TEXT : PICK]
                                                    : button_ink(style, state, ink);
        if (e->fill != ROLE_COUNT || e->button) // a contrast theme draws a line around each button
            b = (im_rect){rounded(b.left), rounded(b.top), rounded(b.right), rounded(b.bottom)};
        if (e->button) {
            Command c = e->button;
            if (c >= SAY_CLOSE) // and Resume
                message_button(s, style, e, b, state);
            else if (c >= TOOL_UNDO)
                key_background(v, s, style, e, b, state);
            else if (e->fill == CONTROL)
                plain_button(s, style, b, state);
            else
                im_draw_button(s, b, IM_BUTTON_SUBTLE, state);
            if (ringed(v, c)) {
                im_node focus = {.kind = IM_ELEM_BUTTON,
                                 .absolute_rect = r,
                                 .use_system_focus_visuals = true,
                                 .focus_state = IM_FOCUS_KEYBOARD,
                                 .focus_visual_margin = {-PX(3), -PX(3), -PX(3), -PX(3)},
                                 .focus_visual_primary_thickness = {PX(2), PX(2), PX(2), PX(2)}};
                if (r.top < title_height(v) + PX(3)) // Windows draws its buttons over the title bar.
                    focus.focus_visual_margin.top = title_height(v) - r.top;
                if (!im_input_draw_focus_visual(s, &focus))
                    return false;
            }
        } else if (e->fill != ROLE_COUNT) {
            im_fixed radius = e->radius * v->scale;
            im_radii radii = {radius, radius, radius, radius};
            im_fill_argb(s, b, radii, style->colour[e->fill]);
            im_fixed line = v->scale < IM_ONE ? IM_ONE : v->scale / IM_ONE * IM_ONE;
            if (e->fill == CARD)
                im_stroke_edges_argb(s, b, radii, line, line, line, line, style->colour[CARD_STROKE]);
        }
        if (e->icon) {
            // The approved SVG uses the 20 grid in a pixel-aligned viewport.
            im_surface device = *s;
            device.scale = IM_ONE;
            if (!im_icon_draw_grid(&device, v->allocator, e->icon, IM_ICON_REGULAR, IM_ICON_GRID_20,
                                   symbol_box(r, v->scale), ink, style->colour[CYAN], false))
                return false;
        }
        if ((e->size || e->digit_size) && !e->wrapped && !label(v, s, e, text_box, ink))
            return false;
    }
    return true;
}
/* What scrolls is cut off at the row and at the foot, and the bar tells where it is. */
static bool page_draw(View *v, im_surface *s, const Style *style) {
    bool scrolls = page_scrolls(v);
    if (scrolls && !im_layer_push_clip_rect(s->layers, device_box(v->page.room, v->scale)))
        return false;
    bool ok = elements_draw(v, s, style, false) && (!v->game->paused || cover_text(v, s, style)) &&
              message_draw(v, s, style);
    if (!scrolls)
        return ok;
    im_layer_pop_clip(s->layers);
    im_fixed round = 3 * v->scale / 2;
    im_fill_argb(s, device_box(page_bar(v), v->scale), (im_radii){round, round, round, round},
                 style->colour[SECONDARY]);
    return ok;
}
static bool draw(im_surface *s, const Style *style, View *v) {
    if (!im_title_bar_draw(&v->caption, s) || !elements_draw(v, s, style, true) || !page_draw(v, s, style))
        return false;
    if (!question_draw(v, s, style) || !menu_draw(v, s, style))
        return false;
    if (v->tip.is_open) {
        im_tooltip_set_allocator(&v->tip, v->allocator);
        im_tooltip_paint(&v->tip, s, v->now_ms);
    }
    return true;
}

void view_style(View *v, const Style *style, bool active, bool mica) {
    v->palette = style->palette;
    bool state[] = {style->transparency, active, mica};
    v->ground = look_more(look_more(1, state, sizeof state), &style->palette, sizeof style->palette);
    v->ground = look_more(v->ground, style->colour, sizeof style->colour);
    for (int i = 0; i < 3; i++)
        v->ground = look_more(v->ground, &style->background[i].argb, sizeof style->background[i].argb);
}
bool view_step(View *v, int width, int height, im_fixed scale, bool active) {
    if (v->pressed >= TOOL_UNDO && (!active || v->scale != scale))
        cancel_press(v);
    menu_refresh(v);
    v->scale = scale;
    v->client_width = dip(v, width);
    v->client_height = dip(v, height);
    page_step(v);
    layout(v);
    int lock = v->lock; // a key locks its digit only where it still stands under the finger
    hold_step(v);
    if (v->lock != lock)
        layout(v);
    v->active = active;
    if (!active || !command_enabled(v, v->tip_owner))
        dismiss(v);
    im_tooltip_step_timers(&v->tip, v->now_ms);
    return menu_step(v);
}
typedef struct {
    View *view;
    bool active, mica;
} Drawing;
static bool draw_under(const Piece *piece, const Style *style, void *context) {
    const Drawing *d = context;
    View *v = d->view;
    surface_draw(piece, style, d->active, d->mica);
    if (grid_draw(v, piece, style, v->allocator))
        return true;
    grid_release(&v->board);
    return grid_draw(v, piece, style, v->allocator);
}
static bool draw_over(im_surface *s, const Style *style, void *context) {
    return draw(s, style, ((Drawing *)context)->view);
}
bool render_pieces(View *v, im_surface *dest, const Style *style, bool active, bool mica,
                   const im_dirty_list *pieces) {
    Drawing now = {v, active, mica};
    return title_layout(v, dest, style, active) &&
           surface_pieces(dest, style, v->allocator, pieces, draw_under, draw_over, &now);
}
bool render(View *v, im_surface *dest, const Style *style, bool active, bool mica) {
    im_dirty_list all;
    im_dirty_init(&all, dest->width, dest->height);
    im_dirty_add(&all, (im_irect){0, 0, dest->width, dest->height});
    view_style(v, style, active, mica);
    return view_step(v, dest->width, dest->height, dest->scale, active) &&
           render_pieces(v, dest, style, active, mica, &all);
}
