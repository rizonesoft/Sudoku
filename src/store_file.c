#include "store_file.h"
#include "game_internal.h"
#include <impossible/text.h>
#include <impossible/thread.h>

static im_result acquire(im_file_lock **lock) {
    char *folder = NULL;
    im_result result = im_app_data_dir("Sudoku", &folder);
    if (result != IM_OK)
        return result;
    im_text path = {0};
    im_add(&path, folder);
    im_free(folder);
    im_add(&path, "\\puzzle.sdk");
    result = path.failed ? IM_NO_MEMORY : im_file_lock_acquire(path.data, 2000, lock);
    im_text_free(&path);
    return result;
}

static im_result quarantine(const char *path) {
    for (unsigned i = 0; i < 10000; i++) {
        im_text backup = {0};
        im_add(&backup, path);
        im_add(&backup, ".damaged");
        if (i) {
            im_add(&backup, ".");
            im_add_number(&backup, i, 1);
        }
        im_result result = backup.failed ? IM_NO_MEMORY : im_move(path, backup.data);
        im_text_free(&backup);
        if (result != IM_EXISTS)
            return result;
    }
    return IM_EXISTS;
}

static im_result inspect(const char *path, Proof proofs[2], Save *disk, Save *scratch, StoreStatus *status) {
    // Check the version before applying this version's size bound.
    im_file_reader *reader = NULL;
    im_result result = im_file_reader_open(path, &reader);
    if (result != IM_OK)
        return result;
    uint8_t header[SAVE_HEADER];
    size_t used = 0;
    while (used < sizeof header) {
        size_t n = 0;
        result = im_file_reader_read(reader, header + used, sizeof header - used, &n);
        if (result != IM_OK || !n)
            break;
        used += n;
    }
    im_file_reader_close(reader);
    if (result != IM_OK)
        return result;
    *status = store_header(header, used);
    if (*status != STORE_OK)
        return IM_OK;
    char *data = NULL;
    size_t length = 0;
    result = im_read(path, SAVE_MAX, &data, &length);
    if (result == IM_TOO_LARGE) {
        *status = STORE_DAMAGED;
        return IM_OK;
    }
    if (result != IM_OK)
        return result;
    *status = store_decode((const uint8_t *)data, length, proofs, disk, scratch);
    im_free(data);
    return IM_OK;
}

static bool fresh(Save *s, uint32_t seed, Proof *proof) {
    Daily d = {0};
    if (make(seed, EASY, DEFAULT_WORK, &d.puzzle) != MAKE_OK || !store_begin(s, GENERATED, &d, proof))
        return false;
    s->prefs = (Preferences){.clashes = 1, .same = 1, .peers = 1, .remaining = 1, .timer = 1};
    return true;
}

static SaveResult transaction(SaveFile *f, im_file_lock *lock, uint32_t seed, Save *disk, Save *scratch) {
    const char *path = im_file_lock_path(lock);
    size_t removed;
    f->error = im_file_lock_clean_abandoned(lock, &removed);
    if (f->error != IM_OK)
        return SAVE_RETRY;
    StoreStatus status = STORE_INVALID;
    f->error = inspect(path, f->proofs, disk, scratch, &status);
    bool missing = f->error == IM_MISSING;
    if (!missing && f->error != IM_OK)
        return SAVE_RETRY;
    f->error = IM_OK;
    if (status == STORE_FUTURE)
        return SAVE_INCOMPATIBLE;
    bool damaged = status == STORE_DAMAGED;
    if (!missing && !damaged && status != STORE_OK)
        return SAVE_BAD_STATE;
    if (damaged) {
        f->error = quarantine(path);
        if (f->error != IM_OK)
            return SAVE_RETRY;
        f->notices++;
    }
    if (!f->ready) {
        if (missing || damaged) {
            memset(disk, 0, sizeof *disk);
            if (!fresh(disk, seed, &f->proofs[0]))
                return SAVE_BAD_STATE;
        }
        f->current = *disk;
        if (!missing && !damaged)
            f->proofs[0] = f->proofs[1];
        f->ready = true;
        f->dirty = missing || damaged;
        return damaged ? SAVE_QUARANTINED : missing ? SAVE_NEW : SAVE_RESTORED;
    }

    // The closing session wins all known fields. Retain the latest opaque extensions.
    if (status == STORE_OK) {
        f->current.minor = disk->minor;
        f->current.extra_size = disk->extra_size;
        memcpy(f->current.extra, disk->extra, disk->extra_size);
    }
    uint8_t *bytes = im_alloc(SAVE_MAX);
    if (!bytes) {
        f->error = IM_NO_MEMORY;
        return SAVE_RETRY;
    }
    size_t length;
    if (store_encode_proved(&f->current, &f->proofs[0], bytes, SAVE_MAX, &length) != STORE_OK) {
        f->error = IM_INVALID;
        im_free(bytes);
        return SAVE_BAD_STATE;
    }
    f->error = im_file_lock_write(lock, bytes, length, !missing && !damaged);
    im_free(bytes);
    if (f->error != IM_OK)
        return SAVE_RETRY;
    f->dirty = false;
    return damaged ? SAVE_QUARANTINED : SAVE_WRITTEN;
}

