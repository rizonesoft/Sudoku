/* Every state of the design at every scale that Windows has, held against its own arithmetic: where each edge
   is, that no line is blurred, and that each text is the same text drawn alone at its real size. */
#include "ink.h"
#include <impossible/text.h>

#define DIP(n) ((n) * IM_ONE)
static Style style;
static im_surface frame;
static bool quiet; /* a planted fault is expected to be found */
static int faults, seen[4];
enum { TEXTS, EDGES, SYMBOLS, GRIDS };

static bool fault(const char *what, const char *name, int a, int b) {
    if (!quiet && faults++ < 20) {
        im_text t = {0};
        im_add(&t, scene);
        im_add(&t, " at ");
        im_add_number(&t, (unsigned)(view.scale * 100LL / IM_ONE), 1);
        im_add(&t, style.palette.theme == IM_LIGHT ? " light: " : " dark: ");
        im_add(&t, what);
        im_add(&t, " \"");
        im_add(&t, name);
        im_add(&t, a < 0 ? "\" -" : "\" ");
        im_add_number(&t, (unsigned)(a < 0 ? -a : a), 1);
        im_add(&t, b < 0 ? " -" : " ");
        im_add_number(&t, (unsigned)(b < 0 ? -b : b), 1);
        im_add(&t, "\n");
        im_print(t.data);
        im_text_free(&t);
    }
    return false;
}
/* The whole pixel nearest to a place in the drawing. A half goes up. */
static int at(im_fixed units) {
    double exact = units / 65536.0 * (view.scale / 65536.0);
    int whole = (int)exact;
    return exact - whole >= 0.5 ? whole + 1 : whole;
}
static bool draw(int percent) {
    im_free(frame.pixels);
    int w = (450 * percent + 50) / 100, h = (view.height * percent + 50) / 100;
    frame = (im_surface){.width = w, .height = h, .stride = w, .scale = percent * IM_ONE / 100};
    frame.pixels = im_alloc((size_t)w * h * 4);
    return frame.pixels && render(&view, &frame, &style, true, false);
}
static uint32_t *pixel(int x, int y) { return frame.pixels + (size_t)y * frame.stride + x; }
/* The drawing itself, read from its own file: where each part is, in units of 96 DPI, and its two fills. */
typedef struct {
    const char *name;
    int length;
    double left, top, right, bottom, radius;
    uint32_t fill[2], end[2]; /* the colours of the dark and the light theme, and where a run of them ends */
    bool text, filled, used, over; /* over: of a menu or a dialog */
} Drawn;
static const char drawing[] = {
#embed "../design/layout.json"
    , 0};
static Drawn drawn[PARTS * 4];
static int drawn_count, dialog; /* the first part of a dialog, or 0 */
static bool in_drawing;
static bool begins(const char *text, const char *with) {
    while (*with && *text == *with)
        text++, with++;
    return !*with;
}
static const char *after(const char *from, const char *what) {
    while (*from && !begins(from, what))
        from++;
    return *from ? from + im_length(what) : NULL;
}
static double number(const char **at) {
    double n = 0, part = 1;
    for (; **at >= '0' && **at <= '9'; ++*at)
        n = n * 10 + (**at - '0');
    if (**at == '.')
        for (++*at; **at >= '0' && **at <= '9'; ++*at)
            n += (**at - '0') * (part /= 10);
    return n;
}
/* "rgb(31, 41, 54)" or "rgba(255, 255, 255, 0.06)" */
static uint32_t colour(const char **at) {
    *at = after(*at, "rgb");
    bool see_through = **at == 'a';
    *at += see_through ? 2 : 1;
    uint32_t argb = see_through ? 0 : 0xff;
    for (int i = 0; i < 3; i++) {
        argb = argb << 8 | (uint32_t)number(at);
        *at += i < 2 || see_through ? 2 : 0;
    }
    return see_through ? argb | (uint32_t)(number(at) * 255 + 0.5) << 24 : argb;
}
static bool wrong(const char *what, const Drawn *d, int a, int b) {
    char name[24] = "";
    for (int i = 0; i < d->length && i < 23; i++)
        name[i] = d->name[i];
    return fault(what, name, a, b);
}
static bool named(const Drawn *d, const char *name) {
    return begins(d->name, name) && d->length == (int)im_length(name);
}
/* The questions of opening and closing the program are not among the drawn states, but they are built like
   the drawn ones. Their parts are where the program says, and have to be seen there all the same. */
