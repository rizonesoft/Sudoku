#pragma once
#include "maker.h"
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
    FLOW_RESET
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
} Flow;

/* The title, level and day of the puzzle in the file. */
uint64_t flow_best(const Flow *f); /* the best time of the level on the page, or NO_BEST */
void flow_identity(Flow *f);
/* Take one command of the menus, the question or the pause. False when a dialog cannot be shown. */
bool flow_command(Flow *f, Command c);
/* Look for the puzzle that is being made, before each drawing and nowhere else: what a person does to
   the page that they see comes first, and Cancel is never too late for a puzzle that is not shown. */
bool flow_tick(Flow *f);
/* Begin to make the stock, once a frame is drawn. */
void flow_idle(Flow *f);
/* Before each event. It stops a running clock while nobody can see the puzzle: minimised, locked or asleep.
 */
void flow_event(Flow *f, const im_event *e);
