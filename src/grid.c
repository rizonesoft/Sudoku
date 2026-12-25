#include "window.h"
#include <impossible/base.h>

#define DIP(n) ((n) * IM_ONE)

static int pixel(im_fixed n, im_fixed scale) {
    return (int)(((int64_t)n * scale + (int64_t)IM_ONE * IM_ONE / 2) >> 32);
}
// Retain ninths until after scaling. At 144 DPI a box edge can land
// exactly halfway between pixels, even though a third is not representable.
static int64_t edge(im_fixed origin, im_fixed width, int i, bool end, bool separators) {
    int64_t x = (int64_t)origin * 9;
    if (separators && (i == 3 || i == 6))
        return x + (int64_t)width * i + (end ? -9 : 9) * IM_ONE;
    return x + (int64_t)(width + IM_ONE) * i - (end ? 9 * IM_ONE : 0);
}
im_rect grid_cell(im_rect b, int index) {
    int row = index / 9, col = index % 9;
    im_fixed w = b.right - b.left;
    return (im_rect){edge(b.left, w, col, false, false) / 9, edge(b.top, w, row, false, false) / 9,
                     edge(b.left, w, col + 1, true, false) / 9, edge(b.top, w, row + 1, true, false) / 9};
}
im_rect grid_note(im_rect b, int digit, Square c) {
    im_fixed step = (b.right - b.left - DIP(4)) / 3;
    im_fixed x = b.left + DIP(2) + step * ((digit - 1) % 3);
    im_fixed y = b.top + DIP(2) + step * ((digit - 1) / 3);
    const unsigned corners = (1 << 1) | (1 << 3) | (1 << 7) | (1 << 9);
    if (c.tint && digit == 3 && (c.notes & corners) == corners)
        x -= DIP(4);
    return (im_rect){x, y, x + step, y + step};
}

/* Shared half-open edges in device pixels, relative to the client origin. */
static int snap(const View *v, im_fixed origin, int i, bool end) {
    int64_t n = edge(origin, v->grid.right - v->grid.left, i, end, true);
    return (int)((n * v->scale + 9LL * IM_ONE * IM_ONE / 2) / (9LL * IM_ONE * IM_ONE));
}
im_rect grid_focus(const View *v, int index) {
    // The page scrolls by whole pixels, and the edges keep their distances when it does.
    im_fixed offset = v->own_size ? 0 : v->page.offset, x = v->grid.left, y = v->grid.top + offset;
    int row = index / 9, col = index % 9, up = pixel(offset, v->scale);
    return (im_rect){snap(v, x, col, false), snap(v, y, row, false) - up, snap(v, x, col + 1, true),
                     snap(v, y, row + 1, true) - up};
}
int grid_hit(const View *v, int x, int y) {
    int col = -1, row = -1;
    if (page_scrolls(v) && (dip(v, y) < v->page.room.top || dip(v, y) >= v->page.room.bottom))
        return -1;
    for (int i = 0; i < 9; i++) {
        im_rect r = grid_focus(v, i * 10);
        if (x >= r.left && x < r.right)
            col = i;
        if (y >= r.top && y < r.bottom)
            row = i;
    }
    return row < 0 || col < 0 ? -1 : row * 9 + col;
}
static bool peer(int i, int j) {
    return i != j && (i / 9 == j / 9 || i % 9 == j % 9 || (i / 27 == j / 27 && i % 9 / 3 == j % 9 / 3));
}
/* Another square with the digit of this one in its row, column or box, or -1 when none is marked. */
int grid_clash(const View *v, int i) {
    const Position *p = &v->game->board;
    if (v->clashes && p->grid[i] && (!v->game->clues[i] || v->entering))
        for (int j = 0; j < 81; j++)
            if (peer(i, j) && p->grid[j] == p->grid[i])
                return j;
    return -1;
}
static Square describe(const View *v, int i) {
    const Position *p = &v->game->board;
    int sel = p->selected, cur = p->grid[sel], digit = p->grid[i];
    bool fixed = v->game->clues[i] != 0;
    Square c = {.digit = digit,
                .fixed = fixed,
                .notes = p->notes[i],
                .tint = p->colour[i],
                .fill = SQUARE,
                .ink = fixed ? PRIMARY : CYAN,
                .hint = v->hint_cell == i,
                .hover = v->hovered_cell == i && v->hint_cell != i};
    c.bold = c.notes & ((v->same ? 1u << cur : 0) | (1u << v->lock));
    if (v->vacant)
        return c;
    if (v->peers && peer(i, sel))
        c.fill = PEER;
    if (v->same && digit && digit == cur)
        c.fill = MATCH;
    if (grid_clash(v, i) >= 0) {
        c.clash = true;
        c.ink = WARN;
    }
    if (i == sel) {
        c.fill = c.clash ? CLASH_FILL : PICK;
        c.ink = c.clash ? CLASH_TEXT : SELECTED_TEXT;
    }
    return c;
}

