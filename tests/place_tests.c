/* The place of the window goes into the file and comes back. */
#include "place.h"
#include <impossible/base.h>
#include <impossible/text.h>

#define CHECK(x)                                                                                             \
    do {                                                                                                     \
        if (!(x))                                                                                            \
            return __LINE__;                                                                                 \
    } while (0)

static int by_hand(void) {
    static const int dpis[] = {96, 120, 144, 168, 192, 240, 288, 480};
    static const int places[][2] = {{0, 0}, {-1920, 40}, {3000, -900}, {-2147483647 - 1, 2147483647}};
    for (int d = 0; d < 8; d++)
        for (int i = 0; i < 4; i++)
            for (int max = 0; max < 2; max++) {
                Preferences p = {.theme = 2, .same = 1};
                int width = 700 * dpis[d] / 96, height = 900 * dpis[d] / 96;
                im_window_placement at = {places[i][0], places[i][1],
                                          width,        height,
                                          dpis[d],      max ? IM_WINDOW_MAXIMIZED : IM_WINDOW_NORMAL};
                place_keep(&p, &at, false);
                CHECK(p.theme == 2 && p.same == 1 && !place_own_size(&p) && p.width <= 65535);
                im_window_placement back;
                CHECK(place_kept(&p, 450, 656, &back));
                CHECK(back.left == at.left && back.top == at.top && back.dpi == 96 && back.state == at.state);
                CHECK(back.width == 700 && back.height == 900);
            }
    return 0;
}
/* What is kept once is the same after any number of restarts, whatever the scale. */
static int stands(void) {
    for (int dpi = 96; dpi <= 480; dpi += 24)
        for (int size = 300; size < 4000; size += 37) {
            Preferences first, again;
            place_keep(&first, &(im_window_placement){1, 2, size, size, dpi, IM_WINDOW_NORMAL}, false);
            im_window_placement back;
            CHECK(place_kept(&first, 450, 656, &back));
            int pixels = (back.width * dpi + 48) / 96;
            CHECK(pixels - size <= dpi / 96 && size - pixels <= dpi / 96);
            place_keep(&again, &(im_window_placement){1, 2, pixels, pixels, dpi, IM_WINDOW_NORMAL}, false);
            CHECK(again.width == first.width && again.height == first.height);
        }
    return 0;
}
static int own_size(void) {
    for (int max = 0; max < 2; max++) {
        Preferences p = {0};
        im_window_placement at = {5, 6, 466, 700, 96, max ? IM_WINDOW_MAXIMIZED : IM_WINDOW_NORMAL}, back;
        place_keep(&p, &at, true);
        CHECK(place_own_size(&p) && place_kept(&p, 450, 732, &back));
        CHECK(back.left == 5 && back.top == 6 && back.width == 450 && back.height == 732);
        CHECK(back.state == at.state);
    }
    return 0;
}
static int odd(void) {
    im_window_placement back = {0};
    Preferences p = {.x = 9, .y = 9};
    CHECK(!place_kept(&p, 450, 656, &back) && !back.left); // never kept
    place_keep(&p, &(im_window_placement){.width = 32767, .height = 1, .dpi = 96}, false);
    CHECK(place_kept(&p, 450, 656, &back) && back.width == 32767 && back.height == 2);
    place_keep(&p, &(im_window_placement){.width = 500, .height = 600}, false); // no scale is known
    CHECK(place_kept(&p, 450, 656, &back) && back.width == 500 && back.height == 600);
    place_keep(&p, &(im_window_placement){.width = 40000, .height = 40000, .dpi = 96}, false);
    CHECK(place_kept(&p, 450, 656, &back) && back.width == 32767 && back.height == 32767);
    CHECK(back.state == IM_WINDOW_NORMAL); // the bit of a maximised window is not the width's
    p = (Preferences){.width = 500};
    CHECK(!place_kept(&p, 450, 656, &back)); // half a size is none
    p.height = 1;
    CHECK(place_own_size(&p));
    // Any other bytes the format lets pass give a size Windows can use.
    static const uint32_t sizes[] = {1, 2, 0x7fff, 0x8000, 0x8001, 0xffff};
    for (int i = 0; i < 6; i++)
        for (int k = 0; k < 6; k++) {
            p.width = sizes[i];
            p.height = sizes[k];
            CHECK(place_kept(&p, 450, 656, &back));
            CHECK(back.width >= 1 && back.width <= 32767 && back.height >= 1 && back.height <= 32767);
        }
    return 0;
}
int im_main(void) {
    static int (*const parts[])(void) = {by_hand, stands, own_size, odd};
    for (unsigned i = 0; i < sizeof parts / sizeof parts[0]; i++) {
        int line = parts[i]();
        if (line) {
            im_text t = {0};
            im_add(&t, "tests/place_tests.c:");
            im_add_number(&t, line, 1);
            im_add(&t, "\n");
            im_print(t.data);
            return 1;
        }
    }
    return 0;
}