static bool as_shown(void) {
    static Element all[PARTS * 2];
    int n = 0;
    for (int i = 0; i < view.count + view.key_count; i++)
        all[n++] = *element(&view, i);
    dialog = n;
    n += question_elements(&view, all + n);
    for (int i = 0; i < n; i++) {
        const Element *e = &all[i];
        bool filled = e->fill != ROLE_COUNT;
        uint32_t fill = filled ? style.colour[e->fill] : 0;
        uint32_t end = e->fill == ACTION_TOP ? style.colour[ACTION_BOTTOM] : fill;
        drawn[i] = (Drawn){.name = e->name,
                           .length = (int)im_length(e->name),
                           .left = e->box.left / 65536.0,
                           .top = e->box.top / 65536.0,
                           .right = e->box.right / 65536.0,
                           .bottom = e->box.bottom / 65536.0,
                           .radius = e->radius,
                           .fill = {fill, fill},
                           .end = {end, end},
                           .filled = filled};
    }
    drawn_count = n;
    in_drawing = false;
    return n > dialog + 4;
}
static bool read_drawing(void) {
    in_drawing = true;
    char key[40] = "\"";
    size_t n = im_length(scene);
    memcpy(key + 1, scene, n);
    memcpy(key + 1 + n, "\": {\"size\"", 11);
    const char *at = after(drawing, key), *end = at ? after(at, "\n]}") : NULL;
    drawn_count = dialog = 0;
    double window = 0, grow = 0, down = 0;
    if (!at)
        return as_shown();
    for (; (at = after(at, "{\"name\": \"")) && at < end;) {
        Drawn *d = &drawn[drawn_count++];
        *d = (Drawn){.name = at};
        while (*at != '"')
            at++, d->length++;
        const char *next = after(at, "\"fill\": [");
        const char *text = after(at, "\"text\": ");
        d->text = text && text < next;
        at = after(at, "\"box\": [");
        d->left = number(&at), at += 2, d->top = number(&at), at += 2;
        d->right = d->left + number(&at), at += 2, d->bottom = d->top + number(&at);
        at = after(at, "\"radius\": ");
        d->radius = number(&at);
        at = next;
        for (int i = 0; i < 2; i++) {
            const char *close = after(++at, "\"");
            if ((d->filled = close - at > 1) && !begins(at, "color(")) { // that one is a square's
                d->fill[i] = d->end[i] = colour(&at);
                for (const char *more = at; (more = after(more, "rgb")) && more < close; at = more)
                    more -= 3, d->end[i] = colour(&more);
            }
            at = close + 2;
        }
        // The page is as high as it is in the drawing, rounded up, and a dialog is in its middle or fills it.
        if (named(d, "win"))
            window = d->bottom, grow = view.height - window;
        if (named(d, "smoke"))
            dialog = drawn_count - 1, d->bottom += grow;
        else if (dialog) {
            if (named(d, "dlg")) {
                bool fills = d->bottom - d->top + 56 > window - 32 + 31.9;
                grow = fills ? grow : 0;
                down = 32 + (int)((view.height - 32 - (d->bottom - d->top + grow)) / 2) - d->top;
            }
            const Drawn *top = &drawn[dialog + 2];
            bool foot = drawn_count > dialog + 3 && d->top > top->bottom - 1;
            d->top += down + (foot ? grow : 0);
            d->bottom += down + (foot || drawn_count <= dialog + 3 ? grow : 0);
        }
        d->over = dialog || (drawn_count > 1 && (named(d, "fly") || d[-1].over));
    }
    return drawn_count > 100;
}
/* The whole pixel where the drawing has an edge: nearest to units * scale, half up. */
static int edge_at(double units) {
    double exact = units * (view.scale / 65536.0);
    int whole = (int)(exact + 1e-6);
    return exact - whole >= 0.5 - 1e-6 ? whole + 1 : whole;
}
/* Whether another part of the drawing takes this whole side: it is under what is opened over the window, or a
   part that begins on the same line is drawn on it and looked at itself. */
