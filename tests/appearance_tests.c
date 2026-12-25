#include <impossible/base.h>
#include "style.h"

static void hex(char *out, uint32_t n) {
    for (int i = 7; i >= 0; --i) {
        out[i] = "0123456789abcdef"[n & 15];
        n >>= 4;
    }
}

static bool values(const uint32_t *v, int count) {
    char line[1024];
    for (int i = 0; i < count; ++i) {
        hex(line + 9 * i, v[i]);
        line[9 * i + 8] = ' ';
    }
    line[9 * count - 1] = '\n';
    line[9 * count] = 0;
    return im_print(line);
}

static void *allocate(void *ctx, size_t size) {
    (void)ctx;
    return im_alloc(size);
}
static void *resize(void *ctx, void *ptr, size_t old_size, size_t size) {
    void *next = allocate(ctx, size);
    if (next && ptr) {
        memcpy(next, ptr, old_size < size ? old_size : size);
        im_free(ptr);
    }
    return next;
}
static void release(void *ctx, void *ptr, size_t size) {
    (void)ctx;
    (void)size;
    im_free(ptr);
}

static bool specimen(im_surface *dest, const Style *style, void *context) {
    (void)context;
    static Typeface fonts;
    if (!typeface_init(&fonts))
        return false;
    im_allocator allocator = {allocate, resize, release, NULL};

    for (int i = 0; i < FACE_COUNT; ++i) {
        im_font *font = &fonts.face[i];
        im_fixed x = 10 * IM_ONE;
        for (const char *p = "Sudoku"; *p; ++p) {
            if (!im_font_draw_glyph(dest, allocator, font, im_font_glyph_index(font, *p), x,
                                    (25 + i * 30) * IM_ONE, 18 * IM_ONE, style->colour[PRIMARY]))
                return false;
            x += advance(font, *p, 18 * IM_ONE, false);
        }
    }
    return true;
}

static int metrics(void) {
    static Typeface fonts;
    if (!typeface_init(&fonts))
        return 1;
    if (small.face != REGULAR || body.face != REGULAR || heading.face != SEMIBOLD ||
        dialog_heading.face != SEMIBOLD || small.size != 12 || small.line_height != 16 || body.size != 14 ||
        body.line_height != 20 || heading.size != 18 || heading.line_height != 24 ||
        dialog_heading.size != 20 || dialog_heading.line_height != 28)
        return 2;
    for (int i = 0; i < FACE_COUNT; ++i) {
        im_font *font = &fonts.face[i];
        static const int sizes[] = {11000, 12000, 12122, 14000, 16000, 18000, 20000, 24244, 25916};
        for (unsigned k = 0; k < sizeof(sizes) / sizeof(sizes[0]); ++k) {
            im_fixed size = ((int64_t)sizes[k] * IM_ONE + 500) / 1000;
            uint32_t widths[98] = {size};
            for (int j = 0; j < 97; ++j) {
                int code = j == 95 ? 183 : j == 96 ? 8230 : j + 32;
                widths[j + 1] = advance(font, code, size, false);
                if (!widths[j + 1])
                    return 3;
            }
            for (int d = '1'; d <= '9'; ++d)
                if (advance(font, d, size, true) != advance(font, '0', size, true))
                    return 4;
            if (!values(widths, 98))
                return 5;
        }
    }
    return 0;
}

