/* The page in windows of every size, from the lowest that Windows can make to a large screen. */
#include "window.h"
#include <impossible/text.h>

#define DIP(n) ((n) * IM_ONE)
/* Where it failed, for the one who reads the log. */
static void tell(const char *what, int w, int h) {
    im_text line = {0};
    im_add(&line, what);
    im_add(&line, " in ");
    im_add_number(&line, w, 1);
    im_add(&line, " x ");
    im_add_number(&line, h, 1);
    im_add(&line, "\n");
    im_print(line.data);
    im_text_free(&line);
}
#define CHECK(x)                                                                                             \
    do {                                                                                                     \
        if (!(x)) {                                                                                          \
            tell("Line", __LINE__, 0);                                                                       \
            return 100;                                                                                      \
        }                                                                                                    \
    } while (0)

static View v;
static Game game;
enum { LONG = 9 * 3600000 + 59 * 60000 + 59000 }; // 9:59:59

enum { SILENT, SHORT, RESULT, RESULT_TWO, HINT, LONG_HINT, ENTERING, PAUSED, SAYINGS };
static void say(int what) {
    message_clear(&v);
    v.entering = false;
    game.paused = what == PAUSED;
    game.elapsed = LONG;
    if (what == SHORT)
        message_say(&v, "Everything is right so far.");
    else if (what == RESULT || what == RESULT_TWO) {
        game.hint_used = what == RESULT_TWO;
        message_result(&v);
        game.hint_used = false;
    } else if (what == HINT || what == LONG_HINT) {
        v.hint.stage = HINT_WHERE;
        im_text text = {0};
        for (int i = 0; i < (what == HINT ? 1 : 16); i++)
            im_add(&text, "In row 6 every other empty square rules out 4. ");
        message_say(&v, text.data);
        v.hint_cell = 52;
        im_text_free(&text);
    } else if (what == ENTERING) {
        v.entering = true;
        message_say(&v, "Type a puzzle, or paste one with Ctrl+V. It is checked before it starts.");
    }
}
static bool within(im_rect a, im_rect b) {
    return a.left >= b.left && a.right <= b.right && a.top >= b.top && a.bottom <= b.bottom;
}
static bool apart(im_rect a, im_rect b) {
    return a.right <= b.left || b.right <= a.left || a.bottom <= b.top || b.bottom <= a.top;
}
static double at_least(double least, double line) {
    line = line * v.text_scale / 100;
    return line > least ? line : least;
}
static im_rect find(const char *name) {
    for (int i = 0; i < v.count; i++)
        if (im_equal(v.nodes[i].name, name))
            return v.nodes[i].box;
    return (im_rect){0};
}
static double high(im_rect r) { return (r.bottom - r.top) / 65536.0; }
/* The width the rule gives, worked out by floating point here and by whole numbers there: all that does not
   grow with the window is as high as its text, with a message of two lines. */
