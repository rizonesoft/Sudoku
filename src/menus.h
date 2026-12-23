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
    unsigned opening;  /* another number each time it opens */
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
    unsigned opening; /* as that of the menus */
    int year, month;  /* the page shown */
    Date today, focus, chosen;
    int hover, pressed; /* the month buttons are 0 and 1, the 42 days follow, and -1 is none. Another page
                           ends the press. */
    uint32_t contact;
    im_pointer_device device;
    im_rect box;
} Calendar;
/* One line that a dialog tells: a name with its value at the right, or a paragraph that can begin with strong
   words. `above` is the space over it in DIPs, with a rule across its middle when there is one. */
typedef struct {
    const char *strong, *text, *value;
    int above;
    bool rule;
    im_fixed top, height; /* where question.c put it */
} ReadLine;
typedef struct {
    ReadLine lines[12];
    int count, used, below;
    const char *whole; /* the paragraphs with strong words as one text, without those words */
    char values[LEVELS + 3][56];
} Reading;
/* What a question says. Without `yes` it has one button. A moving bar tells that something is made. */
typedef struct {
    const char *title, *text, *warning, *yes;
    const char *no;   /* "Cancel" when it is left out */
    Reading *reading; /* told under the title, and it scrolls when it is long */
    bool settings;    /* the seven cards in its place */
    bool moving;
    bool careful; /* nothing brings back what `yes` takes away: Enter means no */
    bool again;   /* `yes` only tries once more, so Enter means yes */
} Ask;
typedef struct Question {
    im_dialog_window window;
    im_content_dialog dialog;
    Ask ask;
    im_rect texts[3];   /* the title, the text and the warning, in the dialog before it is scrolled */
    uint32_t since;     /* when it opened */
    unsigned opening;   /* another number for each question, the same for its faces after an answer */
    im_rect laid_for;   /* the scale, the size of the text and the room that it is laid out for */
    im_rect tapped_box; /* the button that was pressed last with a pointer, and when */
    uint32_t tapped_ms;
    bool open, answered, arranged, keyboard, tapped;
    bool touched;    /* a press began on it */
    unsigned warned; /* how often something has gone wrong: the same words again are news */
} Question;
enum { QUESTION_NODES = 40 };
Date civil(uint32_t ordinal_day);
Date calendar_day(const Calendar *c, int square);
void calendar_name(Date d, char out[32]);
im_rect calendar_box(const Calendar *c, int part);
bool calendar_enabled(const Calendar *c, int part);