static bool ground(const Piece *piece, const Style *style, void *context) {
    (void)context;
    surface_draw(piece, style, !im_has_argument(L"--inactive"), !im_has_argument(L"--refused"));
    return true;
}
static bool bare(im_surface *s, const Style *style, void *context) {
    (void)s;
    (void)style;
    (void)context;
    return true;
}
int im_main(void) {
    if (im_has_argument(L"--advances"))
        return metrics();
    im_appearance system;
    im_appearance_defaults(&system);
    Style style;
    appearance(&style, &system, USE_LIGHT);
    if (style.palette.theme != IM_LIGHT)
        return 6;
    uint32_t cyan = style.colour[CYAN];
    system.palette.slot[IM_SLOT_ACCENT] ^= 123;
    appearance(&style, &system, USE_LIGHT);
    if (style.palette.slot[IM_SLOT_ACCENT] != system.palette.slot[IM_SLOT_ACCENT] ||
        style.colour[CYAN] != cyan)
        return 7;
    system.palette.theme = IM_LIGHT;
    appearance(&style, &system, USE_DARK);
    if (style.palette.theme != IM_DARK)
        return 13;
    system.palette.theme = IM_CONTRAST;
    for (int i = 0; i < IM_SLOT_COUNT; ++i)
        system.palette.slot[i] = 0xff000000u + i;
    system.palette.slot[IM_SLOT_COLOR_WINDOW] = 0xff0c2238;
    appearance(&style, &system, USE_LIGHT);
    if (style.palette.theme != IM_CONTRAST ||
        style.colour[PICK] != system.palette.slot[IM_SLOT_COLOR_HIGHLIGHT] ||
        style.colour[DISABLED] != system.palette.slot[IM_SLOT_COLOR_GRAY_TEXT] || style.transparency)
        return 8;
    if (style.colour[CLASH_FILL] != style.colour[PICK] ||
        style.colour[CLASH_TEXT] != style.colour[SELECTED_TEXT] ||
        style.colour[GRID_BASE] != system.palette.slot[IM_SLOT_COLOR_WINDOW_TEXT])
        return 61;
    static const char slots[] = "wwthtbbhwwttwwht tttgwwbbbtttwwwttttw bbstt";
    const char *slot = slots;
    if (style.colour[SELECTED_TEXT] != system.palette.slot[IM_SLOT_COLOR_HIGHLIGHT_TEXT])
        return 55;
    for (int i = 0; i < SELECTED_TEXT; ++i) {
        while (*slot == ' ')
            ++slot;
        if (!*slot)
            return 14;
        int index = *slot == 'w'   ? IM_SLOT_COLOR_WINDOW
                    : *slot == 't' ? IM_SLOT_COLOR_WINDOW_TEXT
                    : *slot == 'g' ? IM_SLOT_COLOR_GRAY_TEXT
                    : *slot == 'h' ? IM_SLOT_COLOR_HIGHLIGHT
                    : *slot == 's' ? IM_SLOT_COLOR_BUTTON_TEXT
                                   : IM_SLOT_COLOR_BUTTON_FACE;
        if (style.colour[i] != system.palette.slot[index])
            return 15 + i;
        ++slot;
    }
    uint32_t test_pixel = 0;
    const Piece dot = {&test_pixel, 1, 1, 1, {0, 0, 1, 1}};
    surface_draw(&dot, &style, true, true);
    if (test_pixel != system.palette.slot[IM_SLOT_COLOR_WINDOW])
        return 56;
    if (!im_has_argument(L"--contrast")) {
        system.palette.theme = IM_DARK;
        appearance(&style, &system, USE_LIGHT);
        if (style.palette.theme != IM_LIGHT || style.colour[CYAN] != cyan)
            return 9;
        system.transparency_enabled = true;
        appearance(&style, &system, USE_LIGHT);
        surface_draw(&dot, &style, true, true);
        if (test_pixel >> 24 != 204)
            return 57;
        surface_draw(&dot, &style, false, true);
        if (test_pixel != style.colour[BASE])
            return 58;
        surface_draw(&dot, &style, true, false);
        if (test_pixel >> 24 != 255 || test_pixel == style.colour[BASE])
            return 59;
        surface_draw(&dot, &style, true, true);
        if (test_pixel >> 24 != 204)
            return 60;
        if (im_has_argument(L"--palette")) {
            for (int i = 0; i < 2; ++i) {
                system.palette.theme = i ? IM_LIGHT : IM_DARK;
                appearance(&style, &system, FOLLOW_WINDOWS);
                static const uint32_t stops[2][3] = {{0xff1f2936, 0xff1b232f, 0xff1a2434},
                                                     {0xffeef4fa, 0xffeaf0f7, 0xffe6eef8}};
                static const im_fixed offset[3] = {0, 36045, 65536};
                for (int j = 0; j < 3; ++j)
                    if (style.background[j].offset != offset[j] || style.background[j].argb != stops[i][j])
                        return 61;
                if (!values(style.colour, ROLE_COUNT))
                    return 10;
            }
            return 0;
        }
        system.palette.theme =
            im_has_argument(L"--light") || im_has_argument(L"--light-mica") ? IM_LIGHT : IM_DARK;
        system.transparency_enabled = im_has_argument(L"--light-mica") || im_has_argument(L"--dark-mica") ||
                                      im_has_argument(L"--refused") || im_has_argument(L"--inactive");
        appearance(&style, &system, FOLLOW_WINDOWS);
    }
    static uint32_t pixels[90 * 132];
    im_surface dst = {.pixels = pixels, .width = 90, .height = 132, .stride = 90, .scale = IM_ONE};
    im_dirty_list all;
    im_dirty_init(&all, 90, 132);
    im_dirty_add(&all, (im_irect){0, 0, 90, 132});
    if (!surface_pieces(&dst, &style, (im_allocator){allocate, resize, release, NULL}, &all, ground,
                        im_has_argument(L"--type") ? specimen : bare, NULL))
        return 12;
    for (int i = 0; i < 132; ++i)
        if (!values(pixels + 90 * i, 90))
            return 11;
    return 0;
}
