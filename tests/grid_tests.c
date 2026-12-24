#include "window.h"
#include <impossible/appearance.h>

static unsigned random_state = 354313;
static unsigned choice(unsigned n) {
    random_state = random_state * 1664525u + 1013904223u;
    return (random_state >> 8) % n;
}

// Derive physical edges independently in ninths of a DIP.
static int boundary(int origin, int i, bool end, int dpi) {
    int ninths = origin * 9 + 419 * i - (end ? 9 : 0);
    if (i == 3 || i == 6)
        ninths = origin * 9 + 418 * i + (end ? -9 : 9);
    return (ninths * dpi + 432) / 864;
}
static bool points(View *v) {
    for (int dpi = 96; dpi <= 288; dpi += 12) {
        v->scale = dpi * IM_ONE / 96;
        int cols[1400], rows[1600];
        for (int x = 0; x < 1400; x++)
            cols[x] = -1;
        for (int y = 0; y < 1600; y++)
            rows[y] = -1;
        for (int i = 0; i < 81; i++) {
            int l = boundary(16, i % 9, false, dpi), r = boundary(16, i % 9 + 1, true, dpi);
            int t = boundary(76, i / 9, false, dpi), b = boundary(76, i / 9 + 1, true, dpi);
            im_rect f = grid_focus(v, i);
            if (l != f.left || t != f.top || r != f.right || b != f.bottom)
                return false;
            for (int x = l; x < r; x++)
                cols[x] = i % 9;
            for (int y = t; y < b; y++)
                rows[y] = i / 9;
            if (grid_hit(v, l, t) != i || grid_hit(v, r - 1, b - 1) != i || grid_hit(v, r, t) != -1 ||
                grid_hit(v, l, b) != -1 || grid_hit(v, l - 1, t) != -1 || grid_hit(v, l, t - 1) != -1)
                return false;
        }
        for (int n = 0; n < 30000; n++) {
            int x = choice(1400), y = choice(1600);
            int expect = rows[y] < 0 || cols[x] < 0 ? -1 : 9 * rows[y] + cols[x];
            if (grid_hit(v, x, y) != expect)
                return false;
        }
        if (grid_hit(v, -1, -1) != -1)
            return false;
    }
    return true;
}

