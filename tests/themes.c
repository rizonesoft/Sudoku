/* tests/test_window.py compares these with the files of Windows. */
#include "themes.h"

const Contrast themes[THEMES] = {
    {"hc1.theme", 0x2d3236, 0xffffff, 0x70ebde, 0xa6a6a6, 0xa1bfde, 0x212d3b, 0x2d3236, 0xb6f6f0},
    {"hc2.theme", 0x000000, 0xffffff, 0x8080ff, 0xa6a6a6, 0xd6b4fd, 0x2b2b2b, 0x000000, 0xffee32},
    {"hcblack.theme", 0x202020, 0xffffff, 0x75e9fc, 0xa6a6a6, 0x8ee3f0, 0x263b50, 0x202020, 0xffffff},
    {"hcwhite.theme", 0xfffaef, 0x3d3d3d, 0x1c5e75, 0x676767, 0x903909, 0xfff5e3, 0xfffaef, 0x202020},
};
void use_contrast(im_appearance *system, const Contrast *t) {
    uint32_t *slot = system->palette.slot;
    system->palette.theme = IM_CONTRAST;
    slot[IM_SLOT_COLOR_WINDOW] = 0xff000000 | t->window;
    slot[IM_SLOT_COLOR_WINDOW_TEXT] = 0xff000000 | t->text;
    slot[IM_SLOT_COLOR_HOTLIGHT] = 0xff000000 | t->link;
    slot[IM_SLOT_COLOR_GRAY_TEXT] = slot[IM_SLOT_COLOR_DISABLED_TEXT] = 0xff000000 | t->grey;
    slot[IM_SLOT_COLOR_HIGHLIGHT] = slot[IM_SLOT_COLOR_CONTROL_ACCENT] = 0xff000000 | t->highlight;
    slot[IM_SLOT_COLOR_HIGHLIGHT_TEXT] = 0xff000000 | t->on_highlight;
    slot[IM_SLOT_COLOR_BUTTON_FACE] = 0xff000000 | t->button;
    slot[IM_SLOT_COLOR_BUTTON_TEXT] = 0xff000000 | t->on_button;
}
