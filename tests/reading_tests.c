/* What Statistics and How to play say, and that all of it can be reached at every size. */
#include "flow_fixture.h"

static Reading reading;
static const char *value(int line) { return reading.lines[line].value; }
enum { TOTAL = LEVELS + 1, CLEAN, ROW };

/* The expected texts are worked out by hand. */
static int numbers(void) {
    static Save s;
    Date day = {2026, 12, 17};
    reading_help(&reading);
    CHECK(reading.below && reading.whole);
    reading_statistics(&reading, &s, &day);
    CHECK(!reading.below && !reading.whole); // nothing of the other dialog stays
    CHECK(reading.count == LEVELS + 4 && im_equal(reading.lines[0].text, "Level"));
    CHECK(im_equal(value(0), "Best · Average"));
    for (int i = 0; i < LEVELS; i++)
        CHECK(im_equal(reading.lines[i + 1].text, level_names[i]) && im_equal(value(i + 1), "Not yet"));
    CHECK(im_equal(reading.lines[TOTAL].text, "Solved") && im_equal(value(TOTAL), "0"));
    CHECK(im_equal(reading.lines[CLEAN].text, "Solved without a hint") && im_equal(value(CLEAN), "0"));
    CHECK(im_equal(reading.lines[ROW].text, "Puzzles of the day in a row") && im_equal(value(ROW), "0"));
    s.stats[EASY] = (Statistics){1, 0, 252999, 252999};      // one puzzle
    s.stats[MEDIUM] = (Statistics){3, 2, 60000, 185999};     // 61.999 seconds on average
    s.stats[MASTER] = (Statistics){2, 2, 3599999, 11999998}; // 1:39:59
    s.streak = (Streak){ordinal(day), 5};
    reading_statistics(&reading, &s, &day);
    CHECK(im_equal(value(EASY + 1), "04:12 · 04:12") && im_equal(value(MEDIUM + 1), "01:00 · 01:01"));
    CHECK(im_equal(value(HARD + 1), "Not yet") && im_equal(value(MASTER + 1), "59:59 · 99:59"));
    CHECK(im_equal(value(TOTAL), "6") && im_equal(value(CLEAN), "4") && im_equal(value(ROW), "5"));
    static const struct {
        Date day;
        const char *row;
    } days[] = {{{2026, 12, 18}, "5"}, {{2026, 12, 19}, "0"}, {{2026, 12, 16}, "5"}, {{2027, 1, 1}, "0"}};
    for (int i = 0; i < 4; i++) { // the next day, a missed one, a clock set back
        reading_statistics(&reading, &s, &days[i].day);
        CHECK(im_equal(value(ROW), days[i].row));
    }
    reading_statistics(&reading, &s, NULL);
    CHECK(im_equal(value(ROW), "5"));
    for (int i = 0; i < LEVELS; i++) // the largest that the file can hold
        s.stats[i] = (Statistics){UINT64_MAX, UINT64_MAX, 1, UINT64_MAX};
    s.stats[HARD] = (Statistics){1, 1, UINT64_MAX, UINT64_MAX};
    s.streak = (Streak){3652059, 3652059};
    reading_statistics(&reading, &s, NULL);
    CHECK(im_equal(value(EASY + 1), "00:00 · 00:00") && im_equal(value(ROW), "3652059"));
    CHECK(im_equal(value(HARD + 1), "307445734561825:51 · 307445734561825:51"));
    CHECK(im_equal(value(TOTAL), "18446744073709551615") && im_equal(value(CLEAN), value(TOTAL)));
    return 0;
}

