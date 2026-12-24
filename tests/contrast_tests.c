/* Every state of the design in the contrast themes of Windows and in one that a person made: only the colours
   of the theme, in the pairs that belong together, readable, and nothing told by colour alone. */
#include "ink.h"
#include <impossible/text.h>

static Style style;
static im_appearance system;
static const Contrast *theme;
static im_surface frame;
static uint32_t *before; /* the frame that the next one is compared with */
static bool quiet;       /* a planted fault is expected to be found */
static int faults, seen[3];
enum { TEXTS, FLATS, FOCUS };
/* Eight unlike colours, none of them of use to read by. */
static const Contrast own = {"own",    0x102030, 0xe0f0a0, 0x40c0ff, 0x808070,
                             0xc04080, 0xf0fff0, 0x305010, 0xffd0c0};

static bool fault(const char *what, const char *name, unsigned a, unsigned b) {
    if (!quiet && faults++ < 30) {
        im_text t = {0};
        im_add(&t, theme->file);
        im_add(&t, " ");
        im_add(&t, scene);
        im_add(&t, ": ");
        im_add(&t, what);
        im_add(&t, " \"");
        im_add(&t, name);
        im_add(&t, "\" ");
        for (int k = 0; k < 2; k++) {
            uint32_t n = k ? b : a;
            char hex[9] = {0};
            for (int i = 0; i < 8; i++)
                hex[i] = "0123456789abcdef"[n >> (28 - 4 * i) & 15];
            im_add(&t, hex);
            im_add(&t, k ? "\n" : " ");
        }
        im_print(t.data);
        im_text_free(&t);
    }
    return false;
}
static bool draw(void) {
    int w = scaled(450 * IM_ONE, view.scale) / IM_ONE, h = scaled(view.height * IM_ONE, view.scale) / IM_ONE;
    if (w != frame.width || h != frame.height) {
        im_free(frame.pixels);
        im_free(before);
        frame = (im_surface){.width = w, .height = h, .stride = w, .scale = view.scale};
        frame.pixels = im_alloc((size_t)w * h * 4);
        before = im_alloc((size_t)w * h * 4);
    }
    return frame.pixels && before && render(&view, &frame, &style, true, false);
}
static void keep(void) { memcpy(before, frame.pixels, (size_t)frame.width * frame.height * 4); }

/* The relative luminance of WCAG, 0 to 1. The square of a channel is near enough to its power of 2.4 for a
   table of 256, so the power is taken from two roots: x^2.4 = x^2 * (x^0.2)^2. */
