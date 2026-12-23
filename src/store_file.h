#pragma once
#include "store.h"
#include "hint.h"
#include <impossible/file.h>

typedef enum {
    SAVE_NEW,
    SAVE_RESTORED,
    SAVE_WRITTEN,
    SAVE_QUARANTINED,
    SAVE_INCOMPATIBLE,
    SAVE_RETRY,
    SAVE_BAD_STATE
} SaveResult;

/* Zero-initialize outside the stack. A failed initial load must be retried before playing.
   On publication failure the in-memory game stays dirty. Take each quarantine notice once. */
typedef struct {
    Save current, trial; /* the second is an edit that credits the puzzle or does not happen */
    Proof proofs[2]; /* of the puzzle in current, and of the last other one in the file */
    im_result error;
    bool ready, dirty;
    unsigned notices;
    bool sealed;     /* nothing is written any more: a newer version has the file, or the person said so */
    SaveResult last; /* of the newest save of what is played */
    /* The window's own: its place just before a save, and the settings before the puzzle is proved. */
    void (*place)(Preferences *prefs);
    void (*early)(void *context, const Preferences *prefs);
    bool (*moves)(void *context); /* may a damaged file be moved at the start? */
    void *context;
} SaveFile;
SaveResult save_open(SaveFile *file, uint32_t fresh_seed);
/* Retry a transient startup read without ever publishing over it. */
SaveResult save_startup(SaveFile *file, uint32_t fresh_seed);
SaveResult save_publish(SaveFile *file);
/* The same, but another program that holds the file is not waited for, as every edit does. */
SaveResult save_again(SaveFile *file);
/* Begin the puzzle again. The old session stays, here and in the file, unless the new one was written. */
SaveResult save_restart(SaveFile *file);
/* Put a puzzle that was just made in the place of this one, or leave everything as it is. */
SaveResult save_replace(SaveFile *file, Origin origin, const Daily *made);
/* Clear the times, the counts and the days in a row, here and in the file, or leave them all. */
SaveResult save_reset(SaveFile *file);
bool save_take_notice(SaveFile *file);

/* Mutating actions save immediately. The caller reads dirty/error and retries on failure. */
Move save_edit_at(SaveFile *file, unsigned cell, Action action, unsigned value, uint64_t now, Date today);
Move save_edit(SaveFile *file, Action action, unsigned value, uint64_t now, Date today);
HintStatus save_hint(SaveFile *file, Hint *hint);
HintStatus save_apply_hint(SaveFile *file, Hint *hint, uint64_t now, Date today);
