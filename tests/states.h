#pragma once
#include "flow.h"
#include "themes.h"

enum { DESIGNED = 14, STATES = DESIGNED + ASKS }; /* the questions about the kept file come last */
extern const char *const states[STATES];
extern const char *scene; /* the one that is asked for */
extern Game game;
extern View view;
extern SaveFile file;
extern Flow flow;
/* Sets `game` and `view` to the scene. view_release gives back what it took. */
bool prepare(void);