void grid_release(Grid *g) {
    if (g->image.pixels) {
        g->image.glyphs = NULL;
        im_glyph_cache_destroy(&g->glyphs);
        g->allocator.free(g->allocator.ctx, g->image.pixels, (size_t)g->image.stride * g->image.height * 4);
    }
    *g = (Grid){0};
}

static uint32_t mix(uint32_t base, uint32_t top) {
    unsigned alpha = top >> 24;
    uint32_t result = (alpha + ((base >> 24) * (255 - alpha) + 127) / 255) << 24;
    for (int shift = 0; shift < 24; shift += 8) {
        unsigned a = base >> shift & 255, b = top >> shift & 255;
        result |= ((a * (255 - alpha) + b * alpha + 127) / 255) << shift;
    }
    return result;
}

static void fill(im_surface *s, int x, int y, int w, int h, uint32_t colour) {
    for (int j = y; j < y + h; ++j) {
        uint32_t *line = s->pixels + (size_t)j * s->stride;
        for (int i = x; i < x + w; ++i)
            line[i] = colour;
    }
}
static void ring(im_surface *s, int inset, int width, uint32_t colour) {
    int w = s->width - 2 * inset, h = s->height - 2 * inset;
    fill(s, inset, inset, w, width, colour);
    fill(s, inset, inset + h - width, w, width, colour);
    fill(s, inset, inset, width, h, colour);
    fill(s, inset + w - width, inset, width, h, colour);
}

/* A square is its own clipped surface, so an edit cannot damage adjacent ink. */
static bool digit(im_surface *s, im_allocator alloc, const im_font *font, int d, im_fixed size, im_fixed cx,
                  im_fixed cy, uint32_t ink) {
    im_font_metrics m = im_font_get_metrics(font);
    im_fixed dx = advance(font, '0' + d, size, false);
    int up = pixel(im_font_scale_units(font, m.ascent, size), IM_ONE);
    int down = pixel(im_font_scale_units(font, -m.descent, size), IM_ONE);
    im_fixed baseline = (cy + DIP(up - down) / 2) / IM_ONE * IM_ONE;
    return im_font_draw_glyph(s, alloc, font, im_font_glyph_index(font, '0' + d), cx - dx / 2, baseline, size,
                              ink);
}
static im_fixed scale(im_fixed n, im_fixed factor) { return (int64_t)n * factor / IM_ONE; }

