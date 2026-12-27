#include "accessible.h"
#include "states.h"
#include <impossible/text.h>
#include "capture_output.h"
#include <png.h>

/* The window that is drawn: the page's own, or one of --size, moved down by so much. */
static int wide = 450, high, down, percent;
static uint32_t *pixels;
// A flat dark window lets the probe distinguish the button fill from the
// background and disabled ink from bright labels and symbols.
static int painted_tool(int j) {
    Element *button = &view.keys[2 * j];
    int left = button->box.left / IM_ONE, right = button->box.right / IM_ONE;
    int top = button->box.top / IM_ONE;
    bool filled = pixels[(top + 6) * 450 + left + 6] != pixels[top * 450];
    int peak[2] = {0};
    for (int y = 5; y < 48; y++)
        for (int x = left + 4; x < right - 4; x++) {
            uint32_t px = pixels[(top + y) * 450 + x];
            for (int shift = 0; shift <= 16; shift += 8) {
                int value = (px >> shift) & 255;
                if (value > peak[y >= 28])
                    peak[y >= 28] = value;
            }
        }
    if (peak[0] < 65 || peak[1] < 65 || (peak[0] >= 170) != (peak[1] >= 170))
        return -1;
    return (peak[0] >= 170) + 2 * key_enabled(&view, button->button) + 4 * filled;
}

static bool tool_states(void) {
    if (!(pixels = im_alloc(450 * 800 * sizeof *pixels)))
        return false;
    im_text rows = {0};
    im_appearance system;
    im_appearance_defaults(&system);
    Style style;
    appearance(&style, &system, USE_DARK);
    im_surface dest = {.pixels = pixels, .width = 450, .stride = 450, .scale = IM_ONE};
    for (unsigned i = 0; i < 8; i++) { // a menu or a dialog stands over the tools in the others
        scene = states[i];
        if (!prepare())
            return false;
        dest.height = view.height;
        if (!render(&view, &dest, &style, false, false))
            return false;
        im_add(&rows, scene);
        for (int j = 0; j < 6; j++) {
            int bits = painted_tool(j);
            if (bits < 0)
                return false;
            im_add(&rows, " ");
            im_add_number(&rows, bits, 1);
        }
        im_add(&rows, "\n");
        if (i == 0) {
            view.notes = true;
            if (!render(&view, &dest, &style, false, false) || painted_tool(3) != 7)
                return false;
        }
        view_release(&view);
    }
    bool ok = !rows.failed && im_print(rows.data);
    im_text_free(&rows);
    return ok;
}

