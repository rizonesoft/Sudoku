#include "style.h"
#include <layer.h>
#include <impossible/base.h>

uint32_t *piece_line(const Piece *p, int x, int y, int *n) {
    int end = x + *n < p->box.right ? x + *n : p->box.right;
    x = x > p->box.left ? x : p->box.left;
    *n = y >= p->box.top && y < p->box.bottom && end > x ? end - x : 0;
    return *n ? p->pixels + (size_t)(y - p->box.top) * p->stride + (x - p->box.left) : NULL;
}

void surface_draw(const Piece *piece, const Style *style, bool active, bool mica) {
    int w = piece->width, h = piece->height;
    if (w <= 0 || h <= 0 || !piece->pixels || piece->stride < piece->box.right - piece->box.left)
        return;
    bool flat = !active || style->palette.theme == IM_CONTRAST;
    unsigned alpha = !flat && mica && style->transparency ? 204 : 255;

    /* Project pixel centres onto the CSS 160 degree axis. The SDK samples
       the shallow gradient once per ramp entry instead of once per pixel. */
    const int dx = 22415, dy = 61584;
    int64_t length = (int64_t)w * dx + (int64_t)h * dy;
    im_linear_gradient grad = {
        0, 0, IM_ONE, 0, IM_MAPPING_ABSOLUTE, IM_SPREAD_PAD, IM_GRAD_SPACE_SRGB, style->background, 3};
    uint32_t ramp[257];
    for (int i = 0; i <= 256; ++i) {
        uint32_t rgb = flat ? style->colour[BASE]
                            : im_linear_gradient_eval(&grad, (im_rect){0}, IM_ONE, (int64_t)i << 22, 0);
        unsigned r = (((rgb >> 16) & 255) * alpha + 127) / 255;
        unsigned g = (((rgb >> 8) & 255) * alpha + 127) / 255;
        unsigned b = ((rgb & 255) * alpha + 127) / 255;
        ramp[i] = (alpha << 24) | (r << 16) | (g << 8) | b;
    }
    for (int y = piece->box.top; y < piece->box.bottom; ++y) {
        int n = w;
        uint32_t *line = piece_line(piece, 0, y, &n);
        int64_t pos =
            ((int64_t)y * dy * 2 + dy + dx) * 128 + length / 2 + (int64_t)piece->box.left * dx * 256;
        for (int x = 0; x < n; ++x, pos += dx * 256)
            line[x] = ramp[pos / length];
    }
}

static size_t area(im_irect r) { return (size_t)(r.right - r.left) * (size_t)(r.bottom - r.top); }
/* Between a piece, whose lines follow each other in `pixels`, and its place in the window. */
static void copy_out(im_surface *dest, im_irect r, const uint32_t *pixels) {
    int w = r.right - r.left;
    for (int y = r.top; y < r.bottom; y++, pixels += w)
        memcpy(dest->pixels + (size_t)y * dest->stride + r.left, pixels, (size_t)w * sizeof *pixels);
}
static bool one_piece(im_surface *dest, const Style *style, im_allocator alloc, im_irect r, Under *under,
                      Draw *draw, void *context, uint32_t *keep) {
    im_layer_ctx layers;
    if (!im_layer_init(&layers, dest, alloc, area(r) * sizeof(uint32_t)))
        return false;
    im_rect bounds = {r.left * IM_ONE, r.top * IM_ONE, r.right * IM_ONE, r.bottom * IM_ONE};
    bool ok = im_layer_push(&layers, bounds, 255, false, (im_radii){0}) == IM_LAYER_OK;
    if (ok) {
        Piece piece = {layers.frames[0].pixels, r.right - r.left, dest->width, dest->height, r};
        ok = under(&piece, style, context) && draw(dest, style, context) && layers.frame_count == 1;
        if (ok && keep)
            memcpy(keep, piece.pixels, area(r) * sizeof *keep);
        else if (ok)
            copy_out(dest, r, piece.pixels);
    }
    im_layer_destroy(&layers);
    return ok;
}
bool surface_pieces(im_surface *dest, const Style *style, im_allocator alloc, const im_dirty_list *pieces,
                    Under *under, Draw *draw, void *context) {
    int w = dest->width, h = dest->height;
    if (w <= 0 || h <= 0 || w > 32767 || h > 32767 || dest->stride < w || !dest->pixels || dest->layers ||
        pieces->width != w || pieces->height != h)
        return false;
    dest->palette = style->palette;
    if (pieces->count == 1)
        return one_piece(dest, style, alloc, pieces->rects[0], under, draw, context, NULL);
    size_t all = 0, at = 0;
    for (uint32_t i = 0; i < pieces->count; i++)
        all += area(pieces->rects[i]);
    if (!all)
        return true;
    uint32_t *kept = alloc.alloc(alloc.ctx, all * sizeof *kept);
    bool ok = kept;
    for (uint32_t i = 0; i < pieces->count && ok; at += area(pieces->rects[i++]))
        ok = one_piece(dest, style, alloc, pieces->rects[i], under, draw, context, kept + at);
    at = 0;
    for (uint32_t i = 0; i < pieces->count && ok; at += area(pieces->rects[i++]))
        copy_out(dest, pieces->rects[i], kept + at);
    if (kept)
        alloc.free(alloc.ctx, kept, all * sizeof *kept);
    return ok;
}
bool surface_shows(const im_surface *s, im_rect b) {
    int left = 0, top = 0, right = s->width, bottom = s->height;
    if (s->layers)
        im_layer_draw_bounds(s->layers, &left, &top, &right, &bottom);
    return b.left < right * (int64_t)IM_ONE && b.right > left * (int64_t)IM_ONE &&
           b.top < bottom * (int64_t)IM_ONE && b.bottom > top * (int64_t)IM_ONE;
}