static bool hidden(int i, int side) {
    const Drawn *d = &drawn[i];
    double s = 4 * IM_ONE / (double)view.scale; // four pixels
    double box[4] = {d->left, d->top, d->right, d->bottom};
    if (side < 2)
        box[side ? 1 : 3] = box[side ? 3 : 1];
    else
        box[side & 1 ? 0 : 2] = box[side & 1 ? 2 : 0];
    for (int k = i + 1; k < drawn_count; k++) {
        const Drawn *o = &drawn[k];
        double wide = o->over && !d->over ? 80 + s : s;
        if (o->filled && !named(o, "smoke") && o->left - wide <= box[0] && o->top - wide <= box[1] &&
            o->right + wide >= box[2] && o->bottom + wide >= box[3])
            return true;
    }
    return false;
}
static bool square(const Drawn *d) { return d->filled && begins(d->name, "Row "); }
/* Whether anything that comes later in the drawing is within four pixels of this place, or a dialog or a menu
   with its shadow. The smoke covers nothing: what is under it is seen through it. The squares fill the grid
   up to its edge, so they are its first pixels, and what is written in a square keeps away from its edge. */
static bool covered(int i, int x, int y) {
    double s = view.scale / 65536.0;
    bool grid = named(&drawn[i], "Sudoku grid") || square(&drawn[i]);
    for (int k = i + 1; k < drawn_count; k++) {
        const Drawn *d = &drawn[k];
        if (named(d, "smoke") ||
            (grid && !d->over && (square(d) || (d->text && !d->filled && d->bottom < 496))))
            continue;
        double wide = drawn[i].over     ? 4
                      : named(d, "dlg") ? 80 * s
                      : named(d, "fly") ? 40 * s
                                        : (d->filled ? 4 : 0);
        if (x >= d->left * s - wide && x < d->right * s + wide && y >= d->top * s - wide &&
            y < d->bottom * s + wide)
            return true;
    }
    return false;
}
/* What a colour of the drawing gives on this pixel. */
static uint32_t on(uint32_t fill, uint32_t back) {
    uint32_t is = 0;
    for (int shift = 0; shift < 24; shift += 8)
        is |=
            ((fill >> shift & 255) * (fill >> 24) + (back >> shift & 255) * (255 - (fill >> 24)) + 127) / 255
            << shift;
    return is;
}
static int far(uint32_t a, uint32_t b) {
    int most = 0;
    for (int shift = 0; shift < 24; shift += 8) {
        int d = (int)(a >> shift & 255) - (int)(b >> shift & 255);
        most = d > most ? d : -d > most ? -d : most;
    }
    return most;
}
/* Where a square of the grid begins or ends, from its ninths: 1 between two squares, 2 at a box. */
static double grid_units(im_fixed origin, int i, bool end) {
    int64_t n =
        9LL * origin + (int64_t)(view.grid.right - view.grid.left + IM_ONE) * i - (end ? 9LL * IM_ONE : 0);
    if (i == 3 || i == 6)
        n += (end ? -9LL : 9LL) * IM_ONE - (end ? (int64_t)IM_ONE * i - 9LL * IM_ONE : (int64_t)IM_ONE * i);
    return n / 9.0 / 65536;
}
static int grid_edge(im_fixed origin, int i, bool end) {
    double exact = grid_units(origin, i, end) * (view.scale / 65536.0);
    int whole = (int)exact;
    return exact - whole >= 0.5 - 1e-6 ? whole + 1 : whole;
}
/* One edge of a part in the frame: the first pixel of the part is at (x, y), and (dx, dy) points into it. */
typedef struct {
    const Drawn *d;
    uint32_t fill, under; /* its colour, and that of the part whose edge is on the same line, or 0 */
    int dx, dy, deep;
    int digit; /* of a key, or 0 */
    bool round;
} Edge;
/* Beside it is what the part stands on, up to the last pixel, the first pixel of the part is another colour,
   and further in it has the colour that the drawing gives. */
