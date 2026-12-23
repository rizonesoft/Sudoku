#pragma once
#include "flow.h"

enum { DESIGNED = 14, STATES = DESIGNED + ASKS }; /* the questions about the kept file come last */
extern const char *const states[STATES];
extern const char *scene; /* the one that is asked for */
extern Game game;
extern View view;
extern SaveFile file;
extern Flow flow;
/* Sets `game` and `view` to the scene. view_release gives back what it took. */
bool prepare(void);

/* A contrast theme by the eight colours that Windows has for it, as 0xRRGGBB. */
enum { THEME_COLOURS = 8, THEMES = 4 };
typedef struct {
    const char *file; /* under Resources\Ease of Access Themes */
    uint32_t window, text, link, grey, highlight, on_highlight, button, on_button;
} Contrast;
extern const Contrast themes[THEMES];
void use_contrast(im_appearance *system, const Contrast *theme);
