#include "window.h"
#include <impossible/text.h>
#include "capture_output.h"
#include <png.h>

static Game game;
static View view;
static uint32_t pixels[450 * 656];

static bool playing(void) {
    const char *board = "009004012821609040030801000003450078007060400450087900000706050010305284390200700";
    uint8_t clues[81];
    for (int i = 0; i < 81; i++)
        clues[i] = board[i] - '0';
    if (game_init(&game, clues) != SOLVE_UNIQUE)
        return false;
    for (int i = 0, blank = 0; i < 81; i++) {
        if (clues[i])
            continue;
        if (!blank || blank == 9 || blank == 13 || i == 41) {
            game.board.selected = i;
            if (game_edit(&game, PLACE, game.answer[i], 0) != CHANGED)
                return false;
        }
        blank++;
    }
    game.board.selected = 41;
    game.elapsed = 158000;
    game.started = 0;
    return view_init(&view, &game);
}

static void decimal(im_text *json, im_fixed n) {
    unsigned hundredths = ((int64_t)n * 100 + IM_ONE / 2) / IM_ONE;
    im_add_number(json, hundredths / 100, 1);
    im_add(json, ".");
    im_add_number(json, hundredths % 100, 2);
}
static void colour(im_text *json, const Style *s, Role role) {
    if (role == ROLE_COUNT) {
        im_add(json, "\"\"");
        return;
    }
    uint32_t value = s->colour[role], a = value >> 24;
    im_add(json, a == 255 ? "\"rgb(" : "\"rgba(");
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
    im_add(json, ")\"");
}
/* Only the renderer's fixed ASCII labels occur in Playing. */
static void record(im_text *json, const Style *style) {
    im_add(json, "{\"playing\":{\"size\":[450,");
    im_add_number(json, view.height, 1);
    im_add(json, "],\"items\":[");
    for (int i = 0; i < view.count; i++) {
        Element *e = &view.nodes[i];
        im_rect r = e->box;
        if (i)
            im_add(json, ",");
        im_add(json, "{\"name\":\"");
        im_add(json, e->name);
        im_add(json, "\",\"box\":[");
        decimal(json, r.left);
        im_add(json, ",");
        decimal(json, r.top);
        im_add(json, ",");
        decimal(json, r.right - r.left);
        im_add(json, ",");
        decimal(json, r.bottom - r.top);
        im_add(json, "],\"radius\":");
        im_add_number(json, e->radius, 1);
        if (e->size) {
            im_add(json, ",\"text\":\"");
            im_add(json, e->name);
            im_add(json, "\",\"type\":[");
            im_add_number(json, e->size, 1);
            im_add(json, e->face == SEMIBOLD ? ",600]" : ",400]");
        }
        im_add(json, ",\"ink\":");
        colour(json, style, e->ink);
        im_add(json, ",\"fill\":");
        colour(json, style, e->fill);
        im_add(json, "}");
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
    if (!playing())
        return false;
    im_appearance system;
    im_appearance_defaults(&system);
    system.transparency_enabled = false;
    system.reduced_animation = true;
    Style style;
    appearance(&style, &system, dark ? USE_DARK : USE_LIGHT);
    view.offset = 0;
    im_surface dest = {.pixels = pixels, .width = 450, .height = 656, .stride = 450, .scale = IM_ONE};
    if (!render(&view, &dest, &style, true, false))
        return false;
    im_image image = {450, 656, 450 * 4, IM_PIXEL_BGRA8, (uint8_t *)pixels, sizeof pixels};
    im_png_alloc alloc = {allocate, release, NULL};
    uint8_t *png = NULL;
    size_t size = 0;
    if (im_png_encode(&image, NULL, &alloc, &png, &size) != IM_IMAGE_OK)
        return false;
    im_text json = {0};
    record(&json, &style);
    bool ok = capture_output(folder, dark, png, size, &json);
    im_free(png);
    im_text_free(&json);
    return ok;
}
/* Only the monitor proof opens a native window. Report its actual paint DPI
   while rendering to the same fixed surface as a headless capture. */
typedef struct {
    const char *folder;
    bool dark, attempted, written;
} Proof;

static void paint(im_window *win, im_canvas *canvas) {
    Proof *proof = win->user;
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
    Proof proof = {.folder = folder, .dark = dark};
    im_window win = {.title = L"Sudoku capture", .width = 240, .height = 160, .paint = paint, .user = &proof};
    return im_window_set_placement(&win, &placement) && im_window_run(&win, true) && proof.written ? 0 : 1;
}

int im_main(void) {
    int count;
    char **args = im_args(&count);
    if (!args)
        return 1;
    const char *state = NULL, *theme = NULL, *folder = NULL, *monitor = NULL;
    for (int i = 1; i + 1 < count; i += 2) {
        if (im_equal(args[i], "--design-state"))
            state = args[i + 1];
        else if (im_equal(args[i], "--theme"))
            theme = args[i + 1];
        else if (im_equal(args[i], "--out"))
            folder = args[i + 1];
        else if (im_equal(args[i], "--monitor"))
            monitor = args[i + 1];
    }
    int status = 2;
    if (count == (monitor ? 9 : 7) && state && theme && folder && *folder && im_equal(state, "playing") &&
        (im_equal(theme, "light") || im_equal(theme, "dark")))
        status = monitor ? monitor_capture(folder, im_equal(theme, "dark"), monitor)
                         : capture(folder, im_equal(theme, "dark"), NULL) ? 0 : 1;
    im_args_free(args);
    return status;
}
