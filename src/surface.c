#include "style.h"

void surface_draw(im_surface *dest, const Style *style, bool active, bool mica) {
    int w = dest->width, h = dest->height;
    if (w <= 0 || h <= 0 || !dest->pixels || dest->stride < w)
        return;
    dest->palette = style->palette;
    bool flat = !active || style->palette.theme == IM_CONTRAST;
    unsigned alpha = !flat && mica && style->transparency ? 204 : 255;

    /* CSS 160 degrees. Project opposite corners onto the gradient axis
       through the centre, in physical pixels, before asking the SDK to sample. */
    const int dx = 22415, dy = 61584;
    int64_t length = (int64_t)w * dx + (int64_t)h * dy;
    /* Centre the coordinates to keep both ends representable at large DPI. */
    if (w > 32767 || h > 32767)
        return;
    im_fixed vx = length * dx / (2 * IM_ONE), vy = length * dy / (2 * IM_ONE);
    im_rect bounds = {0};
    im_linear_gradient grad = {
        -vx, -vy, vx, vy, IM_MAPPING_ABSOLUTE, IM_SPREAD_PAD, IM_GRAD_SPACE_SRGB, style->background, 3};
    for (int y = 0; y < h; ++y) {
        uint32_t *line = dest->pixels + (size_t)y * dest->stride;
        for (int x = 0; x < w; ++x) {
            uint32_t rgb =
                flat ? style->colour[BASE]
                     : im_linear_gradient_eval(&grad, bounds, IM_ONE, ((int64_t)x * 2 + 1 - w) * (1LL << 29),
                                               ((int64_t)y * 2 + 1 - h) * (1LL << 29));
            if (alpha == 255)
                line[x] = rgb;
            else {
                unsigned r = (((rgb >> 16) & 255) * alpha + 127) / 255;
                unsigned g = (((rgb >> 8) & 255) * alpha + 127) / 255;
                unsigned b = ((rgb & 255) * alpha + 127) / 255;
                line[x] = (alpha << 24) | (r << 16) | (g << 8) | b;
            }
        }
    }
}
