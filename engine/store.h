#pragma once
#include "daily.h"
#include <stddef.h>

#define SAVE_MAX (512u * 1024u)
#define SAVE_EXTENSIONS 16384u
#define SAVE_HEADER 16u

typedef enum { GENERATED, OWN_PUZZLE, DAILY_PUZZLE } Origin;
typedef struct {
    uint64_t solved, clean, best_ms, total_ms;
} Statistics;
typedef struct {
    uint8_t theme, clashes, same, peers, remaining, timer;
    int32_t x, y;
    uint32_t width, height;
} Preferences;
/* Caller-owned, allocate outside the stack. auto_check lives in Game. */
typedef struct {
    Game game;
    Statistics stats[LEVELS];
    Preferences prefs;
    Streak streak;
    Date selected, opened;
    uint32_t seed;
    uint8_t origin, level, credited, minor;
    uint32_t extra_size;
    uint8_t extra[SAVE_EXTENSIONS];
} Save;
typedef enum { STORE_OK, STORE_INVALID, STORE_DAMAGED, STORE_FUTURE, STORE_SHORT } StoreStatus;

/* Reset affects aggregates only. Only a confirmed restart begins a new session. */
void store_reset_stats(Save *save);
int store_restart(Save *save, int confirmed);
Credit store_credit(Save *save, Date today);
int store_average(const Statistics *stats, uint64_t *milliseconds);
StoreStatus store_header(const uint8_t *data, size_t length);
StoreStatus store_encode(const Save *save, uint8_t *data, size_t capacity, size_t *length);
/* Only pass an unchanged successful store_decode result from the same guarded transaction.
   This avoids repeating generation for the same puzzle. All mutable fields are checked anew. */
StoreStatus store_encode_replacing(const Save *save, const Save *verified, uint8_t *data, size_t capacity,
                                   size_t *length);
/* Supply disjoint buffers. Only scratch changes on refusal. */
StoreStatus store_decode(const uint8_t *data, size_t length, Save *out, Save *scratch);
