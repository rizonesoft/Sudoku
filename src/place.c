#include "place.h"

/* The file has sixteen bits for the width, and Windows gives fifteen a use. */
enum { OWN = 1, MAXIMISED = 0x8000, LARGEST = 0x7fff };

static uint32_t at_96(int pixels, int dpi) {
    int64_t size = ((int64_t)pixels * 96 + dpi / 2) / dpi;
    return size <= OWN ? OWN + 1 : size > LARGEST ? LARGEST : (uint32_t)size;
}
void place_keep(Preferences *p, const im_window_placement *w, bool own_size) {
    int dpi = w->dpi > 0 ? w->dpi : 96;
    p->x = w->left;
    p->y = w->top;
    p->width = own_size ? OWN : at_96(w->width, dpi);
    p->height = own_size ? OWN : at_96(w->height, dpi);
    if (w->state == IM_WINDOW_MAXIMIZED)
        p->width |= MAXIMISED;
}
bool place_own_size(const Preferences *p) {
    return (p->width & LARGEST) <= OWN || p->height <= OWN || p->height > LARGEST;
}
bool place_kept(const Preferences *p, int width, int height, im_window_placement *out) {
    if (!p->width || !p->height)
        return false;
    bool own = place_own_size(p);
    *out = (im_window_placement){.left = p->x,
                                 .top = p->y,
                                 .width = own ? width : (int)(p->width & LARGEST),
                                 .height = own ? height : (int)p->height,
                                 .dpi = 96,
                                 .state = p->width & MAXIMISED ? IM_WINDOW_MAXIMIZED : IM_WINDOW_NORMAL};
    return true;
}