static uint32_t pixels[2][1350 * 3600];
static Style style;
static int lowest; /* the height of the window, when it is not the page's own */
static im_surface page(int i) {
    return (im_surface){.pixels = pixels[i],
                        .stride = scaled(450, view.scale),
                        .width = scaled(450, view.scale),
                        .height = scaled(lowest ? lowest : view.height, view.scale),
                        .scale = view.scale};
}
static bool drawn(int i) {
    im_surface s = page(i);
    return render(&view, &s, &style, true, false);
}
static bool inside(im_rect a, im_rect b) {
    return a.left >= b.left && a.right <= b.right + IM_ONE && a.top >= b.top - IM_ONE &&
           a.bottom <= b.bottom + IM_ONE;
}
static bool wheel(int steps) {
    im_rect r = view.question.dialog.layout.content;
    Command c;
    return window_event(&view,
                        &(im_event){.kind = IM_POINTER_WHEEL,
                                    .x = scaled(r.left / IM_ONE + 5, view.scale),
                                    .y = scaled((r.top + r.bottom) / (2 * IM_ONE) + title_height(&view) / IM_ONE, view.scale),
                                    .dy = 120 * steps},
                        &c) &&
           !c;
}
static im_pointer_kind touches = IM_POINTER_KIND_TOUCH; /* a finger, or a pen */
static bool finger(im_event_kind kind, int y) {
    im_rect r = view.question.dialog.layout.content;
    Command c;
    return window_event(
               &view,
               &(im_event){.kind = kind,
                           .pointer_kind = touches,
                           .pointer_id = 7,
                           .x = scaled(r.left / IM_ONE + 5, view.scale),
                           .y = scaled((r.top + r.bottom) / (2 * IM_ONE) + title_height(&view) / IM_ONE + y, view.scale)},
               &c) &&
           !c;
}
/* From the first line, with one way of scrolling alone, until the last is in view. */
static bool reaches(int way) {
    const im_content_dialog *d = &view.question.dialog;
    if (!key(36) || d->offset)
        return false;
    touches = way == 5 ? IM_POINTER_KIND_PEN : IM_POINTER_KIND_TOUCH;
    if (way == 5)
        way = 1;
    for (int n = 0; n < 60 && d->offset < d->layout.limit; n++)
        if (way == 0   ? !wheel(-1)
            : way == 1 ? !finger(IM_TOUCH_DOWN, 8) || !finger(IM_TOUCH_MOVE, -8) || !finger(IM_TOUCH_UP, -8)
                       : !key((int[]){40, 34, 35}[way - 2]))
            return false;
    if (d->offset != d->layout.limit)
        return false;
    Element parts[QUESTION_NODES];
    const Element *last = &parts[question_elements(&view, parts) - 1];
    while (last->button)
        last--;
    im_fixed down = title_height(&view), line = 20 * IM_ONE * (int)view.text_scale / 100;
    return last->box.bottom <= d->layout.commands.top + down &&
           last->box.bottom - line >= d->layout.content.top + down - IM_ONE;
}
/* In a low window the title and the buttons stay, and between them is always a line of the text. */
static int low(void) {
    static const unsigned sizes[] = {100, 150, 225};
    int scrolled = 0;
    for (int n = 0; n < 6 * 12; n++) {
        CHECK(fresh());
        view.scale = IM_ONE;
        view.text_scale = sizes[n % 3];
        lowest = 260 + n / 6 * 20;
        im_fixed line = 20 * IM_ONE * (int)view.text_scale / 100;
        CHECK(send(n / 3 % 2 ? PICK_HELP : PICK_STATISTICS) && drawn(0));
        const im_dialog_layout *l = &view.question.dialog.layout;
        CHECK(l->content.bottom - l->content.top >= line && l->content.bottom <= l->commands.top);
        CHECK(l->title.top >= l->bounds.top + 8 * IM_ONE && l->title.bottom <= l->content.top);
        CHECK(l->bounds.top >= 4 * IM_ONE &&
              l->bounds.bottom + title_height(&view) + 4 * IM_ONE <= lowest * IM_ONE);
        Element parts[QUESTION_NODES];
        question_elements(&view, parts);
        im_rect title = parts[3].box;
        for (int way = 0; way < 5 && l->limit; way++) {
            scrolled++;
            CHECK(reaches(way) && (way || drawn(1))); // the picture at the end is painted once
            question_elements(&view, parts);
            CHECK(!memcmp(&parts[3].box, &title, sizeof title)); // it stays
        }
        CHECK(key(27) && !question_shown(&view));
    }
    CHECK(scrolled > 100);
    lowest = 0;
    return 0;
}
/* Every word has its room, nothing lies over another, and the last line can be brought into view. */
static int fits(void) {
    static const int scales[] = {IM_ONE, IM_ONE * 3 / 2, IM_ONE * 3};
    static const unsigned sizes[] = {100, 150, 225};
    int scrolled = 0;
    for (int n = 0; n < 36; n++) {
        CHECK(fresh());
        im_appearance system;
        im_appearance_defaults(&system);
        if (n / 18)
            system.palette.theme = IM_CONTRAST;
        appearance(&style, &system, n / 18 ? FOLLOW_WINDOWS : USE_LIGHT);
        view.scale = scales[n / 6 % 3];
        view.text_scale = sizes[n / 2 % 3];
        view.client_height = view.height * IM_ONE;
        memset(file.current.stats, 0, sizeof file.current.stats);
        file.current.stats[EASY] = (Statistics){9, 9, 359999000, 9 * 359999000ull}; // almost a hundred hours
        CHECK(send(n % 2 ? PICK_HELP : PICK_STATISTICS) && drawn(0));
        const im_content_dialog *d = &view.question.dialog;
        const im_dialog_layout *l = &d->layout;
        im_fixed limit = l->limit;
        scrolled += limit > 0;
        CHECK(l->bounds.top >= 12 * IM_ONE && l->bounds.bottom <= (view.height - 12) * IM_ONE - title_height(&view));
        CHECK(l->title.bottom <= l->content.top && l->content.bottom < l->commands.top);
        CHECK(l->content.bottom - l->content.top >= 40 * IM_ONE);
        for (int end = 0; end < 2; end++) {
            Element parts[QUESTION_NODES];
            int count = question_elements(&view, parts), buttons = 0, seen = 0;
            CHECK(count <= QUESTION_NODES);
            im_rect room = l->content, last = {0};
            room.top += title_height(&view) - d->offset;
            room.bottom += title_height(&view) - d->offset + limit;
            for (int i = 4; i < count; i++) {
                const Element *e = &parts[i];
                if (e->button) {
                    buttons++;
                    CHECK(e->box.bottom <= (l->bounds.bottom + title_height(&view)));
                    continue;
                }
                seen++;
                CHECK(inside(e->box, room) && e->box.right > e->box.left && e->box.bottom > e->box.top);
                if (e->face == SEMIBOLD) // a value lies beside its name or below it
                    CHECK(e->box.left >= last.right || e->box.top >= last.bottom - IM_ONE);
                else if (e->face == REGULAR && n % 2 == 0 && seen > 1)
                    CHECK(e->box.top >= last.bottom - IM_ONE);
                last = e->box;
            }
            if (end == 0 && n % 2 == 0) // a name keeps two fifths of the line, or stands alone in it
                CHECK((parts[7].box.left < l->content.left + IM_ONE) == (n / 2 % 3 == 2));
            CHECK(seen == (n % 2 ? 7 : 18) && buttons == (n % 2 ? 1 : 2));
            if (end)
                CHECK(last.bottom <=
                      l->content.bottom + title_height(&view) + IM_ONE); // the last line is seen
            else if (limit) {
                CHECK(last.bottom > l->content.bottom + title_height(&view) && !d->offset);
                CHECK(key(38) && !d->offset && key(40) && d->offset > 0 && drawn(1));
                im_surface s = page(0);
                im_rect title = device_box(l->title, view.scale),
                        end_of = device_box(l->commands, view.scale);
                int down = scaled(title_height(&view), view.scale) / IM_ONE, changed = 0;
                for (int y = 0; y < s.height; y++)
                    if (memcmp(pixels[0] + y * s.stride, pixels[1] + y * s.stride, (size_t)s.width * 4)) {
                        changed++; // only what is between the title and the buttons moves
                        CHECK(y >= title.bottom / IM_ONE + down && y < end_of.top / IM_ONE + down);
                    }
                // Beside the text a thin bar says how far it is, and it has moved.
                int x = scaled(l->content.right / IM_ONE + 13, view.scale), bar = 0;
                for (int y = title.bottom / IM_ONE + down; y < end_of.top / IM_ONE + down; y++)
                    bar += pixels[0][y * s.stride + x] != pixels[1][y * s.stride + x];
                CHECK((bar > 0) == (limit > 24 * IM_ONE));
                CHECK(changed > 0 && key(36) && !d->offset && wheel(-1) && d->offset > 0);
                CHECK(wheel(100) && !d->offset && key(34) && d->offset > 0 && key(33) && !d->offset);
                CHECK(finger(IM_TOUCH_DOWN, 0) && finger(IM_TOUCH_MOVE, -15) && finger(IM_TOUCH_UP, -15));
                CHECK(d->offset > 0 && d->offset <= limit && question_shown(&view));
                for (int way = 0; way < 6; way++)
                    CHECK(reaches(way));
                CHECK(key(35) && key(40) && d->offset == limit && wheel(-100) && d->offset == limit &&
                      drawn(1));
            } else
                CHECK(key(35) && !d->offset && wheel(-1) && !d->offset);
        }
        CHECK(key(27) && !question_shown(&view));
    }
    CHECK(scrolled >= 6);
    CHECK(!low());
    // A text that grows and shrinks again while the dialog is open.
    view.scale = IM_ONE;
    view.text_scale = 225;
    CHECK(send(PICK_HELP) && drawn(0) && key(35) && view.question.dialog.offset > 0);
    view.text_scale = 100;
    CHECK(drawn(0) && !view.question.dialog.offset && key(13) && !question_shown(&view));
    return 0;
}

int im_main(void) {
    static int (*const parts[])(void) = {numbers, fits};
    if (!view_init(&view, &file.current.game))
        return 1;
    flow = (Flow){.view = &view, .file = &file, .now = now, .maker = {.fill = fill, .day = day}};
    view.menus.today = today;
    view.text_scale = 100;
    view.client_width = 450 * IM_ONE;
    for (unsigned i = 0; i < sizeof parts / sizeof parts[0]; i++) {
        int line = parts[i]();
        if (line) {
            im_text t = {0};
            im_add(&t, "tests/reading_tests.c:");
            im_add_number(&t, line, 1);
            im_add(&t, "\n");
            im_print(t.data);
            return 1;
        }
    }
    return 0;
}
