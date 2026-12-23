/* Reads the file beside the window. */
#pragma once
#include "store_file.h"
#include <impossible/thread.h>

/* The thread owns the SaveFile until `opening_done` is true. Zero-initialise, and never move it once it
   has started. */
typedef struct {
    SaveFile *file;
    im_mutex lock;
    im_cond told;
    Preferences early;
    bool known, finished, moving, stopped;
    SaveResult result;
    uint32_t seed;
    SaveResult (*read)(SaveFile *file, uint32_t seed); // save_startup, or what a test puts here
    im_status (*start)(im_thread **thread, void (*work)(void *), void *context); // im_thread_start
} Opening;

/* Without a thread it reads here and now. */
void opening_begin(Opening *o, SaveFile *file, uint32_t seed);
/* Wait at most so long for the end. */
bool opening_done(Opening *o, uint32_t wait_ms, SaveResult *result);
/* The window closes. False when a damaged file is already being moved: then the end is near and has news. */
bool opening_stop(Opening *o);
/* Theme and place, which are known before the puzzle is proved. */
bool opening_early(Opening *o, Preferences *out);
