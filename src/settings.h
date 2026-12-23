#pragma once
#include "store.h"
#include <controls/toggle.h>

typedef enum {
    SET_THEME,
    SET_CLASHES,
    SET_CHECK,
    SET_SAME,
    SET_PEERS,
    SET_LEFT,
    SET_TIMER,
    SETTINGS
} Setting;
/* The seven cards of the dialog. The theme has a button with a menu and each other one a switch. */
typedef struct {
    im_toggle switches[SETTINGS];
    unsigned theme;
    im_rect card[SETTINGS], name[SETTINGS], about[SETTINGS], control[SETTINGS]; /* from the first card down */
    int at, held; /* what has the focus, and what is pressed or -1 */
    int key;      /* the key that holds the theme's button */
    uint32_t contact;
    im_pointer_device device;
    bool hover, over; /* over the theme's button now, and when the press on it last moved */
} Cards;
unsigned setting_get(const Save *save, Setting which);
void setting_put(Save *save, Setting which, unsigned value);