static void decimal(im_text *json, im_fixed n) {
    unsigned hundredths = ((int64_t)n * 100 + IM_ONE / 2) / IM_ONE;
    im_add_number(json, hundredths / 100, 1);
    im_add(json, ".");
    im_add_number(json, hundredths % 100, 2);
}
static void rgba(im_text *json, uint32_t value) {
    uint32_t a = value >> 24;
    im_add(json, a == 255 ? "rgb(" : "rgba(");
    for (int i = 16; i >= 0; i -= 8) {
        im_add_number(json, (value >> i) & 255, 1);
        if (i)
            im_add(json, ", ");
    }
    if (a != 255) {
        im_add(json, ", 0.");
        for (unsigned digits = 1, scale = 10; digits <= 3; digits++, scale *= 10) {
            unsigned n = (a * scale + 127) / 255;
            if ((n * 255 + scale / 2) / scale == a) {
                im_add_number(json, n, digits);
                break;
            }
        }
    }
    im_add(json, ")");
}
static void colour(im_text *j, const Style *s, Role role) {
    im_add(j, "\"");
    if (role != ROLE_COUNT)
        rgba(j, s->colour[role]);
    im_add(j, "\"");
}
static void bounds(im_text *json, im_rect r) {
    im_add(json, "\",\"box\":[");
    decimal(json, r.left);
    im_add(json, ",");
    decimal(json, r.top);
    im_add(json, ",");
    decimal(json, r.right - r.left);
    im_add(json, ",");
    decimal(json, r.bottom - r.top);
}
static void background(im_text *json, const Style *s, Role role, int tint) {
    if (tint) {
        im_add(json, "\"linear-gradient(");
        rgba(json, s->colour[TINT_ORANGE + tint - 1]);
        im_add(json, ", ");
        rgba(json, s->colour[TINT_ORANGE + tint - 1]);
        im_add(json, ")\"");
    } else if ((role == PEER || role == MATCH) && s->palette.theme == IM_DARK) {
        // CSS serializes color-mix in normalized sRGB with six decimal places.
        int weight = role == PEER ? 13 : 34;
        im_add(json, "\"color(srgb");
        for (int shift = 16; shift >= 0; shift -= 8) {
            unsigned a = s->colour[PICK] >> shift & 255, b = s->colour[SQUARE] >> shift & 255;
            int channel = (a * weight + b * (100 - weight));
            im_add(json, " 0.");
            im_add_number(json, ((int64_t)channel * 1000000 + 12750) / 25500, 6);
        }
        im_add(json, ")\"");
    } else
        colour(json, s, role);
}
static void grid_item(im_text *j, const Style *s, int index, int note) {
    im_add(j, ",{\"name\":\"");
    im_rect r = view.grid;
    Role ink = PRIMARY, fill = GRID_BASE;
    int value = 0, weight = 600, tint = 0;
    if (index < 0)
        im_add(j, "Sudoku grid");
    else {
        Square c = view.board.cells[index];
        r = grid_cell(r, index);
        ink = c.ink;
        if (note) {
            r = grid_note(r, note, c);
            value = note;
            im_add_number(j, note, 1);
            fill = ROLE_COUNT;
            weight = c.bold & (1u << note) ? 700 : 400;
            if (weight == 700 && c.fill != PICK)
                ink = ORANGE;
        } else {
            fill = c.fill;
            value = c.digit;
            tint = c.tint;
            im_add(j, "Row ");
            im_add_number(j, index / 9 + 1, 1);
            im_add(j, ", column ");
            im_add_number(j, index % 9 + 1, 1);
            if (c.digit) {
                im_add(j, ", ");
                im_add_number(j, value, 1);
                if (c.fixed)
                    im_add(j, ", fixed");
            } else if (c.notes) {
                const char *sep = ", notes ";
                for (int d = 1; d <= 9; d++)
                    if (c.notes & (1u << d)) {
                        im_add(j, sep);
                        im_add_number(j, d, 1);
                        sep = ", ";
                    }
            } else
                im_add(j, ", empty");
        }
    }
    bounds(j, r);
    im_add(j, index < 0 ? "],\"radius\":8" : "],\"radius\":0");
    if (value) {
        im_add(j, ",\"text\":\"");
        im_add_number(j, value, 1);
        im_add(j, "\",\"type\":[");
        unsigned size = (view.grid.right - view.grid.left) / IM_ONE * (note ? 29 : 62);
        im_add_number(j, size / 1000, 1);
        im_add(j, ".");
        im_add_number(j, size % 1000, 3);
        im_add(j, ",");
        im_add_number(j, weight, 1);
        im_add(j, "]");
    }
    im_add(j, ",\"ink\":");
    colour(j, s, ink);
    im_add(j, ",\"fill\":");
    background(j, s, fill, tint);
    im_add(j, "}");
}
static void item(im_text *json, const Style *style, const Element *e) {
    im_add(json, "{\"name\":\"");
    im_add(json, e->name);
    bounds(json, e->box);
    im_add(json, "],\"radius\":");
    im_add_number(json, e->radius, 1);
    if (e->size || e->digit_size) {
        im_add(json, ",\"text\":\"");
        im_add(json, e->name);
        im_add(json, "\",\"type\":[");
        if (e->digit_size) {
            unsigned size = ((int64_t)e->digit_size * 1000 + IM_ONE / 2) / IM_ONE;
            im_add_number(json, size / 1000, 1);
            im_add(json, ".");
            im_add_number(json, size % 1000, 3);
        } else
            im_add_number(json, e->size, 1);
        im_add(json, e->face == BOLD ? ",700]" : e->face == SEMIBOLD ? ",600]" : ",400]");
    }
    im_add(json, ",\"ink\":");
    colour(json, style, e->ink);
    im_add(json, ",\"fill\":");
    if (e->fill == ACTION_TOP) {
        im_add(json, "\"linear-gradient(");
        rgba(json, style->colour[ACTION_TOP]);
        im_add(json, ", ");
        rgba(json, style->colour[ACTION_BOTTOM]);
        im_add(json, ")\"");
    } else
        colour(json, style, e->fill);
    im_add(json, "}");
}
static void record(im_text *json, const Style *style) {
    im_add(json, "{\"");
    im_add(json, scene);
    im_add(json, "\":{\"size\":[");
    im_add_number(json, wide, 1);
    im_add(json, ",");
    im_add_number(json, high, 1);
    im_add(json, "],\"items\":[{\"name\":\"win");
    bounds(json, (im_rect){0, 0, wide * IM_ONE, high * IM_ONE});
    im_add(json, "],\"radius\":0,\"ink\":");
    colour(json, style, PRIMARY);
    im_add(json, ",\"fill\":\"linear-gradient(160deg, ");
    for (int i = 0; i < 3; i++) {
        rgba(json, style->background[i].argb);
        im_add(json, i == 0 ? ", " : i == 1 ? " 55%, " : ")\"},");
    }
    const im_title_bar *bar = &view.caption;
    im_add(json, "{\"name\":\"");
    im_add(json, bar->options.title);
    bounds(json, bar->layout.parts[IM_TITLE_TEXT]);
    im_add(json, "],\"text\":\"");
    im_add(json, bar->options.title);
    im_add(json, "\",\"type\":[");
    im_add_number(json, bar->options.caption.font_size / IM_ONE, 1);
    im_add(json, ",400],\"radius\":0,\"ink\":");
    colour(json, style, PRIMARY);
    im_add(json, ",\"fill\":\"\"},");
    for (int i = 0; i < view.count + view.key_count; i++) {
        if (i)
            im_add(json, ",");
        item(json, style, element(&view, i));
    }
    grid_item(json, style, -1, 0);
    for (int i = 0; i < 81; i++) {
        grid_item(json, style, i, 0);
        for (int d = 1; d <= 9; d++)
            if (view.board.cells[i].notes & (1u << d))
                grid_item(json, style, i, d);
    }
    Element over[1 + MENU_NODES + 1 + QUESTION_NODES];
    int n = 0;
    if (game.paused)
        over[n++] =
            (Element){.name = "veil", .box = view.grid, .radius = 8, .size = 0, .ink = PRIMARY, .fill = BASE};
    n += menu_elements(&view, over + n);
    n += question_elements(&view, over + n);
    for (int i = 0; i < n; i++) {
        im_add(json, ",");
        item(json, style, &over[i]);
    }
    im_add(json, "]}}");
}
static void *allocate(void *ctx, size_t size) {
    (void)ctx;
    return im_alloc(size);
}
static void release(void *ctx, void *ptr, size_t size) {
    (void)ctx;
    (void)size;
    im_free(ptr);
}