static bool draw_cell(View *v, int i, Square c, im_allocator alloc) {
    Grid *g = &v->board;
    const uint32_t *col = g->colours;
    im_rect r = grid_focus(v, i), b = grid_cell(v->grid, i);
    im_surface s = g->image;
    int x = r.left - grid_focus(v, 0).left, y = r.top - grid_focus(v, 0).top;
    s.pixels += y * s.stride + x;
    s.width = r.right - r.left;
    s.height = r.bottom - r.top;
    uint32_t bg = col[c.fill];
    if (c.tint && !g->contrast)
        bg = mix(bg, col[TINT_ORANGE + c.tint - 1]);
    fill(&s, 0, 0, s.width, s.height, bg);
    int unit = pixel(IM_ONE, v->scale);
    uint32_t ink = col[c.ink];
    if (g->contrast && c.ink == CYAN)
        ink = col[PRIMARY];
    if (c.hint || c.hover)
        ring(&s, 0, pixel(DIP(c.hint ? 3 : 2), v->scale), g->contrast ? ink : col[c.hint ? ORANGE : CYAN]);
    if (g->contrast && (c.fill == MATCH || c.fill == PEER))
        ring(&s, (c.hover || c.hint) ? pixel(DIP(c.hint ? 4 : 3), v->scale) : unit,
             c.fill == MATCH ? 2 * unit : unit, ink);
    im_fixed width = v->grid.right - v->grid.left;
    // Prefer an empty corner. With all four occupied, leave a gutter
    // beside the top right note without changing its row or column.
    bool left = (c.notes & (1 << 3)) && !(c.notes & (1 << 1));
    bool bottom = (c.notes & (1 << 3)) && !left && (!(c.notes & (1 << 9)) || !(c.notes & (1 << 7)));
    if (bottom)
        left = c.notes & (1 << 9);
    if (c.digit) {
        im_fixed size = scale((int64_t)width * 62 / 1000, v->scale);
        // Without a colour of its own, a number that the person wrote is told from a given one by its weight.
        Face face = !g->contrast ? SEMIBOLD : c.fixed ? BOLD : REGULAR;
        if (!digit(&s, alloc, &v->fonts.face[face], c.digit, size,
                   scale((b.left + b.right) / 2, v->scale) - DIP(r.left),
                   scale((b.top + b.bottom) / 2, v->scale) - DIP(r.top), ink))
            return false;
        if (c.clash) {
            int w = pixel(advance(&v->fonts.face[face], '0' + c.digit, size, true), IM_ONE);
            fill(&s, (s.width - w) / 2, s.height / 2 + pixel(DIP(3) + width * 9 / 418, v->scale), w, 2 * unit,
                 ink);
        }
    } else
        for (int d = 1; d <= 9; d++) {
            if (!(c.notes & (1u << d)))
                continue;
            bool bold = c.bold & (1u << d);
            im_rect note = grid_note(b, d, c);
            if (!digit(&s, alloc, &v->fonts.face[bold ? BOLD : REGULAR], d,
                       scale((int64_t)width * 29 / 1000, v->scale),
                       scale((note.left + note.right) / 2, v->scale) - DIP(r.left),
                       scale((note.top + note.bottom) / 2, v->scale) - DIP(r.top),
                       bold && c.fill != PICK && !g->contrast ? col[ORANGE] : ink))
                return false;
        }
    if (c.tint) {
        int n = pixel(DIP(6), v->scale);
        int mx = left ? unit : s.width - unit - n, my = bottom ? s.height - unit - n : unit;
        uint32_t marker = col[c.fill == PICK || c.fill == CLASH_FILL ? SELECTED_TEXT : PRIMARY];
        for (int j = 0; j < n; j++)
            for (int k = 0; k < n; k++) {
                int dx = 2 * k + 1 - n, dy = 2 * j + 1 - n;
                if (c.tint == 1 ? dx * dx + dy * dy <= n * n : c.tint == 2 ? (dx < 0 ? -dx : dx) <= j : true)
                    s.pixels[(my + j) * s.stride + mx + k] = mix(bg, marker);
            }
    }
    return true;
}

uint64_t grid_look(const View *v, int i) {
    Square c = describe(v, i);
    return (uint64_t)c.fill | (uint64_t)c.ink << 8 | (uint64_t)c.notes << 16 | (uint64_t)c.bold << 32 |
           (uint64_t)c.digit << 48 | (uint64_t)c.tint << 52 | (uint64_t)c.fixed << 56 |
           (uint64_t)c.clash << 57 | (uint64_t)c.hint << 58 | (uint64_t)c.hover << 59;
}
/* The keyboard's ring lies over the squares beside its own. Empty while there is none. */
im_rect grid_ring(const View *v) {
    if (v->game->paused || !v->grid_keyboard || !v->keyboard || !v->active || v->focus_lost)
        return (im_rect){0};
    im_rect r = grid_focus(v, v->game->board.selected);
    int pad = pixel(DIP(3), v->scale);
    return (im_rect){r.left - pad, r.top - pad, r.right + pad, r.bottom + pad};
}

static bool same_square(Square a, Square b) {
    return a.fill == b.fill && a.ink == b.ink && a.digit == b.digit && a.notes == b.notes &&
           a.bold == b.bold && a.tint == b.tint && a.clash == b.clash && a.hint == b.hint &&
           a.hover == b.hover && a.fixed == b.fixed;
}

static void piece_fill(const Piece *p, int x, int y, int n, uint32_t colour) {
    uint32_t *line = piece_line(p, x, y, &n);
    for (int i = 0; i < n; i++)
        line[i] = colour;
}

