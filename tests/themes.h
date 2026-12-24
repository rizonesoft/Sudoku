#pragma once
#include <impossible/appearance.h>
#include "style.h"

/* A contrast theme by the eight colours that Windows has for it, as 0xRRGGBB. */
enum { THEME_COLOURS = 8, THEMES = 4 };
typedef struct {
    const char *file; /* under Resources\Ease of Access Themes */
    uint32_t window, text, link, grey, highlight, on_highlight, button, on_button;
} Contrast;
extern const Contrast themes[THEMES];
void use_contrast(im_appearance *system, const Contrast *theme);