/* What a screen reader is given of each state, a line for each element. */
static bool accessible_states(void) {
    static Accessible reader;
    im_text rows = {0};
    for (unsigned i = 0; i < DESIGNED; i++) {
        scene = states[i];
        if (!prepare())
            return false;
        view.client_height = view.height * IM_ONE; // as the window that shows it
        reader = (Accessible){.view = &view};
        const Page *page = accessible_page(&reader);
        if (page->full)
            return false;
        for (int k = 0; k < page->count; k++) {
            const Part *p = &page->parts[k];
            im_add(&rows, "{\"state\":\"");
            im_add(&rows, scene);
            const char *const names[] = {"name", "value", "help", "shortcut"};
            const char *const texts[] = {p->name, p->value, p->help, p->shortcut};
            for (int n = 0; n < 4; n++) {
                im_add(&rows, "\",\"");
                im_add(&rows, names[n]);
                im_add(&rows, "\":\"");
                im_add(&rows, texts[n] ? texts[n] : "");
            }
            bounds(&rows, p->box);
            im_add(&rows, "]");
            const char *const keys[] = {"parent", "role",     "states", "patterns", "on",
                                        "open",   "selected", "fixed",  "focus"};
            const unsigned numbers[] = {p->parent + 1, p->role,     p->states, p->patterns,     p->on,
                                        p->open,       p->selected, p->fixed,  k == page->focus};
            for (int n = 0; n < 9; n++) {
                im_add(&rows, ",\"");
                im_add(&rows, keys[n]);
                im_add(&rows, "\":");
                im_add_number(&rows, numbers[n], 1);
            }
            im_add(&rows, "}\n");
        }
        view_release(&view);
    }
    bool ok = !rows.failed && im_print(rows.data);
    im_text_free(&rows);
    return ok;
}
/* The picture alone, in a folder that is there: what the SDK's kit for the pages of a program asks for. */
static bool capture_picture(const char *folder, const char *scene, bool dark, const void *png, size_t size) {
    im_text path = {0};
    im_add(&path, folder);
    im_add(&path, "\\");
    im_add(&path, scene);
    im_add(&path, dark ? "-dark.png" : "-light.png");
    bool ok = !path.failed && im_write(path.data, png, size, false, "page") == IM_OK;
    im_text_free(&path);
    return ok;
}
static bool capture(const char *folder, bool dark, const im_canvas *host) {
    if (host) {
        im_text dpi = {0};
        im_add_number(&dpi, (unsigned)(host->scale * 96 + 0.5f), 1);
        im_add(&dpi, "\n");
        bool reported = !dpi.failed && im_print(dpi.data);
        im_text_free(&dpi);
        if (!reported)
            return false;
    }
    if (!prepare())
        return false;
    bool page = percent;
    if (!page)
        percent = 100;
    im_appearance system;
    im_appearance_defaults(&system);
    system.transparency_enabled = false;
    system.reduced_animation = true;
    Style style;
    appearance(&style, &system, dark ? USE_DARK : USE_LIGHT);
    if (high)
        view.own_size = false;
    else
        high = view.height;
    int across = wide * percent / 100, tall = high * percent / 100;
    size_t bytes = (size_t)across * tall * 4;
    pixels = im_alloc(bytes);
    im_surface dest = {
        .pixels = pixels, .width = across, .height = tall, .stride = across, .scale = IM_ONE * percent / 100};
    if (!pixels || !render(&view, &dest, &style, true, false))
        return false;
    view.page.offset = down * IM_ONE;
    if (down && !render(&view, &dest, &style, true, false))
        return false;
    im_image image = {across, tall, across * 4, IM_PIXEL_BGRA8, (uint8_t *)pixels, bytes};
    im_png_alloc alloc = {allocate, release, NULL};
    uint8_t *png = NULL;
    size_t size = 0;
    if (im_png_encode(&image, NULL, &alloc, &png, &size) != IM_IMAGE_OK)
        return false;
    im_text json = {0};
    if (!page)
        record(&json, &style);
    bool ok = page ? capture_picture(folder, scene, dark, png, size)
                   : capture_output(folder, scene, dark, png, size, &json);
    im_free(png);
    im_free(pixels);
    im_text_free(&json);
    return ok;
}
/* Only the monitor proof opens a native window. Report its actual paint DPI
   while rendering to the same fixed surface as a headless capture. */