static int rule(int w, int h, double row, double foot) {
    double text = v.text_scale / 100.0;
    double rest = at_least(32, 16) + row + 4 + 8 + high(v.tools) + 8 + 2 + foot + 12 + 12 + 40 * text + 8 +
                  at_least(32, 20) + 12 + (v.hide_counts || v.entering ? 0 : 11 * text - 11);
    double tall = (h - rest) / 1.124;
    int size = (int)(tall > 418 ? tall + 1e-3 : 418);
    return size < w - 32 ? size : w - 32;
}
/* Each text of the page, its size at 100 percent, and whether it follows Windows or the grid. */
static bool texts(void) {
    static const struct {
        const char *name;
        int size, other;
    } known[] = {
        {"New puzzle", 14, 0},  {"Undo", 12, 0},    {"Redo", 12, 0},    {"Erase", 12, 0},
        {"Notes", 12, 0},       {"Check", 12, 0},   {"Hint", 12, 0},    {"Resume", 14, 0},
        {"Close", 14, 0},       {"Cancel", 14, 0},  {"Start", 14, 0},   {"Statistics", 14, 0},
        {"Why?", 14, 0},        {"Easy", 18, 14},   {"Sudoku", 18, 14}, {"Medium", 18, 14},
        {"Hard", 18, 14},       {"Expert", 18, 14}, {"Master", 18, 14}, {"Puzzle of the day", 18, 14},
        {"Your puzzle", 18, 14}};
    im_fixed wide = v.grid.right - v.grid.left;
    for (int i = 0; i < v.count + v.key_count; i++) {
        const Element *e = element(&v, i);
        if (e->digit_size) { // of a key
            if (e->digit_size != (int64_t)wide * 58 / 1000 || e->size)
                return tell(e->name, wide / IM_ONE, e->digit_size), false;
            continue;
        }
        if (!e->size)
            continue;
        int size = -1, other = 0;
        if (e->name == v.clock)
            size = 16;
        else if (e->name == v.place || e->name == v.left)
            size = 12;
        else if (e->name == v.said || e->name == v.strong || e->name == v.hidden)
            size = 14;
        else if (e->owner >= DIGIT_1 && e->name[0] >= '0' && e->name[0] <= '9')
            size = 11;
        for (unsigned k = 0; k < sizeof known / sizeof known[0]; k++)
            if (im_equal(known[k].name, e->name))
                size = known[k].size, other = known[k].other;
        if (e->size != size && e->size != other)
            return tell(e->name, e->size, size), false;
        // The box of a text alone is as high as its line, which grows with it.
        im_rect b = e->caption.right ? e->caption : e->box;
        if (high(b) + 0.01 < e->size * v.text_scale / 100.0)
            return tell(e->name, e->size, (int)v.text_scale), false;
    }
    return true;
}
/* Every text and control beside every other one, or inside its own. */
static bool fits(int w, int h) {
    im_rect window = {0, INT32_MIN / 2, DIP(w), INT32_MAX / 2};
    for (int i = 0; i < v.count + v.key_count; i++) {
        const Element *a = element(&v, i);
        if (a->box.left > a->box.right || !within(a->box, window) || (a->pinned && a->box.bottom > DIP(h)))
            return tell(a->name, w, h), false;
        if (a->name == v.hidden && !within(a->box, v.grid))
            return tell(a->name, w, h), false;
        im_rect own = a->caption.right ? a->caption : a->box;
        if (a->size && !a->wrapped && a->button != NEW_GAME &&
            text_width(&v, a->name, a->face, a->size) > own.right - own.left + 2 * IM_ONE)
            return tell(a->name, w, h), false;
        for (int k = 0; k < i; k++) {
            const Element *b = element(&v, k);
            if (a->pinned != b->pinned || apart(a->box, b->box))
                continue;
            // A text stands in its control, and may stand out at the top as in the drawing.
            bool in = (a->box.left >= b->box.left && a->box.right <= b->box.right) ||
                      (b->box.left >= a->box.left && b->box.right <= a->box.right);
            bool texts = a->pinned && a->size && b->size && !a->button && !b->button;
            if (!in || texts || (a->button && b->button))
                return tell(a->name, w, h), tell(b->name, w, h), false;
        }
    }
    return true;
}
static bool near(im_fixed a, double b) { return a / 65536.0 - b < 0.01 && b - a / 65536.0 < 0.01; }
static int one(int w, int h) {
    v.client_width = DIP(w);
    v.client_height = DIP(h);
    layout(&v); // what is new comes into view first
    v.page.offset = 0;
    layout(&v);
    im_rect room = v.page.room;
    int size = v.grid.right - v.grid.left;
    double title = at_least(32, 16), row = (v.grid.top + v.page.offset) / 65536.0 - 4 - title;
    double foot = high((im_rect){0, find(v.place).top, 0, find(v.left).bottom});
    foot = at_least(40, find(v.left).top > find(v.place).top ? 40 : 20);
    CHECK(row >= 40 && (v.text_scale > 100 || row == 40));
    CHECK(size == DIP(rule(w, h, row, foot)) && size == v.grid.bottom - v.grid.top);
    // The foot stands still while 160 are left between it and the row, and the row always does.
    bool foot_stays = h - title - row - foot >= 160;
    CHECK(v.nodes[0].pinned && v.nodes[v.count - 1 - (v.game->paused ? 2 : 0)].pinned == foot_stays);
    CHECK(near(room.top, title + row) && near(room.bottom, h - (foot_stays ? foot : 0)));
    CHECK(room.bottom - room.top >= DIP(160));
    CHECK(texts());
    CHECK(!v.page.offset || game.paused); // in a pause its button is seen, wherever the page was
    int aside = v.grid.left - (DIP(w) - v.grid.right);
    CHECK(aside <= 0 && aside >= -IM_ONE && v.grid.left >= DIP(16));
    CHECK(fits(w, h));
    // From the first line to the last everything can be brought between the row and the foot.
    im_fixed last = v.digits.bottom;
    if (message_shown(&v))
        last = v.notice.bottom;
    if (!foot_stays)
        last = find(v.left).bottom - DIP(2);
    CHECK(page_scrolls(&v) == (last + DIP(2) > room.bottom + (foot_stays ? 0 : IM_ONE)) || !foot_stays);
    if (game.paused)
        return 0;
    v.page.offset = v.page.limit;
    layout(&v);
    CHECK((message_shown(&v) ? v.notice.bottom : v.digits.bottom) <= room.bottom);
    CHECK(!v.page.limit || v.grid.top / 65536.0 < title + row + 4);
    CHECK(foot_stays || find(v.left).bottom <= DIP(h));
    return 0;
}
static int net(void) {
    for (int state = 0; state < SAYINGS; state++) {
        say(state);
        for (int level = 0; level < 7; level++) {
            v.title = level;
            for (int w = 320 + level % 3; w <= 460; w += state == SILENT || state == RESULT ? 1 : 3) {
                int error = one(w, w % 2 ? 312 : 656);
                if (error)
                    return error;
            }
            for (int w = 460 + level; w <= 3840 && level == state % 7; w += 211)
                for (int h = 312 + level; h <= 2160; h += 103) {
                    int error = one(w, h);
                    if (error)
                        return error;
                }
        }
    }
    v.title = 0;
    say(SILENT);
    v.hide_timer = v.hide_counts = true;
    for (int w = 320; w <= 460; w++)
        CHECK(!one(w, 480));
    v.hide_timer = v.hide_counts = false;
    if (v.text_scale > 100) { // what is beside the grid is higher, and the keys say the number alone at last
        CHECK(!one(450, 656));
        for (int i = 0; i < v.key_count; i++)
            CHECK(v.text_scale < 200 || im_length(v.keys[i].name) != 6 || v.keys[i].size != 11);
        return 0;
    }
    // 1920 x 1080 and the least window, by hand
    CHECK(!one(1920, 1080) && v.grid.left == DIP(614) && v.grid.right == DIP(614 + 692));
    CHECK(!one(320, 320) && v.grid.left == DIP(16) && v.grid.right == DIP(304));
    for (int i = 0; i < v.key_count; i++)
        if (v.keys[i].button >= DIGIT_1 && v.keys[i].button <= DIGIT_9)
            CHECK(v.keys[i].box.right - v.keys[i].box.left >= DIP(29));
    return 0;
}
/* A window of the page's own size and one that a person made as large are the same page. */
static int normal(void) {
    static Element nodes[22], keys[39];
    for (int state = 0; state < SAYINGS; state++) {
        say(state);
        v.own_size = true;
        layout(&v);
        im_rect grid = v.grid;
        int count = v.count, high = v.height;
        memcpy(nodes, v.nodes, sizeof nodes);
        memcpy(keys, v.keys, sizeof keys);
        v.own_size = false;
        v.client_width = DIP(450);
        v.client_height = DIP(high);
        layout(&v);
        CHECK(!page_scrolls(&v) && v.count == count && !memcmp(&grid, &v.grid, sizeof grid));
        for (int i = 0; i < count; i++)
            CHECK(!memcmp(&nodes[i].box, &v.nodes[i].box, sizeof(im_rect)) &&
                  nodes[i].size == v.nodes[i].size);
        for (int i = 0; i < v.key_count; i++)
            CHECK(!memcmp(&keys[i].box, &v.keys[i].box, sizeof(im_rect)));
    }
    return 0;
}
/* What only larger text brings: the level in a line of its own, and the words over the grid in short lines.
 */