static SaveResult run(SaveFile *f, uint32_t seed) {
    im_file_lock *lock = NULL;
    f->error = acquire(&lock);
    if (f->error != IM_OK)
        return SAVE_RETRY;
    Save *work = im_alloc(2 * sizeof(Save));
    SaveResult result = SAVE_RETRY;
    if (work)
        result = transaction(f, lock, seed, work, work + 1);
    else
        f->error = IM_NO_MEMORY;
    im_free(work);
    im_file_lock_release(lock);
    return result;
}

SaveResult save_open(SaveFile *f, uint32_t seed) {
    if (!f || f->ready)
        return SAVE_BAD_STATE;
    return run(f, seed);
}
SaveResult save_startup(SaveFile *f, uint32_t seed) {
    SaveResult result = save_open(f, seed);
    for (unsigned attempt = 0; result == SAVE_RETRY && attempt < 3; attempt++) {
        im_thread_sleep_ms(100u << attempt);
        result = save_open(f, seed);
    }
    return result;
}

SaveResult save_publish(SaveFile *f) {
    if (!f || !f->ready)
        return SAVE_BAD_STATE;
    f->dirty = true;
    if (f->current.game.board.solved && !f->current.credited) {
        f->error = IM_INVALID;
        return SAVE_BAD_STATE;
    }
    return run(f, 0);
}
/* The new session takes the place of the old one when the file has it, and not before. */
static SaveResult succeed(SaveFile *f, SaveFile *next, bool made) {
    SaveResult result = made ? save_publish(next) : SAVE_BAD_STATE;
    if (result == SAVE_WRITTEN || result == SAVE_QUARANTINED)
        *f = *next;
    else {
        f->error = next->error;
        f->notices = next->notices; // a damaged file was set aside all the same
    }
    im_free(next);
    return result;
}
static SaveFile *successor(SaveFile *f) {
    SaveFile *next = im_alloc(sizeof *next);
    if (next)
        *next = *f;
    else
        f->error = IM_NO_MEMORY;
    return next;
}
SaveResult save_restart(SaveFile *f) {
    if (!f || !f->ready)
        return SAVE_BAD_STATE;
    SaveFile *next = successor(f);
    return next ? succeed(f, next, store_restart(&next->current, 1)) : SAVE_RETRY;
}
SaveResult save_replace(SaveFile *f, Origin origin, const Daily *made) {
    if (!f || !f->ready)
        return SAVE_BAD_STATE;
    SaveFile *next = successor(f);
    if (!next)
        return SAVE_RETRY;
    next->proofs[1] = next->proofs[0]; // the file still holds the old puzzle
    return succeed(f, next, store_begin(&next->current, origin, made, &next->proofs[0]));
}
SaveResult save_reset(SaveFile *f) {
    if (!f || !f->ready)
        return SAVE_BAD_STATE;
    SaveFile *next = successor(f);
    if (!next)
        return SAVE_RETRY;
    store_reset_stats(&next->current);
    return succeed(f, next, true);
}
bool save_take_notice(SaveFile *f) {
    if (!f || !f->notices)
        return false;
    f->notices--;
    return true;
}

// Completion and credit are one transition. Publication can be retried
// from memory, but an uncredited solved position cannot be serialized.
static Save *begin_edit(SaveFile *file) {
    file->trial = file->current;
    return &file->trial;
}
static Credit commit_edit(SaveFile *file, Save *next, Date today) {
    Credit credit = store_credit(next, &file->proofs[0], today);
    if (credit < NO_CREDIT) {
        file->error = IM_INVALID;
        return credit;
    }
    file->current = *next;
    save_publish(file);
    return credit;
}

Move save_edit_at(SaveFile *file, unsigned cell, Action action, unsigned value, uint64_t now, Date today) {
    if (!file || !file->ready)
        return BAD_MOVE;
    bool trial = !file->current.credited && game_can_finish_edit(&file->current.game, cell, action);
    Save *next = trial ? begin_edit(file) : &file->current;
    Move result = game_edit_at(&next->game, cell, action, value, now);
    if (result == CHANGED || result == WRONG || result == FULL_WRONG || result == FINISHED) {
        if (!trial)
            save_publish(file);
        else {
            Credit credit = commit_edit(file, next, today);
            if (credit < NO_CREDIT)
                result = credit == CREDIT_NO_DATE ? NO_DATE : BAD_MOVE;
        }
    }
    return result;
}
Move save_edit(SaveFile *file, Action action, unsigned value, uint64_t now, Date today) {
    return file ? save_edit_at(file, file->current.game.board.selected, action, value, now, today) : BAD_MOVE;
}
HintStatus save_hint(SaveFile *file, Hint *hint) {
    if (!file || !file->ready)
        return HINT_INVALID;
    Game *game = &file->current.game;
    unsigned used = game->hint_used;
    HintStatus result = hint_start(game, hint, CHAIN_BUDGET);
    if (used != game->hint_used)
        save_publish(file);
    return result;
}
HintStatus save_apply_hint(SaveFile *file, Hint *hint, uint64_t now, Date today) {
    if (!file || !file->ready)
        return HINT_INVALID;
    if (!hint)
        return HINT_INVALID;
    Save *next = begin_edit(file);
    Hint saved = *hint;
    HintStatus result = hint_apply(&next->game, hint, now);
    if (result == HINT_APPLIED) {
        Credit credit = commit_edit(file, next, today);
        if (credit < NO_CREDIT) {
            *hint = saved;
            result = credit == CREDIT_NO_DATE ? HINT_NO_DATE : HINT_REFUSED;
        }
    }
    return result;
}