static bool boundary(const Edge *e, int x, int y) {
    const Drawn *d = e->d;
    int dx = e->dx, dy = e->dy;
    bool board = named(d, "Sudoku grid"), cell = square(d), top = named(d, "top");
    // These have a line around them, which is outside their box.
    bool over = named(d, "fly") || named(d, "dlg") || (top && e->under); // it has a soft shadow too
    bool lined =
        board || cell || named(d, "veil") || over || top || (e->digit && style.palette.theme == IM_LIGHT);
    int lines = lined ? edge_at(1) : 0, out = lines + 1, wide = view.scale / IM_ONE;
    bool ring =
        named(d, "lock") || (cell && view.hint_cell == (d->name[4] - '1') * 9 + d->name[14] -
                                                           '1'); // a locked digit and the square of a hint
    int inner = ring ? 3 * wide + 2 : 2 * wide;
    if (e->round) // where its whole height begins
        inner = (int)(d->radius * view.scale / IM_ONE) + 1;
    inner = inner < e->deep ? inner : e->deep;
    if (x - (out + 1) * dx < 0 || y - (out + 1) * dy < 0 || x - (out + 1) * dx >= frame.width ||
        y - (out + 1) * dy >= frame.height) {
        if (x < 0 || y < 0 || x >= frame.width || y >= frame.height)
            return wrong("frame edge outside frame", d, x, y);
        int nx = x + dx, ny = y + dy;
        if (nx < 0 || ny < 0 || nx >= frame.width || ny >= frame.height)
            return true;
        int jump = far(*pixel(x, y), *pixel(nx, ny));
        return jump <= 3 || wrong("frame edge of the drawing", d, jump, x);
    }
    uint32_t back = *pixel(x - out * dx, y - out * dy), first = *pixel(x, y), beside = *pixel(x - dx, y - dy);
    uint32_t want = on(e->fill, e->under ? on(e->under, back) : back);
    uint32_t is = *pixel(x + inner * dx, y + inner * dy);
    int step = far(first, beside), before = far(back, *pixel(x - (out + 1) * dx, y - (out + 1) * dy));
    // The line under the upper part of a dialog is seen through, and is drawn over it: where that part goes
    // on under the line only the colour of the line tells.
    bool line = true;
    for (int i = 1; top && dy < 0 && i <= lines; i++)
        line = line && far(*pixel(x, y - i * dy), on(style.colour[CARD_STROKE], back)) <= 1;
    bool shadow = e->digit && dy < 0;                                    // a key has one under it
    bool pale = e->digit && !key_enabled(&view, DIGIT_1 + e->digit - 1); // its digit is used up
    // The line around a key is darker than what is behind it, never on the way to the colour of the key.
    bool half = e->digit && lined && step + 1 < far(first, back);
    // Beside a square is a line of the grid, and grid() has its width. A colour of the player is seen
    // through.
    bool like = far(is, want) <= 8 || (pale && far(is, back) >= 3) || (cell && e->fill >> 24 < 255);
    return (!half && line && step >= (e->round ? 1 : 3) &&
            (lined || e->round || step * 4 >= far(want, back)) &&
            (cell || shadow || before <= (over ? 8 : 3)) && (board || like)) ||
           wrong("edge of the drawing", d, step * 1000 + before, far(is, want) * 1000 + far(want, back));
}
static int filled_squares(void) {
    int full = 0;
    for (int i = 0; i < 81; i++)
        full += view.game->board.grid[i] != 0;
    return full;
}
/* Each edge of each part that the drawing fills, wherever it is seen: no part and no side is left out by
   name. Where one is right it is also made wrong by a pixel, first further out and then further in, and that
   has to be found. */