static double fifth_root(double x) {
    double r = 1;
    for (int i = 0; i < 60; i++)
        r = (4 * r + x / (r * r * r * r)) / 5;
    return r;
}
static double linear[256];
static double light(uint32_t c) {
    if (linear[255] == 0)
        for (int i = 0; i < 256; i++) {
            double x = i / 255.0, y = (x + 0.055) / 1.055, r = fifth_root(y);
            linear[i] = x <= 0.04045 ? x / 12.92 : y * y * r * r;
        }
    return 0.2126 * linear[c >> 16 & 255] + 0.7152 * linear[c >> 8 & 255] + 0.0722 * linear[c & 255];
}
static double ratio(uint32_t a, uint32_t b) {
    double x = light(a), y = light(b);
    return x > y ? (x + 0.05) / (y + 0.05) : (y + 0.05) / (x + 0.05);
}
static bool near(uint32_t a, uint32_t b, int most) {
    for (int k = 0; k < 24; k += 8) {
        int d = (int)(a >> k & 255) - (int)(b >> k & 255);
        if (d > most || -d > most)
            return false;
    }
    return true;
}
/* Whether Windows means one to be written on the other. Grey stands only on what cannot be used. */
static bool pair(uint32_t back, uint32_t ink, bool idle) {
    const Contrast *t = theme;
    if (idle)
        return (near(back, t->window, 2) || near(back, t->button, 2)) && near(ink, t->grey, 6);
    return (near(back, t->window, 2) && near(ink, t->text, 6)) ||
           (near(back, t->highlight, 2) && near(ink, t->on_highlight, 6)) ||
           (near(back, t->on_highlight, 2) && near(ink, t->highlight, 6)) || // under the pointer
           (near(back, t->button, 2) && near(ink, t->on_button, 6));
}
static bool texts(void) {
    static Line line[LINES];
    int n = lines(line);
    bool ok = n > 4;
    n += grid_lines(line + n);
    for (int i = 0; i < n; i++) {
        Ink got;
        seen[TEXTS]++;
        if (!ink(&frame, &line[i], &got)) {
            ok = fault("no text", line[i].text, 0, 0);
            continue;
        }
        if (!pair(got.back, got.ink, line[i].idle))
            ok = fault(line[i].idle ? "idle pair" : "pair", line[i].text, got.back, got.ink);
        else if (!im_equal(theme->file, "own") && ratio(got.back, got.ink) < (line[i].idle ? 3 : 4.5))
            ok = fault("cannot be read", line[i].text, got.back, got.ink);
    }
    return ok;
}
/* The number of the day at place `i` of the calendar, which the pointer is on. */
static bool day_text(int i) {
    im_rect b = calendar_box(&view.calendar, i);
    int day = calendar_day(&view.calendar, i - 2).day;
    Line l = {.face = REGULAR, .size = grown(&view, 14), .top = b.top, .bottom = b.bottom};
    clock_number(l.text, day, 1);
    im_fixed w = 0;
    for (const char *p = l.text; *p; p++)
        w += text_step(&view.fonts.face[REGULAR], p, l.size, false);
    l.x = (b.left + b.right - w) / 2;
    Ink got;
    if (!ink(&frame, &l, &got))
        return fault("no day", l.text, 0, 0);
    // The strokes of a 1 are thinner than a pixel.
    if (!near(got.back, theme->on_highlight, 2) || !near(got.ink, theme->highlight, 24))
        return fault("pair of a day", l.text, got.back, got.ink);
    return true;
}
/* Wherever nine pixels are alike, or a line of 24, longer than a stroke of a letter, no smoothing is at work:
 * that is a colour of the theme. */