static int larger(void) {
    v.text_scale = 225;
    v.client_width = DIP(320);
    v.client_height = DIP(656);
    say(SILENT);
    int title = v.title;
    while (!im_equal(level_names[v.title], "Puzzle of the day"))
        v.title++;
    layout(&v);
    im_rect level = find("Puzzle of the day"), clock = find(v.clock);
    CHECK(level.bottom <= clock.top && level.left == DIP(16) && clock.left == DIP(16));
    CHECK(clock.right < find("Pause (P)").left);
    v.title = title;
    char line[sizeof v.hidden];
    const char *p = "Your puzzle is hidden.", *lines[] = {"Your puzzle is", "hidden."};
    for (int i = 0; i < 2; i++) {
        im_fixed w = 0;
        memset(line, 'x', sizeof line - 1);
        p = cover_line(&v, p, line, &w);
        CHECK(im_equal(line, lines[i]) && w > 0 && w <= v.grid.right - v.grid.left - DIP(16) &&
              (p == NULL) == (i == 1));
    }
    // A finger on a key that the next text size moves has pressed nothing, and one on a key that stays has.
    layout(&v); // the shorter name of the level gives the page more room
    v.pressed = DIGIT_9;
    v.key = 0;
    layout(&v);
    CHECK(v.pressed == DIGIT_9);
    v.text_scale = 100;
    layout(&v);
    CHECK(!v.pressed);
    v.pressed = CELL;
    v.target = 80;
    layout(&v);
    CHECK(v.pressed == CELL);
    v.client_width = DIP(700);
    layout(&v);
    CHECK(!v.pressed);
    return 0;
}
int size_tests(void) {
    if (!view_init(&v, &game))
        return 101;
    v.scale = IM_ONE;
    v.best_ms = LONG + 1000;
    int error = normal();
    v.own_size = false;
    static const unsigned percent[] = {100, 125, 150, 200, 225};
    for (int i = 0; i < 5 && !error; i++) {
        v.text_scale = percent[i];
        error = net();
    }
    error = error ? error : larger();
    v.text_scale = 100;
    game.paused = false;
    view_release(&v);
    return error;
}
