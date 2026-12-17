#pragma once
#include "make.h"
#include <stddef.h>

#define OWN_MAX_TEXT 4096u
typedef enum {
    OWN_READY,
    OWN_NONE,
    OWN_MULTIPLE,
    OWN_INVALID,
    OWN_SEARCH_LIMIT,
    OWN_COMPLETE,
    OWN_STALLED,
    OWN_GRADE_LIMIT,
    OWN_GRADE_INVALID,
    OWN_PARSED,
    OWN_SHORT,
    OWN_EXTRA,
    OWN_CHARACTER,
    OWN_OVERSIZE
} OwnStatus;

typedef struct {
    int level;
    uint8_t solution[81], clash[81];
} OwnResult;

/* Parse an explicit byte span. Only OWN_PARSED replaces the draft. */
OwnStatus own_parse(const char *text, size_t length, uint8_t draft[81]);
/* A distinct result receives every clash. Only OWN_READY publishes a level
   and solution. For live feedback one solver node suffices to find clashes. */
OwnStatus own_check(const uint8_t draft[81], Work work, OwnResult *result);
const char *own_message(OwnStatus status);