static bool flats(void) {
    const uint32_t all[] = {theme->window,    theme->text,         theme->link,   theme->grey,
                            theme->highlight, theme->on_highlight, theme->button, theme->on_button};
    int w = frame.stride;
    for (int y = 1; y < frame.height - 1; y++)
        for (int x = 1; x < frame.width - 1; x++) {
            const uint32_t *p = frame.pixels + (size_t)y * w + x;
            uint32_t c = *p & 0xffffff;
            bool flat = true, own_colour = false;
            for (int j = -1; j < 2 && flat; j++)
                for (int i = -1; i < 2; i++)
                    flat = flat && (p[j * w + i] & 0xffffff) == c;
            for (int step = 1; step <= w && !flat; step += w - 1) {
                int along = step == 1 ? x : y, n = 1;
                while (n < 24 && along + n < (step == 1 ? frame.width : frame.height) &&
                       (p[(size_t)n * step] & 0xffffff) == c)
                    n++;
                flat = n == 24;
            }
            if (!flat)
                continue;
            seen[FLATS]++;
            for (int i = 0; i < THEME_COLOURS; i++)
                own_colour = own_colour || near(c, all[i], 1);
            if (!own_colour)
                return fault("not of the theme", "", (unsigned)y << 16 | (unsigned)x, c);
        }
    return true;
}
/* A symbol stands out from what is around it as a text does, or as grey text where it cannot be used. */
static bool symbols(void) {
    static Element part[PARTS];
    int n = parts(part);
    bool ok = true;
    for (int i = 0; i < n; i++) {
        const Element *e = &part[i];
        if (!e->icon)
            continue;
        im_rect b = device_box(e->box, view.scale);
        int l = b.left / IM_ONE, t = b.top / IM_ONE, r = b.right / IM_ONE, u = b.bottom / IM_ONE;
        uint32_t back = frame.pixels[(size_t)t * frame.stride + l];
        double most = 1;
        for (int y = t; y < u; y++)
            for (int x = l; x < r; x++) {
                double is = ratio(back, frame.pixels[(size_t)y * frame.stride + x]);
                most = is > most ? is : most;
            }
        if (!im_equal(theme->file, "own") && most < 3)
            ok = fault("symbol", e->name, (unsigned)(most * 100), back);
    }
    return ok;
}
/* How many pixels of a place differ from the frame before by 3 to 1 or more in lightness alone. */
static int unlike(im_rect box) {
    im_rect b = device_box(box, view.scale);
    int n = 0;
    for (int y = b.top / IM_ONE; y < b.bottom / IM_ONE; y++)
        for (int x = b.left / IM_ONE; x < b.right / IM_ONE; x++)
            if (x >= 0 && y >= 0 && x < frame.width && y < frame.height) {
                size_t at = (size_t)y * frame.stride + x;
                n += ratio(before[at], frame.pixels[at]) >= 3;
            }
    return n;
}
static im_rect whole(void) { return (im_rect){0, 0, 450 * IM_ONE, view.height * IM_ONE}; }
static bool changed(const char *what, im_rect box, int least) {
    if (!draw())
        return fault("no frame", what, 0, 0);
    int n = unlike(box);
    return n >= least || fault("seen by colour alone", what, (unsigned)n, (unsigned)least);
}
static bool start(const char *state) {
    view_release(&view);
    scene = state;
    if (!prepare())
        return fault("no state", state, 0, 0);
    view.reduced = true;
    view.active = true;
    return draw();
}
/* Each meaning is switched on and off, and the two frames are compared in grey. */
static bool meanings(void) {
    bool ok = true;
    if (!start("colours-and-lock"))
        return false;
    im_rect cell[81];
    for (int i = 0; i < 81; i++)
        cell[i] = grid_cell(view.grid, i);
    keep();
    int was = game.board.selected;
    game.board.selected = 0;
    ok = changed("chosen square", cell[0], 200) && ok;
    ok = changed("square that was chosen", cell[was], 200) && ok;
    game.board.selected = was;
    draw();
    keep();
    view.hint_cell = 0;
    ok = changed("hint", cell[0], 100) && ok;
    view.hint_cell = -1;
    draw();
    keep();
    view.lock = 0;
    ok = changed("locked digit", whole(), 60) && ok;
    view.lock = 3;
    draw();
    keep();
    view.notes = !view.notes;
    layout(&view);
    ok = changed("notes on", whole(), 60) && ok;
    view.notes = !view.notes;
    layout(&view);
    // Also with the pointer on it, and while it is held.
    for (int held = 0; held < 2; held++) {
        view.hover = TOOL_NOTES;
        view.pressed = held ? TOOL_NOTES : NONE;
        draw();
        keep();
        view.notes = !view.notes;
        im_rect at = {0};
        for (int i = 0; i < view.key_count; i++)
            if (view.keys[i].button == TOOL_NOTES)
                at = view.keys[i].box;
        ok = changed(held ? "notes on, held" : "notes on, under the pointer", at, 200) && ok;
        view.notes = !view.notes;
    }
    view.hover = view.pressed = NONE;
    // The three colours of a square, against none and against each other.
    int empty = 0;
    while (game.board.grid[empty] || game.board.notes[empty] || game.board.colour[empty] || empty == was)
        empty++;
    for (int a = 0; a < 4; a++)
        for (int b = a + 1; b < 4; b++) {
            game.board.colour[empty] = (uint8_t)a;
            draw();
            keep();
            game.board.colour[empty] = (uint8_t)b;
            ok = changed("colours", cell[empty], 4) && ok;
        }
    game.board.colour[empty] = 0;
    // A digit that was given, and the same one written by the player.
    int given = 0;
    while (!game.clues[given] || given == was || game.board.grid[given] == game.board.grid[was])
        given++;
    draw();
    keep();
    uint8_t clue = game.clues[given];
    game.clues[given] = 0;
    ok = changed("given and own digit", cell[given], 12) && ok;
    game.clues[given] = clue;

    if (!start("clash"))
        return false;
    keep();
    int clashing = 0;
    while (clashing < 80 && grid_clash(&view, clashing) < 0)
        clashing++;
    view.clashes = !view.clashes;
    ok = changed("clash", cell[clashing], 12) && ok;
    view.clashes = !view.clashes;
    return ok;
}
/* The focus at each control that takes it, against the same page without it. */
static bool focuses(void) {
    static const char *const pages[] = {"playing", "hint", "clash", "solved", "paused", "own-puzzle"};
    bool ok = true;
    for (int k = 0; k < 6; k++) {
        if (!start(pages[k]))
            return false;
        view.keyboard = true;
        view.focus = NONE;
        draw();
        keep();
        int n = view.count;
        for (int i = 0; i < n; i++) {
            Element e = view.nodes[i];
            if (!e.button || !command_enabled(&view, e.button))
                continue;
            view.focus = e.button;
            im_rect around = {e.box.left - 4 * IM_ONE, e.box.top - 4 * IM_ONE, e.box.right + 4 * IM_ONE,
                              e.box.bottom + 4 * IM_ONE};
            ok = changed(e.name, around, 80) && ok;
            seen[FOCUS]++;
        }
        view.focus = NONE;
    }
    return ok;
}
/* What the pointer rests on, and what it holds down, can be read as well. */
static bool pointed(void) {
    static const char *const pages[] = {"playing", "hint", "solved", "paused"};
    static const Command at[] = {DIFFICULTY, PAUSE,      NEW_GAME,   MORE,      TOOL_UNDO,
                                 TOOL_ERASE, TOOL_NOTES, TOOL_CHECK, TOOL_HINT, DIGIT_1,
                                 SAY_CLOSE,  SAY_NEXT,   RESUME};
    bool ok = true;
    for (int k = 0; k < 4; k++)
        for (size_t i = 0; i < sizeof at / sizeof at[0]; i++)
            for (int held = 0; held < 2; held++) {
                if (!start(pages[k]))
                    return false;
                view.hover = at[i];
                view.pressed = held ? at[i] : NONE;
                layout(&view);
                if (!draw())
                    return false;
                if (!held || at[i] != DIGIT_1) // what is on a held key stands a little nearer to its middle
                    ok = texts() && ok;
                ok = flats() && ok;
            }
    return ok;
}
static bool entries(void) {
    bool ok = true;
    if (!start("more-menu"))
        return false;
    view.menus.menu.hover = view.menus.menu.focus = -1;
    draw();
    keep();
    view.menus.menu.hover = 0;
    ok = draw() && texts() && flats() && ok; // the pointer itself says which one it is
    view.menus.menu.hover = -1;
    view.menus.menu.focus = 1;
    view.menus.menu.keyboard = true;
    ok = changed("chosen entry", view.menus.box, 200) && texts() && ok;
    if (!start("settings"))
        return false;
    keep();
    view.cards.switches[SET_CLASHES].is_on = !view.cards.switches[SET_CLASHES].is_on;
    ok = changed("switch", whole(), 40) && ok;
    // Today, another day that is chosen, and the day under the pointer.
    if (!start("playing"))
        return false;
    Calendar *c = &view.calendar;
    calendar_open(&view);
    draw();
    if (!c->open)
        return fault("no calendar", "", 0, 0);
    keep();
    im_rect all = c->box;
    // It follows a window that gets lower under it.
    int high = view.height;
    view.height = 300;
    draw();
    if (c->box.bottom > view.client_height)
        ok = fault("the calendar stays", "", 0, 0);
    view.height = high;
    draw();
    keep();
    view.day = (Date){2026, 12, 9};
    ok = changed("chosen day", all, 30) && ok;
    view.day = (Date){0};
    draw();
    keep();
    view.day = c->today;
    ok = changed("today, chosen", all, 30) && ok;
    view.day = (Date){0};
    draw();
    keep();
    c->year = 1999;
    ok = changed("year of the calendar",
                 (im_rect){all.left, all.top, all.left + 200 * IM_ONE, all.top + 44 * IM_ONE}, 20) &&
         ok;
    c->year = 2026;
    for (int held = 0; held < 2; held++) { // each day in turn, and the two buttons of the month
        for (int i = 0; i < 44; i++) {
            if (!calendar_enabled(c, i) || (i > 1 && calendar_day(c, i - 2).day == 17))
                continue;
            c->hover = i;
            c->pressed = held ? i : -1;
            ok = draw() && flats() && (i < 2 || day_text(i)) && ok;
        }
    }
    calendar_close(&view);
    return ok;
}
/* A theme that changes while a game is open, and one that ends. */
static bool changes(void) {
    static uint32_t fresh[1400 * 1400];
    Contrast other = own;
    theme = &other;
    if (!start("playing"))
        return false;
    other.highlight = 0x60a0e0;
    use_contrast(&system, &other);
    appearance(&style, &system, USE_DARK);
    if (!draw() || !texts() || !flats())
        return fault("changed theme", "", 0, 0);
    size_t bytes = (size_t)frame.width * frame.height * 4;
    if (bytes > sizeof fresh)
        return false;
    memcpy(fresh, frame.pixels, bytes);
    if (!start("playing") || memcmp(fresh, frame.pixels, bytes))
        return fault("not as a new window", "changed", 0, 0);
    // The kept theme stands again, whatever Windows had before.
    for (int light = 0; light < 2; light++) {
        im_appearance plain;
        im_appearance_defaults(&plain);
        appearance(&style, &plain, light ? USE_LIGHT : USE_DARK);
        draw();
        memcpy(fresh, frame.pixels, bytes);
        if (!start("playing") || memcmp(fresh, frame.pixels, bytes))
            return fault("not as a new window", "left", (unsigned)light, 0);
        bool ends = style.palette.theme == (light ? IM_LIGHT : IM_DARK);
        quiet = true;
        ends = ends && !flats();
        quiet = false;
        if (!ends)
            return fault("still in contrast", "", (unsigned)light, 0);
        use_contrast(&system, &other);
        appearance(&style, &system, USE_DARK);
        draw();
    }
    return true;
}
/* Each role in turn with a colour of its own, where the page shows it, has to be found. */
static bool planted(void) {
    static const Role roles[] = {PRIMARY,       SECONDARY, BASE,  SQUARE,   PICK,
                                 SELECTED_TEXT, CARD,      BLOCK, GRID_BASE};
    theme = &themes[1];
    use_contrast(&system, theme);
    for (size_t i = 0; i < sizeof roles / sizeof roles[0]; i++) {
        appearance(&style, &system, USE_DARK);
        if (!start(roles[i] == CARD ? "clash" : "playing") || !texts() || !flats())
            return fault("before the fault", "", (unsigned)i, 0);
        style.colour[roles[i]] = 0xff705030;
        if (!draw())
            return false;
        quiet = true;
        bool found = !flats();
        found = !texts() || found;
        quiet = false;
        if (!found)
            return fault("not found", "planted", (unsigned)i, (unsigned)roles[i]);
    }
    return true;
}
static bool state(void) {
    bool ok = texts();
    ok = flats() && ok;
    return symbols() && ok;
}
int im_main(void) {
    im_appearance_defaults(&system);
    for (int k = 0; k <= THEMES; k++) {
        theme = k < THEMES ? &themes[k] : &own;
        use_contrast(&system, theme);
        appearance(&style, &system, k & 1 ? USE_LIGHT : USE_DARK);
        for (int i = 0; i < STATES; i++) {
            if (!start(states[i]))
                return 2;
            state();
        }
        meanings();
        focuses();
        pointed();
        entries();
    }
    changes();
    planted();
    if (faults || seen[TEXTS] < 3000 || seen[FOCUS] < 120) {
        fault("seen", "texts, focus", (unsigned)seen[TEXTS], (unsigned)seen[FOCUS]);
        return 1;
    }
    return 0;
}
