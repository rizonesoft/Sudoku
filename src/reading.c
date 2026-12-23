/* The words of the two dialogs that are only read. */
#include "reading.h"

static ReadLine *line(Reading *r, int above) {
    ReadLine *l = &r->lines[r->count++];
    *l = (ReadLine){.above = above};
    return l;
}
static ReadLine *named(Reading *r, const char *name, const char *value) {
    ReadLine *l = line(r, r->count ? 6 : 0);
    l->text = name;
    l->value = value;
    return l;
}
static const char *number(Reading *r, uint64_t n) {
    char *s = r->values[r->used++];
    clock_number(s, n, 1);
    return s;
}
static const char *times(Reading *r, const Statistics *stats) {
    uint64_t average;
    if (!store_average(stats, &average))
        return "Not yet";
    char *s = r->values[r->used++], *end = clock_time(s, stats->best_ms);
    for (const char *p = " · "; *p; p++)
        *end++ = *p;
    clock_time(end, average);
    return s;
}

void reading_statistics(Reading *r, const Save *s, const Date *today) {
    *r = (Reading){0};
    uint64_t solved = 0, clean = 0;
    named(r, "Level", "Best · Average");
    for (int i = 0; i < LEVELS; i++) {
        named(r, level_names[i], times(r, &s->stats[i]));
        solved = solved > UINT64_MAX - s->stats[i].solved ? UINT64_MAX : solved + s->stats[i].solved;
        clean = clean > UINT64_MAX - s->stats[i].clean ? UINT64_MAX : clean + s->stats[i].clean;
    }
    ReadLine *l = named(r, "Solved", number(r, solved));
    l->above = 29;
    l->rule = true;
    named(r, "Solved without a hint", number(r, clean));
    named(r, "Puzzles of the day in a row",
          number(r, today ? daily_count(s->streak, *today) : s->streak.count));
}

void reading_help(Reading *r) {
    static const struct {
        const char *strong, *text;
        int above;
    } help[] = {
        {NULL, "Fill every row, column and box with the digits 1 to 9, each exactly once.", 0},
        {"Notes (N)", "writes small candidates.", 10},
        {"Hint (H)", "shows where to look, then why, then the digit.", 0},
        {"Double-click a digit", "to lock it and place it square by square.", 0},
        {"Ctrl+Z", "takes back any step.", 0},
        {NULL, "Every puzzle has exactly one solution and never needs a guess.", 10},
    };
    *r = (Reading){.below = 10,
                   .whole =
                       "writes small candidates. shows where to look, then why, then the digit. to lock it "
                       "and place it square by square. takes back any step."};
    for (unsigned i = 0; i < sizeof help / sizeof help[0]; i++) {
        ReadLine *l = line(r, help[i].above);
        l->strong = help[i].strong;
        l->text = help[i].text;
    }
}
