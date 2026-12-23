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
/* A puzzle this program made or checked itself, with the answer it found. It is never read from a file. */
typedef struct {
    Date selected, opened;
    uint32_t seed;
    uint8_t origin, level, known, clues[81], answer[81];
} Proof;
typedef enum { STORE_OK, STORE_INVALID, STORE_DAMAGED, STORE_FUTURE, STORE_SHORT } StoreStatus;

/* Reset affects aggregates only. Only a confirmed restart begins a new session. */
void store_reset_stats(Save *save);
int store_restart(Save *save, int confirmed);
/* Begin a puzzle that `make` or `daily_make` has just given, or one's own when seed and dates are zero.
   Statistics, days in a row and preferences stay. Writes nothing on refusal. */
int store_begin(Save *save, Origin origin, const Daily *made, Proof *proof);
/* With the proof of this very puzzle it is not made again. Every other field is checked as without it. */
Credit store_credit(Save *save, const Proof *proof, Date today);
int store_average(const Statistics *stats, uint64_t *milliseconds);
StoreStatus store_header(const uint8_t *data, size_t length);
/* What the window needs before the puzzle is proved. Writes nothing but scratch when the bytes are not whole.
 */
int store_preferences(const uint8_t *data, size_t length, Save *scratch, Preferences *out);
StoreStatus store_encode(const Save *save, uint8_t *data, size_t capacity, size_t *length);
/* The proof may be null, or of another puzzle: then this one is made and checked anew. */
StoreStatus store_encode_proved(const Save *save, const Proof *proof, uint8_t *data, size_t capacity,
                                size_t *length);
/* Checksum and fields only. The puzzle, the numbers and the steps in it are not proved. */
StoreStatus store_parse(const uint8_t *data, size_t length, Save *out);
/* Supply disjoint buffers. Only scratch changes on refusal. The proofs are of the session's puzzle and of the
   last other one found in the file. A puzzle that is neither is proved in full and takes the second place. */
StoreStatus store_decode(const uint8_t *data, size_t length, Proof proofs[2], Save *out, Save *scratch);
