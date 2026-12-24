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
/* How far two pixels are apart, in the channel where they are furthest. */
static int apart(int x, int y, int x2, int y2) {
    int most = 0;
    if (x < 0 || y < 0 || x2 < 0 || y2 < 0 || x >= frame.width || x2 >= frame.width || y >= frame.height ||
        y2 >= frame.height)
        return 0;
    for (int shift = 0; shift < 24; shift += 8) {
        int d = (int)(*pixel(x, y) >> shift & 255) - (int)(*pixel(x2, y2) >> shift & 255);
        d = d < 0 ? -d : d;
        most = d > most ? d : most;
    }
    return most;
}
/* An edge is a step from one pixel to the next. A half covered pixel beside it makes two steps of it. */
static bool sharp(const char *name, int x, int y, int dx, int dy) {
    if (im_equal(name, "fly") || im_equal(name, "dlg") || im_equal(name, "top")) { // a line stands around it
        int wide = at(IM_ONE), along = apart(x - dx, y - dy, x - wide * dx, y - wide * dy);
        int beside =
            apart(x - (wide + 1) * dx, y - (wide + 1) * dy, x - (wide + 2) * dx, y - (wide + 2) * dy);
        seen[EDGES]++;
        return (along <= 4 && beside <= 8) || fault("line around", name, along, beside);
    }
    int step = apart(x - dx, y - dy, x, y), before = apart(x - 2 * dx, y - 2 * dy, x - dx, y - dy);
    seen[EDGES]++;
    return before * 3 <= step * 2 + 6 || fault("edge", name, step, before);
}
static bool edges(const Element *part, int n) {
    bool ok = true;
    for (int i = 0; i < n; i++) {
        const Element *e = &part[i];
        int l = at(e->box.left), t = at(e->box.top), r = at(e->box.right), b = at(e->box.bottom);
        if (e->fill == ROLE_COUNT || e->fill == SMOKE || r - l < 8)
            continue;
        if (b <= t)
            ok = fault("no height", e->name, t, b);
        int x = l + (r - l) / 2, y = t + (b - t) / 2;
        ok = sharp(e->name, x, t, 0, 1) && ok;
        if (e->button < DIGIT_1 || e->button > DIGIT_9) // a key has its shadow there
            ok = sharp(e->name, x, b - 1, 0, -1) && ok;
        else if (apart(x, b - 1, x, b) < 4)
            ok = fault("no lower edge", e->name, x, b);
        if (b - t < 8)
            continue; // its ends are round
        ok = sharp(e->name, l, y, 1, 0) && ok;
        ok = sharp(e->name, r - 1, y, -1, 0) && ok;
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
/* Where a square of the grid begins or ends, from its ninths: 1 between two squares, 2 at a box. */
static int grid_edge(im_fixed origin, int i, bool end) {
    int64_t n =
        9LL * origin + (int64_t)(view.grid.right - view.grid.left + IM_ONE) * i - (end ? 9LL * IM_ONE : 0);
    if (i == 3 || i == 6)
        n += (end ? -9LL : 9LL) * IM_ONE - (end ? (int64_t)IM_ONE * i - 9LL * IM_ONE : (int64_t)IM_ONE * i);
    double exact = n / 9.0 / 65536 * (view.scale / 65536.0);
    int whole = (int)exact;
    return exact - whole >= 0.5 - 1e-6 ? whole + 1 : whole;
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
    bool ok = page > 4;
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
static bool whole(void) {
    int n = parts(part);
    bool ok = edges(part, n);
    ok = symbols(part, n) && ok;
    ok = grid() && ok;
    return texts() && ok;
}
static int64_t gap(int64_t a, int64_t b) { return a > b ? a - b : b - a; }
/* The state at this scale has the parts that it has at 100 percent, where the drawing has proved them, at the
   same places: never those of the scale before, or small steps would add up. A window of whole pixels can be
   a part of one larger, and what stands in its middle goes with it by so much and no more. */
static bool same_parts(bool first) {
    static struct {
        im_rect box, caption;
        Command button;
        char name[24];
    } was[PARTS];
    static int count;
    int n = parts(part);
    if (!first && n != count)
        return fault("parts", "", n, count);
    count = n;
    int64_t stray = 655 + gap(view.client_width, 450 * IM_ONE) + gap(view.client_height, DIP(view.height));
    for (int i = 0; i < n; i++) {
        const int32_t *a = (const int32_t *)&was[i].box, *b = (const int32_t *)&part[i].box;
        for (int k = 0; k < 4 && !first; k++)
            if (gap(a[k], b[k]) > stray)
                return fault("moved", part[i].name, a[k] / 655, b[k] / 655);
        if (!first && was[i].button != part[i].button)
            return fault("another part", part[i].name, i, 0);
        if (first) {
            was[i].box = part[i].box;
            was[i].button = part[i].button;
        }
    }
    return true;
}
/* What has to be found. */
static bool planted(void) {
    scene = states[0];
    if (!prepare())
        return false;
    view.reduced = true;
    bool found = true;
    for (int which = 0; which < 6 && found; which++) {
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
        } else { // half a pixel beside a key
            const Element *e = view.keys;
            while (e->button != DIGIT_9)
                e++;
            int x = at(e->box.left);
            for (int y = at(e->box.top); y < at(e->box.bottom); y++) {
                uint32_t a = *pixel(x - 2, y), c = *pixel(x, y);
                *pixel(x - 1, y) = 0xff000000 | ((a >> 1 & 0x7f7f7f) + (c >> 1 & 0x7f7f7f));
            }
        }
        found = !whole();
        if (!found) {
            quiet = false;
            fault("not found", "planted", which, 0);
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
                else {
                    same_parts(!i);
                    whole();
                }
            view_release(&view);
        }
    // So much of each kind was looked at.
    if (faults || seen[TEXTS] < 9600 || seen[EDGES] < 6000 || seen[SYMBOLS] < 1300 || seen[GRIDS] < 12000) {
        fault("seen", "", seen[TEXTS], seen[EDGES]);
        fault("seen", "", seen[SYMBOLS], seen[GRIDS]);
        return 1;
    }
    return planted() ? 0 : 3;
}