static bool edges(void) {
    static const int middle[] = {50, 40, 60, 30, 70, 20, 80, 25, 75, 15, 85, 90, 95},
                     third[] = {33, 67}; // between notes
    bool ok = true;
    int light = style.palette.theme == IM_LIGHT, keys = 0;
    double s = view.scale / 65536.0;
    for (int i = 1; i < drawn_count; i++) {
        const Drawn *d = &drawn[i];
        Edge e = {.d = d, .digit = named(d, "button") || named(d, "lock") ? ++keys : 0};
        for (int side = 0; side < 4 && d->filled && (d->right - d->left) * s >= 1; side++) {
            bool across = side < 2, far_side = side & 1, fine = false;
            double from = across ? d->left : d->top, to = across ? d->right : d->bottom;
            double where = across ? far_side ? d->bottom : d->top : far_side ? d->right : d->left;
            // Each edge has one exact expected pixel, rounded half up from the approved layout.
            int expected;
            if (square(d)) // laid out in whole pixels, and as_drawn() has held its place against the drawing
                expected = grid_edge(across ? view.grid.top : view.grid.left,
                                     d->name[across ? 4 : 14] - '1' + far_side, far_side);
            else if (e.digit) { // nine keys across the 418-wide grid from SPEC.md "Layout"
                double key_edge = side == 0   ? 562.0
                                  : side == 1 ? 562.0 + 418.0 * 31.0 / 250.0
                                  : side == 2 ? 16.0 + (418.0 + 4.18) * (e.digit - 1) / 9.0
                                              : 16.0 + (418.0 + 4.18) * e.digit / 9.0 - 4.18;
                expected = edge_at(key_edge);
            } else if (in_drawing && named(d, "i") && side == 3)
                expected = edge_at(d[-1].left + (d[-1].right - d[-1].left) * filled_squares() / 81.0);
            else if (named(d, "smoke") && side == 3)
                expected = frame.width;
            else
                expected = edge_at(where);
            e.round = (to - from) * s < 8;
            e.dx = across ? 0 : far_side ? -1 : 1;
            e.dy = across ? far_side ? -1 : 1 : 0;
            e.deep = (int)((across ? d->bottom - d->top : d->right - d->left) * s / 2);
            e.fill = side == 1 ? d->end[light] : d->fill[light];
            if (!across)
                e.fill = on(0x80000000 | (d->end[light] & 0xffffff), d->fill[light]) |
                         (d->fill[light] & 0xff000000);
            e.under = named(d, "top") && side != 1 ? d[-1].fill[light] : 0;
            if (dialog && i < dialog) // through the smoke
                e.fill = on(drawn[dialog].fill[light], e.fill) | (e.fill & 0xff000000);
            bool looked = false;
            for (int k = 0; k < (square(d) ? 2 : 13); k++) {
                int along = (int)((from + (to - from) * (square(d) ? third : middle)[k] / 100) * s);
                int px = expected - far_side;
                if (covered(i, across ? along : px, across ? px : along))
                    continue;
                int x = across ? along : px, y = across ? px : along;
                fine = boundary(&e, x, y);
                bool was = quiet;
                quiet = true;
                if (fine && x - e.dx >= 0 && y - e.dy >= 0 && x - e.dx < frame.width &&
                    y - e.dy < frame.height) {
                    uint32_t *first = pixel(x, y), *beside = pixel(x - e.dx, y - e.dy), a = *first,
                             b = *beside;
                    *beside = a;
                    bool found = !boundary(&e, x, y);
                    *beside = b;
                    *first = b;
                    found = !boundary(&e, x, y) && found;
                    *first = a;
                    if (named(d, "top") && side == 1) { // it goes on under its line
                        uint32_t base = *pixel(x, y - (edge_at(1) + 1) * e.dy);
                        *beside = on(style.colour[CARD_STROKE], on(e.fill, base));
                        found = !boundary(&e, x, y) && found;
                        *beside = b;
                    }
                    quiet = was;
                    fine = found || wrong("a pixel more or less is not found", d, side, 0);
                } else if (fine && x >= 0 && y >= 0 && x < frame.width && y < frame.height) {
                    uint32_t *first = pixel(x, y), a = *first;
                    *first = a ^ 0x202020u;
                    bool found = !boundary(&e, x, y);
                    *first = a;
                    quiet = was;
                    fine = found || wrong("a frame edge strip is not found", d, side, 0);
                }
                quiet = was;
                ok = fine && ok;
                seen[EDGES]++;
                looked = true;
                break;
            }
            if (!looked && !hidden(i, side))
                ok = wrong("a side that nothing looked at", d, side, 0);
        }
    }
    return ok;
}
/* A symbol is the one of the SDK, drawn alone in the same whole pixels on what is behind it. */
static bool symbols(const Element *part, int n) {
    static uint32_t alone[80 * 80];
    bool ok = true;
    for (int i = 0; i < n; i++) {
        const Element *e = &part[i];
        if (!e->icon)
            continue;
        int l = at(e->box.left), t = at(e->box.top), worst = 0;
        int w = at(e->box.right) - l, h = at(e->box.bottom) - t; // each edge once, and a square between them
        w = h = w < h ? w : h;
        if (w < 8 || w > 80 || e->box.right - e->box.left != e->box.bottom - e->box.top)
            return fault("symbol size", e->name, w, h);
        for (int k = 0; k < w * h; k++)
            alone[k] = *pixel(l - 1, t + k / w);
        im_surface s = {.pixels = alone, .width = w, .height = h, .stride = w, .scale = IM_ONE};
        uint32_t tone = style.colour[e->ink];
        if (e->icon == IM_ICON_CHEVRON_DOWN_SMALL && question_shown(&view))
            tone = (tone & 0xffffff) | (tone >> 24) * 4 / 5 << 24;
        if (!im_icon_draw_grid(&s, view.allocator, e->icon, IM_ICON_REGULAR, IM_ICON_GRID_20,
                               (im_rect){0, 0, DIP(w), DIP(h)}, tone, style.colour[CYAN], false))
            return false;
        int ink = 0;
        for (int k = 0; k < w * h; k++)
            for (int shift = 0; shift < 24; shift += 8) {
                int d = (int)(alone[k] >> shift & 255) - (int)(*pixel(l + k % w, t + k / w) >> shift & 255);
                int far = (int)(alone[k] >> shift & 255) - (int)(alone[k / w * w] >> shift & 255);
                worst = d > worst ? d : -d > worst ? -d : worst;
                ink = far > ink ? far : -far > ink ? -far : ink;
            }
        seen[SYMBOLS]++;
        if (worst > 8 || ink < 30)
            ok = fault("symbol", e->name, worst, ink);
    }
    return ok;
}
/* Each line between two squares is whole and of one colour, and each square begins right beside it. */
static bool grid(void) {
    if (view.game->paused || menu_shown(&view) || question_shown(&view))
        return true;
    bool ok = true;
    for (int i = 0; i < 8; i++)
        for (int across = 0; across < 2; across++) {
            im_fixed from = across ? view.grid.top : view.grid.left;
            int end = grid_edge(from, i + 1, true), begin = grid_edge(from, i + 1, false);
            bool thick = i == 2 || i == 5;
            if (begin - end < (thick ? 2 : 1) ||
                begin - end > (thick ? 2 : 1) * ((view.scale + IM_ONE - 1) / IM_ONE) + 1)
                ok = fault("line width", across ? "row" : "column", i, begin - end);
            for (int k = 0; k < 9; k++) {
                im_fixed other = across ? view.grid.left : view.grid.top;
                int low = grid_edge(other, k, false), high = grid_edge(other, k + 1, true);
                uint32_t want = 0xff000000 | style.colour[thick ? BLOCK : GRID_BASE];
                for (int p = low; p < high; p++)
                    for (int q = end - 1; q <= begin; q++) {
                        uint32_t is = 0xff000000 | (across ? *pixel(p, q) : *pixel(q, p));
                        if ((is == want) != (q >= end && q < begin)) {
                            fault("grid line", across ? "row" : "column", i * 9 + k, q - end);
                            return false;
                        }
                    }
                seen[GRIDS]++;
            }
        }
    return ok;
}
static bool texts(void) {
    static Line line[LINES];
    int page = lines(line), n = page + grid_lines(line + page);
    bool ok = (question_shown(&view) ? page >= 3 : page > 4) || fault("few texts", "", page, 0);
    for (int i = 0; i < n; i++) {
        Ink got;
        seen[TEXTS]++;
        if (!ink(&frame, &line[i], &got))
            ok = fault("no text", line[i].text, 0, 0);
        else if (got.off > 8 || (i < page && got.down)) // a digit is in the middle of its square instead
            ok = fault("text", line[i].text, got.off, got.down);
    }
    return ok;
}
static Element part[PARTS];
static int64_t gap(int64_t a, int64_t b) { return a > b ? a - b : b - a; }
static bool near(double a, im_fixed b, double most) {
    double d = a - b / 65536.0;
    return d <= most && -d <= most;
}
/* Every element that the program shows is one of the drawing, at its place, and the drawing has no other. A
   text has the width of its letters, which another program measured. */
