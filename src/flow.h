#pragma once
#include "maker.h"
#include "opening.h"
#include "own_view.h"
#include "store_file.h"
#include "window.h"

typedef enum {
    FLOW_REST,
    FLOW_AGAIN,
    FLOW_ASKED,
    FLOW_MAKING,
    FLOW_UNMADE,
    FLOW_UNSAVED,
    FLOW_NO_DATE,
    FLOW_READING,
    FLOW_SETTINGS,
    FLOW_RESET,
    FLOW_OPENING, /* the file is read */
    FLOW_UNREAD,
    FLOW_NEWER,
    FLOW_LEAVING /* asks before a closing that loses changes */
} FlowStep;

/* What replaces a puzzle and what stops its clock. Nothing of the game in progress changes before the
   file has the new one. */
typedef struct {
    View *view;
    SaveFile *file;
    uint64_t (*now)(void);
    Maker maker;
    Own own;
    FlowStep step;
    Origin origin;
    Daily wish, made;
    bool running;  // the clock went on before the question
    Command focus; // what had it before the pause
    char text[48];
    Reading reading;
    Opening opening;
    Game empty;            // the page before the file is read
    bool over;             // the window may close, whatever is not saved
    const char *news;      // what the message says of the file, while it stands
    bool damaged;          // the file at the start was, and that is still to be told
    bool failing;          // the last look at the file found changes that it does not have
    const char *closed;    // the words of unsaved changes that a person has closed, until a save succeeds
    uint64_t tried, since; // the newest try, and the first save that failed
} Flow;

/* What is asked about the kept file. The capture for the design shows the same words. */
enum { ASK_OPENING, ASK_NEWER, ASK_UNREAD, ASK_LEAVING, ASKS };
extern const Ask flow_asks[ASKS];

/* Read the file, and wait a moment for it. Then show the puzzle, or say why it cannot be shown. */
bool flow_open(Flow *f, uint32_t wait_ms);
/* Nothing of the file is known yet, or never will be. */
bool flow_unopened(const Flow *f);
/* Save, and ask when that fails. True when the window may close. */
bool flow_close(Flow *f);
/* When to look at the file again, or 0. */
uint32_t flow_delay(const Flow *f);
/* The title, level and day of the puzzle in the file. */
uint64_t flow_best(const Flow *f); /* the best time of the level on the page, or NO_BEST */
void flow_identity(Flow *f);
/* Take one command of the menus, the question or the pause. False when a dialog cannot be shown. */
bool flow_command(Flow *f, Command c);
/* Look for the puzzle that is being made, before each drawing and nowhere else: what a person does to
   the page that they see comes first, and Cancel is never too late for a puzzle that is not shown. */
bool flow_tick(Flow *f);
/* What the message has to say of the file. After each move, which takes a message away. */
void flow_news(Flow *f);
/* Begin to make the stock, once a frame is drawn. */
void flow_idle(Flow *f);
/* Before each event. It stops a running clock while nobody can see the puzzle: minimised, locked or asleep.
   The end of the session saves the time. */
void flow_event(Flow *f, const im_event *e);