static View view;
static Game game;
static uint32_t a[1064 * 900], b[1064 * 900];
static im_surface dest = {.width = 900, .height = 1064, .stride = 900, .pixels = a, .scale = IM_ONE};
static const Piece page = {a, 900, 900, 1064, {0, 0, 900, 1064}};
static Style style;
static bool paint(int count) {
    return grid_draw(&view, &page, &style, view.allocator) && view.board.repainted == count;
}
static int states(im_appearance *system) {
    Position *p = &game.board;
    view.scale = IM_ONE;
    view.active = true;
    appearance(&style, system, USE_DARK);
    p->grid[0] = game.clues[0] = p->grid[1] = p->grid[14] = 5;
    p->selected = 1;
    p->notes[10] = (1 << 5) | (1 << 3) | (1 << 7);
    view.lock = 3;
    if (!paint(81) || !paint(0))
        return 61;
    Square *cells = view.board.cells;
    if (cells[0].clash || !cells[0].fixed || cells[0].fill != MATCH || cells[9].fill != PEER ||
        cells[80].fill != SQUARE || cells[10].bold != ((1 << 5) | (1 << 3)) || cells[1].fill != CLASH_FILL)
        return 62;
    if (a[96 * 900 + 62] != style.colour[GRID_BASE] || a[96 * 900 + 154] != style.colour[BLOCK] ||
        a[96 * 900 + 155] != style.colour[BLOCK])
        return 63;
    int underline = 111 * 900 + 85;
    if (a[underline] != style.colour[CLASH_TEXT])
        return 64;
    p->selected = 80;
    if (!grid_draw(&view, &page, &style, view.allocator) || a[underline] != style.colour[WARN] ||
        cells[0].ink != PRIMARY)
        return 65;
    view.clashes = false;
    if (!paint(1) || a[underline] == style.colour[WARN] || cells[1].ink != CYAN)
        return 66;
    view.clashes = true;
    if (!paint(1) || a[underline] != style.colour[WARN])
        return 67;
    view.entering = true;
    if (!paint(1) || !cells[0].clash)
        return 68;
    view.same = view.peers = false;
    p->selected = 1;
    if (!grid_draw(&view, &page, &style, view.allocator) || cells[0].fill != SQUARE ||
        cells[9].fill != SQUARE)
        return 69;
    // The page behind the start's questions has no puzzle, so no square of it is chosen.
    view.same = view.peers = view.vacant = true;
    if (!grid_draw(&view, &page, &style, view.allocator) || cells[1].fill != SQUARE ||
        cells[0].fill != SQUARE || cells[9].fill != SQUARE)
        return 93;
    view.same = view.peers = view.vacant = false;
    view.hint_cell = p->selected = 0;
    handle(&view, &(im_event){.kind = IM_KEY_DOWN, .key = 39});
    int focus = 73 * 900 + 30;
    if (!render(&view, &dest, &style, true, false) || a[focus] != style.colour[PRIMARY] ||
        a[78 * 900 + 30] != style.colour[ORANGE] || a[79 * 900 + 30] != style.colour[CLASH_FILL])
        return 70;
    handle(&view, &(im_event){.kind = IM_WINDOW_FOCUS_LOST});
    if (!render(&view, &dest, &style, true, false) || a[focus] == style.colour[PRIMARY])
        return 71;
    handle(&view, &(im_event){.kind = IM_WINDOW_ACTIVE_CHANGED, .active = true});
    if (!render(&view, &dest, &style, true, false) || a[focus] != style.colour[PRIMARY])
        return 72;
    handle(&view, &(im_event){.kind = IM_TOUCH_DOWN});
    if (!render(&view, &dest, &style, true, false) || a[focus] == style.colour[PRIMARY])
        return 73;
    handle(&view, &(im_event){.kind = IM_POINTER_MOVE, .x = 32, .y = 90});
    if (!paint(0))
        return 83;
    handle(&view, &(im_event){.kind = IM_TOUCH_CANCEL, .pointer_id = 12});
    if (view.hovered_cell != 0)
        return 84;
    view.entering = false;
    layout(&view);
    handle(&view,
           &(im_event){.kind = IM_POINTER_DOWN, .mouse_button = IM_MOUSE_BUTTON_PRIMARY, .x = 254, .y = 52});
    if (view.pressed != PAUSE)
        return 85;
    handle(&view, &(im_event){.kind = IM_POINTER_MOVE, .x = 82, .y = 98});
    handle(&view,
           &(im_event){.kind = IM_POINTER_UP, .mouse_button = IM_MOUSE_BUTTON_PRIMARY, .x = 82, .y = 98});
    if (view.hovered_cell != 1 || view.pressed)
        return 86;
    handle(&view, &(im_event){.kind = IM_POINTER_LEAVE});
    view.entering = true;
    game.clues[14] = p->grid[14] = 6;
    if (!grid_draw(&view, &page, &style, view.allocator) || cells[14].ink != PRIMARY || !cells[14].fixed)
        return 87;
    system->palette.theme = IM_CONTRAST;
    system->palette.slot[IM_SLOT_COLOR_WINDOW_TEXT] = style.colour[PRIMARY];
    system->palette.slot[IM_SLOT_COLOR_WINDOW] = style.colour[SQUARE];
    view.same = view.peers = true;
    appearance(&style, system, FOLLOW_WINDOWS);
    if (!paint(81))
        return 74;
    if (a[78 * 900 + 88] != style.colour[PRIMARY] || a[78 * 900 + 120] != style.colour[SQUARE])
        return 75;
    view.hovered_cell = 2;
    if (!paint(1) || a[79 * 900 + 130] != style.colour[PRIMARY])
        return 88;
    view.hovered_cell = 40;
    if (!paint(2) || a[grid_focus(&view, 40).top * 900 + 3 * 900 + 223] != style.colour[SQUARE])
        return 89;
    view.hovered_cell = -1;
    if (!paint(1))
        return 90;
    uint64_t masks[4] = {0};
    for (int n = 1; n <= 4; n++) {
        p->colour[40] = n % 4;
        if (!paint(1))
            return 76;
        im_rect r = grid_focus(&view, 40);
        for (int j = 0; j < 6; j++)
            for (int k = 0; k < 6; k++)
                if (a[(r.top + 1 + j) * 900 + r.right - 7 + k] == style.colour[PRIMARY])
                    masks[n % 4] |= 1ULL << (6 * j + k);
    }
    if (masks[0] || !masks[1] || !masks[2] || masks[3] != ((1ULL << 36) - 1) || masks[1] == masks[2] ||
        masks[1] == masks[3] || masks[2] == masks[3])
        return 77;
    p->notes[40] = 1 << 3;
    if (!paint(1))
        return 80;
    im_rect r = grid_focus(&view, 40);
    uint32_t note[16 * 16];
    for (int j = 0; j < 16; j++)
        memcpy(note + 16 * j, a + (r.top + j) * 900 + r.right - 16, 16 * 4);
    p->colour[40] = 3;
    if (!paint(1) || a[(r.top + 2) * 900 + r.left + 2] != style.colour[PRIMARY])
        return 81;
    for (int j = 0; j < 16; j++)
        if (memcmp(note + 16 * j, a + (r.top + j) * 900 + r.right - 16, 16 * 4))
            return 82;
    p->notes[40] = (1 << 1) | (1 << 3) | (1 << 7) | (1 << 9);
    if (!paint(1))
        return 91;
    im_rect box = grid_cell(view.grid, 40);
    im_rect shifted = grid_note(box, 3, cells[40]);
    p->colour[40] = 0;
    if (!paint(1) || grid_note(box, 3, cells[40]).left - shifted.left != 4 * IM_ONE)
        return 92;
    return 0;
}