/* The share of the shadow's edge below `x`, which counts in standard deviations. Like the browser, which
   blurs three times with a box 1.875 of them wide: close to a normal distribution, and it ends where the
   third box does. */
static int64_t below(int64_t x) {
    int64_t a = (x < 0 ? -x : x) * 8 / 15, rest = IM_ONE * 3 / 2 - a, p = IM_ONE;
    if (a <= IM_ONE / 2)
        p = IM_ONE / 2 + a * 3 / 4 - a * a / IM_ONE * a / IM_ONE / 3;
    else if (rest > 0)
        p -= rest * rest / IM_ONE * rest / IM_ONE / 6;
    return x < 0 ? IM_ONE - p : p;
}
/* Its density over one pixel. */
static int64_t near(int64_t x, im_fixed sigma) {
    int64_t half = (int64_t)IM_ONE * IM_ONE / 2 / sigma;
    return below(x + half) - below(x - half);
}
void shadow_draw(im_surface *s, im_rect box, im_fixed radius, im_fixed drop, im_fixed sigma, uint32_t argb) {
    if (!s->layers || !s->layers->frame_count || sigma < IM_ONE)
        return;
    im_rect over = box;                                  // it lies on its own shadow, which nobody sees there
    const im_layer_frame *frame = &s->layers->frames[0]; // the one of surface_pieces
    box.top += drop;
    box.bottom += drop;
    int reach = 3 * sigma / IM_ONE + 1;
    // A round corner lacks 0.2146 of its square, whose middle lies 0.2234 of the radius from both sides.
    int64_t lack = (int64_t)radius * radius / IM_ONE * 14064 / IM_ONE;
    im_fixed in = (im_fixed)((int64_t)radius * 14641 / IM_ONE);
    for (int y = box.top / IM_ONE - reach; y < box.bottom / IM_ONE + reach; y++) {
        if (y < frame->y || y >= frame->y + frame->height)
            continue;
        im_fixed round =
            y < (over.top + radius) / IM_ONE + 1 || y >= (over.bottom - radius) / IM_ONE ? radius : 0;
        bool covers = y > over.top / IM_ONE && y < over.bottom / IM_ONE;
        int from = (over.left + round) / IM_ONE + 1, to = covers ? (over.right - round) / IM_ONE : from;
        for (int x = box.left / IM_ONE - reach; x < box.right / IM_ONE + reach; x++) {
            if (x == from && to > from)
                x = to;
            if (x < frame->x || x >= frame->x + frame->width)
                continue;
            int64_t cx = (int64_t)x * IM_ONE + IM_ONE / 2, cy = (int64_t)y * IM_ONE + IM_ONE / 2;
#define FROM(c, edge) (((c) - (edge)) * IM_ONE / sigma)
            int64_t across = below(FROM(cx, box.left)) - below(FROM(cx, box.right));
            int64_t down = below(FROM(cy, box.top)) - below(FROM(cy, box.bottom));
            int64_t sides = near(FROM(cx, box.left + in), sigma) + near(FROM(cx, box.right - in), sigma);
            int64_t ends = near(FROM(cy, box.top + in), sigma) + near(FROM(cy, box.bottom - in), sigma);
#undef FROM
            int64_t cover = across * down / IM_ONE - sides * ends / IM_ONE * lack / IM_ONE;
            if (cover <= 0)
                continue;
            // In full precision and, like the browser's, rounded down.
            const uint64_t one = 255ull * IM_ONE, taken = (uint64_t)(argb >> 24) * cover, left = one - taken;
            uint32_t *p = &frame->pixels[(size_t)(y - frame->y) * frame->width + (x - frame->x)], out = 0;
            for (int shift = 0; shift < 24; shift += 8)
                out |= (uint32_t)(((*p >> shift & 255) * left) / one) << shift;
            *p = out | (uint32_t)(((*p >> 24) * left + 255 * taken + one / 2) / one) << 24;
        }
    }
}