bool grid_draw(View *v, const Piece *piece, const Style *style, im_allocator alloc) {
    Grid *g = &v->board;
    if (!piece->pixels || piece->width <= 0 || piece->height <= 0 ||
        piece->stride < piece->box.right - piece->box.left || v->scale < IM_ONE || v->scale > 5 * IM_ONE)
        return false;
    im_rect first = grid_focus(v, 0), last = grid_focus(v, 80);
    int left = first.left, top = first.top, w = last.right - left, h = last.bottom - top;
    if (w < 200 || h < 200 || w > 4096 || h > 4096 || left < 0)
        return false;
    int from = 0, to = piece->height; // the lines between the row and the foot
    if (page_scrolls(v)) {
        from = pixel(v->page.room.top, v->scale);
        to = pixel(v->page.room.bottom, v->scale);
    }
    int edge_width = pixel(IM_ONE, v->scale);
    im_rect r = grid_ring(v);
    int gleft = left - edge_width, gtop = top - edge_width;
    int gright = left + w + edge_width, gbottom = top + h + edge_width;
    if (r.right > r.left && r.bottom > r.top && r.left >= 0 && r.right <= piece->width) {
        if (r.left < gleft)
            gleft = r.left;
        if (r.top < gtop)
            gtop = r.top;
        if (r.right > gright)
            gright = r.right;
        if (r.bottom > gbottom)
            gbottom = r.bottom;
    }
    if (piece->box.right <= gleft || piece->box.left >= gright ||
        piece->box.bottom <= gtop || piece->box.top >= gbottom ||
        piece->box.bottom <= from || piece->box.top >= to)
        return true;
    bool contrast = style->palette.theme == IM_CONTRAST;
    if (g->scale != v->scale || g->image.width != w || g->image.height != h) {
        grid_release(g);
        g->allocator = alloc;
        g->image = (im_surface){.premul_alpha = true,
                                .pixels = alloc.alloc(alloc.ctx, (size_t)w * h * 4),
                                .width = w,
                                .height = h,
                                .stride = w,
                                .scale = IM_ONE};
        if (!g->image.pixels || !im_glyph_cache_init(&g->glyphs, alloc, 1024 * 1024)) {
            grid_release(g);
            return false;
        }
        g->image.glyphs = &g->glyphs;
    }
    // Between two pixels the grid has the same size elsewhere, and its lines round to others.
    im_rect edges[9];
    for (int i = 0; i < 9; i++) {
        im_rect r = grid_focus(v, i * 10);
        edges[i] = (im_rect){r.left - left, r.top - top, r.right - left, r.bottom - top};
    }
    bool all = g->scale != v->scale || g->contrast != contrast || memcmp(g->edges, edges, sizeof edges) ||
               memcmp(g->colours, style->colour, sizeof g->colours);
    g->scale = v->scale;
    g->contrast = contrast;
    g->repainted = 0;
    if (all) {
        memcpy(g->edges, edges, sizeof edges);
        memcpy(g->colours, style->colour, sizeof g->colours);
        fill(&g->image, 0, 0, w, h, g->colours[GRID_BASE]);
    }
    for (int i = 0; i < 81; i++) {
        Square c = describe(v, i);
        if (!all && same_square(c, g->cells[i]))
            continue;
        if (!draw_cell(v, i, c, alloc)) {
            grid_release(g);
            return false;
        }
        g->repainted++;
        g->cells[i] = c;
    }
    if (all)
        for (int k = 1; k <= 2; k++) {
            im_rect before = grid_focus(v, (k * 3 - 1) * 10), after = grid_focus(v, k * 30);
            fill(&g->image, before.right - left, 0, after.left - before.right, h, style->colour[BLOCK]);
            fill(&g->image, 0, before.bottom - top, w, after.top - before.bottom, style->colour[BLOCK]);
        }
    int radius = pixel(DIP(8), v->scale);
    for (int j = -edge_width; j < h + edge_width && top + j < to; j++) {
        if (top + j < from)
            continue;
        int dy = j < radius ? radius - j - 1 : j >= h - radius ? j - h + radius : 0;
        int inset = 0, outer = -edge_width;
        while (inset < radius && (radius - inset) * (radius - inset) + dy * dy > radius * radius)
            inset++;
        while (outer < radius &&
               (radius - outer) * (radius - outer) + dy * dy > (radius + edge_width) * (radius + edge_width))
            outer++;
        bool border = j < 0 || j >= h;
        for (int x = outer; x < w - outer; x++) {
            if (!border && x == inset) {
                x = w - inset - 1;
                continue;
            }
            int one = 1;
            uint32_t *p = piece_line(piece, left + x, top + j, &one);
            if (one)
                *p = mix(*p, g->colours[GRID_LINE]);
        }
        int n = w - 2 * inset;
        if (border || n <= 0)
            continue;
        uint32_t *line = piece_line(piece, left + inset, top + j, &n);
        if (n && v->game->paused) // no digit gets into the frame
            piece_fill(piece, left + inset, top + j, w - 2 * inset, style->colour[BASE]);
        else if (n) {
            int x = piece->box.left - left > inset ? piece->box.left - left : inset;
            memcpy(line, g->image.pixels + j * w + x, (size_t)n * sizeof(uint32_t));
        }
    }
    int wide = pixel(DIP(2), v->scale);
    if (r.left >= 0 && r.right <= piece->width)
        for (int y = r.top < from ? from : r.top; y < r.bottom && y < to; y++) {
            bool end = y < r.top + wide || y >= r.bottom - wide;
            piece_fill(piece, r.left, y, end ? r.right - r.left : wide, style->colour[PRIMARY]);
            piece_fill(piece, r.right - wide, y, wide, style->colour[PRIMARY]);
        }
    return true;
}
