#pragma once
#include "store.h"
#include "window.h"

/* What Statistics and How to play tell. Without a date from Windows the days in a row are those of the file.
 */
void reading_statistics(Reading *r, const Save *s, const Date *today);
void reading_help(Reading *r);
