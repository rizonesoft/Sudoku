/* The two menus of the row above the grid: their entries, their place and the command each sends. */
#pragma once
#include "daily.h"
#include "grid.h"
#include <controls/menu.h>
#include <controls/content_dialog.h>

enum { MENU_ROWS = 9, MENU_NODES = 4 * MENU_ROWS };
typedef struct Menus {
    im_menu menu;
    im_menu_item items[MENU_ROWS];
    im_menu_row rows[MENU_ROWS];
    int sends[MENU_ROWS], levels[MENU_ROWS];
    int owner, chosen; /* the command of the button it belongs to and the row chosen, or -1 */
    im_rect box;       /* where it stands in the window, in 16.16 DIPs */
    char day[8];
    Date shown; /* the day that the entry names */
    Date held;  /* and the one it named when the press or key on it began */
    int back;   /* the command that has the focus once all is closed, or none */
    bool (*today)(Date *);
    bool dismissed;
    bool alone;   /* Alt went down and nothing else has happened */
    bool bar;     /* Alt gave the two buttons the focus */
    bool swallow; /* the rest of a press that closed a menu */
    uint32_t contact;
    im_pointer_device device;
} Menus;
typedef struct Calendar {
    bool open, keyboard, held;
    int year, month; /* the page shown */
    Date today, focus, chosen;
    int hover, pressed; /* the month buttons are 0 and 1, the 42 days follow, and -1 is none. Another page
                           ends the press. */
    uint32_t contact;
    im_pointer_device device;
    im_rect box;
} Calendar;
/* What a question says. Without `yes` it has only Cancel. A moving bar tells that something is made. */
typedef struct {
    const char *title, *text, *warning, *yes;
    bool moving;
} Ask;
typedef struct Question {
    im_dialog_window window;
    im_content_dialog dialog;
    const char *title, *text, *warning, *yes;
    im_rect texts[3]; /* the title, the text and the warning, in the dialog before it is scrolled */
    uint32_t since;   /* when it opened */
    bool open, answered, moving, arranged, keyboard;
    bool touched; /* a press began on it */
} Question;
enum { QUESTION_NODES = 10 };
Date civil(uint32_t ordinal_day);
Date calendar_day(const Calendar *c, int square);
void calendar_name(Date d, char out[32]);
im_rect calendar_box(const Calendar *c, int part);
bool calendar_enabled(const Calendar *c, int part);