typedef struct {
    const char *folder;
    bool dark, attempted, written;
} Shot;

static void paint(im_window *win, im_canvas *canvas) {
    Shot *proof = win->user;
    if (!proof->attempted) {
        proof->attempted = true;
        proof->written = capture(proof->folder, proof->dark, canvas);
    }
}

static bool coordinate(const char **text, int *result) {
    const char *p = *text;
    bool negative = *p == '-';
    if (negative)
        p++;
    if (*p < '0' || *p > '9')
        return false;
    int n = 0;
    while (*p >= '0' && *p <= '9') {
        n = 10 * n + (*p++ - '0');
        if (n > 32767)
            return false;
    }
    *result = negative ? -n : n;
    *text = p;
    return true;
}

static int monitor_capture(const char *folder, bool dark, const char *pos) {
    im_window_placement placement = {.width = 320, .height = 240, .state = IM_WINDOW_NORMAL};
    if (!coordinate(&pos, &placement.left) || *pos++ != ',' || !coordinate(&pos, &placement.top) || *pos)
        return 2;
    Shot proof = {.folder = folder, .dark = dark};
    im_window win = {.title = L"Sudoku capture", .width = 240, .height = 160, .paint = paint, .user = &proof};
    return im_window_set_placement(&win, &placement) && im_window_run(&win, true) && proof.written ? 0 : 1;
}

int im_main(void) {
    int count;
    char **args = im_args(&count);
    if (!args)
        return 1;
    if (count == 2 && im_equal(args[1], "--tool-states")) {
        im_args_free(args);
        return tool_states() ? 0 : 1;
    }
    if (count == 2 && im_equal(args[1], "--accessible")) {
        im_args_free(args);
        return accessible_states() ? 0 : 1;
    }
    const char *state = NULL, *theme = NULL, *folder = NULL, *monitor = NULL, *size = NULL, *scale = NULL;
    for (int i = 1; i + 1 < count; i += 2) {
        if (im_equal(args[i], "--design-state"))
            state = args[i + 1];
        else if (im_equal(args[i], "--theme"))
            theme = args[i + 1];
        else if (im_equal(args[i], "--out"))
            folder = args[i + 1];
        else if (im_equal(args[i], "--monitor"))
            monitor = args[i + 1];
        else if (im_equal(args[i], "--size"))
            size = args[i + 1];
        else if (im_equal(args[i], "--scale"))
            scale = args[i + 1];
    }
    int status = 2;
    // "320x480", or "320x480+100" for a page that is scrolled by 100
    const char *rest = size;
    if (size &&
        (!coordinate(&rest, &wide) || *rest++ != 'x' || !coordinate(&rest, &high) || wide < LEAST_SIZE ||
         high < 312 || (*rest == '+' && (rest++, !coordinate(&rest, &down))) || *rest)) {
        im_args_free(args);
        return 2;
    }
    rest = scale;
    if (scale && (!coordinate(&rest, &percent) || *rest || percent < 100 || percent > 400)) {
        im_args_free(args);
        return 2;
    }
    scene = state;
    bool known = false;
    for (int i = 0; i < STATES && state; i++)
        known = known || im_equal(state, states[i]);
    if (count == 7 + (monitor ? 2 : 0) + (size ? 2 : 0) + (scale ? 2 : 0) && state && theme && folder &&
        *folder && known && (im_equal(theme, "light") || im_equal(theme, "dark")))
        status = monitor ? monitor_capture(folder, im_equal(theme, "dark"), monitor)
                 : capture(folder, im_equal(theme, "dark"), NULL) ? 0
                                                                  : 1;
    im_args_free(args);
    return status;
}
