#include "style.h"
#include <layer.h>
#include <impossible/base.h>

void surface_draw(im_surface *dest, const Style *style, bool active, bool mica) {
    int w = dest->width, h = dest->height;
    if (w <= 0 || h <= 0 || !dest->pixels || dest->stride < w)
        return;
    dest->palette = style->palette;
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
    for (int y = 0; y < h; ++y) {
        uint32_t *line = dest->pixels + (size_t)y * dest->stride;
        int64_t pos = ((int64_t)y * dy * 2 + dy + dx) * 128 + length / 2;
        for (int x = 0; x < w; ++x, pos += dx * 256)
            line[x] = ramp[pos / length];
    }
}

bool surface_foreground(im_surface *dest, const Style *style, im_allocator alloc,
                        bool (*draw)(im_surface *, const Style *, void *), void *context) {
    im_layer_ctx layers;
    int w = dest->width, h = dest->height;
    if (w <= 0 || h <= 0 || w > 32767 || h > 32767 || dest->stride < w || !dest->pixels || dest->layers)
        return false;
    if (!im_layer_init(&layers, dest, alloc, (size_t)w * h * sizeof(uint32_t)))
        return false;
    im_rect bounds = {0, 0, w * IM_ONE, h * IM_ONE};
    bool ok = im_layer_push(&layers, bounds, 255, false, (im_radii){0}) == IM_LAYER_OK;
    if (ok) {
        im_layer_frame *frame = layers.frames;
        for (int y = 0; y < h; ++y)
            memcpy(frame->pixels + (size_t)y * w, dest->pixels + (size_t)y * dest->stride,
                   w * sizeof(uint32_t));
        ok = draw(dest, style, context) && layers.frame_count == 1;
        if (ok)
            for (int y = 0; y < h; ++y)
                memcpy(dest->pixels + (size_t)y * dest->stride, layers.frames[0].pixels + (size_t)y * w,
                       w * sizeof(uint32_t));
    }
    im_layer_destroy(&layers);
    return ok;
}

/* The share of a normal distribution below `x`, which counts in standard deviations. */
static int64_t below(int64_t x) {
    static const int32_t at[] = {32768, 36028, 39237, 42347, 45316, 48104, 50684, 53033, 55138, 56997, 58612,
                                 59994, 61158, 62123, 62911, 63544, 64045, 64435, 64735, 64961, 65129, 65252,
                                 65341, 65404, 65448, 65478, 65498, 65512, 65521, 65527, 65530, 65533, 65536};
    int64_t a = x < 0 ? -x : x, i = a * 8 / IM_ONE, part = a * 8 % IM_ONE;
    int64_t p = i > 31 ? IM_ONE : at[i] + (at[i + 1] - at[i]) * part / IM_ONE;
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
    im_rect over = box; // it lies on its own shadow, which nobody sees there
    uint32_t *pixels = s->layers->frames[0].pixels; // the one of surface_foreground
    box.top += drop;
    box.bottom += drop;
    int reach = 3 * sigma / IM_ONE + 1;
    // A round corner lacks 0.2146 of its square, whose middle lies 0.2234 of the radius from both sides.
    int64_t lack = (int64_t)radius * radius / IM_ONE * 14064 / IM_ONE;
    im_fixed in = (im_fixed)((int64_t)radius * 14641 / IM_ONE);
    for (int y = box.top / IM_ONE - reach; y < box.bottom / IM_ONE + reach; y++) {
        im_fixed round =
            y < (over.top + radius) / IM_ONE + 1 || y >= (over.bottom - radius) / IM_ONE ? radius : 0;
        bool covers = y > over.top / IM_ONE && y < over.bottom / IM_ONE;
        int from = (over.left + round) / IM_ONE + 1, to = covers ? (over.right - round) / IM_ONE : from;
        for (int x = box.left / IM_ONE - reach; x < box.right / IM_ONE + reach; x++) {
            if (x == from && to > from)
                x = to;
            if (x < 0 || y < 0 || x >= s->width || y >= s->height)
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
            // In full precision and, like the browser's, rounded down unless it is all but the next step.
            const uint64_t one = 255ull * IM_ONE, taken = (uint64_t)(argb >> 24) * cover, left = one - taken;
            uint32_t *p = &pixels[(size_t)y * s->width + x], out = 0;
            for (int shift = 0; shift < 24; shift += 8)
                out |= (uint32_t)(((*p >> shift & 255) * left + one / 8) / one) << shift;
            *p = out | (uint32_t)(((*p >> 24) * left + 255 * taken + one / 2) / one) << 24;
        }
    }
}
