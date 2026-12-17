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