int grid_tests(void) {
    if (!view_init(&view, &game) || !points(&view))
        return 60;
    im_appearance system;
    im_appearance_defaults(&system);
    int error = states(&system);
    if (error)
        return error;
    im_appearance_defaults(&system);
    Position *p = &game.board;
    for (int n = 0; n < 1000; n++) {
        int steps = choice(6) + 1;
        for (int j = 0; j < steps; j++) {
            int i = choice(81);
            switch (choice(15)) {
            case 0:
                p->selected = i;
                break;
            case 1:
                view.hovered_cell = i;
                break;
            case 2:
                view.hint_cell = i;
                break;
            case 3:
                view.same = !view.same;
                break;
            case 4:
                view.peers = !view.peers;
                break;
            case 5:
                view.lock = choice(10);
                break;
            case 6:
                view.clashes = !view.clashes;
                break;
            case 7:
                p->colour[i] = choice(4);
                break;
            case 8:
                view.entering = !view.entering;
                break;
            case 9:
                view.grid_keyboard = view.keyboard = choice(2);
                break;
            case 10:
                view.hint_cell = choice(82) - 1;
                break;
            default:
                p->grid[i] = choice(10);
                p->notes[i] = p->grid[i] ? 0 : choice(512) * 2;
                break;
            }
        }
        if (n % 50 == 0)
            view.scale = IM_ONE + choice(5) * IM_ONE / 4;
        if (n % 19 == 0)
            appearance(&style, &system, choice(2) ? USE_LIGHT : USE_DARK);
        dest.scale = view.scale;
        dest.width = 450 * view.scale / IM_ONE;
        dest.height = 532 * view.scale / IM_ONE;
        size_t bytes = (size_t)dest.stride * dest.height * 4;
        memset(a, n, bytes);
        memset(b, n, bytes);
        const Piece one = {a, 900, dest.width, dest.height, {0, 0, dest.width, dest.height}};
        Piece fresh = one;
        fresh.pixels = b;
        if (!grid_draw(&view, &one, &style, view.allocator))
            return 78;
        Grid saved = view.board;
        view.board = (Grid){0};
        if (!grid_draw(&view, &fresh, &style, view.allocator) || view.board.repainted != 81 ||
            memcmp(a, b, bytes))
            return 79;
        grid_release(&view.board);
        view.board = saved;
    }
    // At 125 percent the same grid a DIP further has as many pixels, and its lines round to others.
    view.scale = dest.scale = IM_ONE * 5 / 4;
    dest.width = 460 * 5 / 4;
    dest.height = 532 * 5 / 4;
    size_t bytes = (size_t)dest.stride * dest.height * 4;
    im_rect place = view.grid;
    int width = 0;
    for (int further = 0; further < 2; further++) {
        view.grid.left = place.left + further * IM_ONE;
        view.grid.right = place.right + further * IM_ONE;
        memset(a, 0, bytes);
        memset(b, 0, bytes);
        const Piece one = {a, dest.stride, dest.width, dest.height, {0, 0, dest.width, dest.height}};
        Piece fresh = one;
        if (!grid_draw(&view, &one, &style, view.allocator) || (width && view.board.image.width != width))
            return 80;
        width = view.board.image.width;
        Grid saved = view.board;
        view.board = (Grid){0};
        fresh.pixels = b;
        if (!grid_draw(&view, &fresh, &style, view.allocator) || memcmp(a, b, bytes))
            return 81;
        grid_release(&view.board);
        view.board = saved;
    }
    view.grid = place;
    grid_release(&view.board);
    return 0;
}