static bool as_drawn(void) {
    static Element all[PARTS * 2];
    int n = 0;
    for (int i = 0; i < view.count + view.key_count; i++)
        all[n++] = *element(&view, i);
    n += menu_elements(&view, all + n);
    n += question_elements(&view, all + n);
    double wider = gap(view.client_width, 450 * IM_ONE) / 65536.0;
    for (int i = 0; i < drawn_count; i++)
        drawn[i].used = false;
    for (int i = 0; i < n; i++) {
        const Element *e = &all[i];
        bool text = e->size || e->digit_size;
        double most = text ? 0.2 : 0.03;
        Drawn *found = NULL;
        for (int k = 0; k < drawn_count && !found; k++) {
            Drawn *d = &drawn[k];
            if (!d->used && d->text == text && named(d, e->name) &&
                near(d->left, e->box.left, most + wider) && near(d->right, e->box.right, most + wider) &&
                near(d->top, e->box.top, 0.03) && near(d->bottom, e->box.bottom, 0.03))
                found = d;
        }
        if (!found)
            return fault("not where it is drawn", e->name, e->box.left / 655, e->box.top / 655);
        found->used = true;
    }
    const Drawn *board = NULL;
    int squares = 0;
    for (int i = 0; i < drawn_count; i++) {
        const Drawn *d = &drawn[i];
        if (named(d, "Sudoku grid"))
            board = d;
        else if (d->filled && begins(d->name, "Row ")) {
            // "Row 1, column 1"; the thick line of a box lies over the edges beside it
            const double edge[] = {d->left, d->top, d->right, d->bottom};
            for (int k = 0; k < 4; k++) {
                int line = d->name[k & 1 ? 4 : 14] - '1' + k / 2;
                double is = grid_units(k & 1 ? view.grid.top : view.grid.left, line, k > 1);
                if (line != 3 && line != 6 && !near(edge[k], (im_fixed)(is * IM_ONE), 0.03 + wider))
                    return wrong("a square not where it is drawn", d, (int)(is * 100), k);
            }
            squares++;
        } else if (board && !d->over)
            continue;               // a square, a note or the veil of a pause, which grid() and texts() have
        else if (!d->used && i > 1) // the window and its name
            return wrong("drawn and not there", d, i, 0);
    }
    return (board && squares == 81 && near(board->left, view.grid.left, 0.03 + wider) &&
            near(board->right, view.grid.right, 0.03 + wider) && near(board->top, view.grid.top, 0.03) &&
            near(board->bottom, view.grid.bottom, 0.03 + wider)) ||
           fault("the grid", "", view.grid.left / 655, view.grid.top / 655);
}
static bool whole(void) {
    int n = parts(part);
    bool ok = read_drawing() || fault("no drawing", "", 0, 0);
    ok = ok && (!in_drawing || as_drawn());
    ok = edges() && ok;
    ok = symbols(part, n) && ok;
    ok = grid() && ok;
    return texts() && ok;
}
/* What has to be found. */
static bool planted(void) {
    scene = states[0];
    if (!prepare())
        return false;
    view.reduced = true;
    bool found = true;
    for (int which = 0; which < 8 && found; which++) {
        quiet = false;
        if (!draw(150) || !whole())
            return false;
        quiet = true;
        if (which == 0) { // a frame of 100 percent, stretched
            im_surface large = frame;
            frame.pixels = NULL;
            if (!draw(100))
                return false;
            for (int y = 0; y < large.height; y++)
                for (int x = 0; x < large.width; x++) {
                    int from = y * 2 / 3 < frame.height ? y * 2 / 3 : frame.height - 1;
                    large.pixels[y * large.stride + x] = *pixel(x * 2 / 3, from);
                }
            im_free(frame.pixels);
            frame = large;
            view.scale = large.scale;
        } else if (which < 4) {
            static Line line[LINES];
            int n = lines(line), k = 0;
            while (k < n && !im_equal(line[k].text, "New puzzle"))
                k++;
            if (k == n)
                return false;
            im_fixed s = view.scale;
            int l = scaled(line[k].x, s) / IM_ONE, t = at(line[k].top), b = at(line[k].bottom);
            if (which == 1) // a letter goes
                for (int y = t; y < b; y++)
                    for (int x = l + 50; x < l + 62; x++)
                        *pixel(x, y) = *pixel(l - 4, y);
            else if (which == 2) // the text is a pixel higher than it should be, by a row drawn twice
                for (int y = b; y > (t + b) / 2; y--)
                    memcpy(pixel(l, y), pixel(l, y - 1), 100 * sizeof(uint32_t));
            else // it is a pixel wider
                for (int y = t; y < b; y++)
                    memmove(pixel(l + 41, y), pixel(l + 40, y), 70 * sizeof(uint32_t));
        } else if (which ==
                   4) { // a column of squares stands a pixel further, so that there is a gap and an overlap
            int x = grid_edge(view.grid.left, 4, false), y0 = at(view.grid.top), y1 = at(view.grid.bottom);
            for (int y = y0; y < y1; y++)
                memmove(pixel(x + 1, y), pixel(x, y), 40 * sizeof(uint32_t));
        } else {
            Element *e = view.keys;
            while (e->button != DIGIT_9)
                e++;
            int x = at(e->box.left);
            for (int y = at(e->box.top); y < at(e->box.bottom); y++) {
                uint32_t a = *pixel(x - 2, y), c = *pixel(x, y);
                if (which == 5) // half a pixel beside a key
                    *pixel(x - 1, y) = 0xff000000 | ((a >> 1 & 0x7f7f7f) + (c >> 1 & 0x7f7f7f));
                for (int k = 0; k < 9 && which == 6; k++) // no edge at all, but a run from one to the other
                    *pixel(x + k, y) = a;
                if (which == 7) // the key stands three pixels further, and the program says so too
                    memmove(pixel(x + 3, y), pixel(x, y), 40 * sizeof(uint32_t));
            }
            if (which == 7)
                e->box.left += 2 * IM_ONE, e->box.right += 2 * IM_ONE;
        }
        found = !whole();
        if (which == 7)
            for (int k = 0; k < view.key_count; k++)
                if (view.keys[k].button == DIGIT_9)
                    view.keys[k].box.left -= 2 * IM_ONE, view.keys[k].box.right -= 2 * IM_ONE;
        if (!found) {
            quiet = false;
            fault("not found", "planted", which, 0);
        }
    }
    quiet = false;
    view_release(&view);
    if (!found)
        return false;
    // Start in new-puzzle at 150 percent: left 69 * 1.5 = 103.5 must round half up to 104, never 103 or 105.
    scene = "new-puzzle";
    if (!prepare())
        return false;
    view.reduced = true;
    for (int shift = -1; shift <= 1 && found; shift += 2) {
        quiet = false;
        if (!draw(150) || !whole()) {
            view_release(&view);
            return false;
        }
        const Drawn *start = NULL;
        for (int i = dialog; i < drawn_count && !start; i++)
            if (named(&drawn[i], "Start"))
                start = &drawn[i];
        int left = start ? edge_at(start->left) : 0;
        if (!start || left != 104) {
            fault("start edge", "Start", left, 104);
            view_release(&view);
            return false;
        }
        int top = edge_at(start->top), bottom = edge_at(start->bottom);
        for (int y = top; y < bottom; y++) {
            if (shift < 0)
                memmove(pixel(left - 1, y), pixel(left, y), 20 * sizeof(uint32_t));
            else {
                memmove(pixel(left + 1, y), pixel(left, y), 20 * sizeof(uint32_t));
                *pixel(left, y) = *pixel(left - 1, y);
            }
        }
        quiet = true;
        found = !whole();
        if (!found) {
            quiet = false;
            fault("not found", "start-edge", shift, left);
        }
    }
    if (found) {
        // An undimmed 1-pixel right-edge smoke strip at 150 percent must be caught inward.
        quiet = false;
        if (!draw(150) || !whole()) {
            view_release(&view);
            return false;
        }
        int top = edge_at(drawn[dialog].top);
        for (int y = top; y < frame.height; y++) {
            uint32_t *p = pixel(frame.width - 1, y);
            uint32_t r = ((*p >> 16 & 255) * 255u) / 178u;
            uint32_t g = ((*p >> 8 & 255) * 255u) / 178u;
            uint32_t b = ((*p & 255) * 255u) / 178u;
            if (r > 255u)
                r = 255u;
            if (g > 255u)
                g = 255u;
            if (b > 255u)
                b = 255u;
            *p = (*p & 0xff000000u) | (r << 16) | (g << 8) | b;
        }
        quiet = true;
        found = !whole();
        if (!found) {
            quiet = false;
            fault("not found", "smoke-right-edge", frame.width - 1, top);
        }
    }
    quiet = false;
    view_release(&view);
    return found;
}
int im_main(void) {
    static const int percent[] = {100, 125, 150, 200, 250, 300};
    im_appearance system;
    im_appearance_defaults(&system);
    system.transparency_enabled = false;
    for (int light = 0; light < 2; light++)
        for (int k = 0; k < STATES; k++) {
            scene = states[k];
            if (!prepare())
                return 2;
            appearance(&style, &system, light ? USE_LIGHT : USE_DARK);
            view.reduced = true;
            for (int i = 0; i < 6; i++)
                if (!draw(percent[i]))
                    return 2;
                else
                    whole();
            view_release(&view);
        }
    // So much of each kind was looked at.
    if (faults || seen[TEXTS] < 9600 || seen[EDGES] < 44900 || seen[SYMBOLS] < 1300 || seen[GRIDS] < 12000) {
        fault("seen", "", seen[TEXTS], seen[EDGES]);
        fault("seen", "", seen[SYMBOLS], seen[GRIDS]);
        return 1;
    }
    return planted() ? 0 : 3;
}
