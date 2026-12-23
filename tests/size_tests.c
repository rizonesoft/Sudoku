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
/* The width the rule gives, worked out by floating point here and by whole numbers there. */
static int rule(int w, int h) {
    double high = (h - 302) / 1.124;
    int size = (int)(high > 418 ? high + 1e-9 : 418);
    return size < w - 32 ? size : w - 32;
}
/* Every text and control beside every other one, or inside its own. */
static bool fits(int w, int h) {
    im_rect window = {0, INT32_MIN / 2, DIP(w), INT32_MAX / 2};
    for (int i = 0; i < v.count + v.key_count; i++) {
        const Element *a = element(&v, i);
        if (a->box.left > a->box.right || !within(a->box, window) || (a->pinned && a->box.bottom > DIP(h)))
            return tell(a->name, w, h), false;
        if (a->pinned && a->size && a->caption.right &&
            text_width(&v, a->name, a->face, a->size) > a->caption.right - a->caption.left)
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
static int one(int w, int h) {
    v.client_width = DIP(w);
    v.client_height = DIP(h);
    layout(&v); // what is new comes into view first
    v.page.offset = 0;
    layout(&v);
    im_rect room = page_room(&v);
    int size = v.grid.right - v.grid.left;
    CHECK(size == DIP(rule(w, h)) && size == v.grid.bottom - v.grid.top &&
          v.grid.top == DIP(76) - v.page.offset);
    CHECK(!v.page.offset || game.paused); // in a pause its button is seen, wherever the page was
    int aside = v.grid.left - (DIP(w) - v.grid.right);
    CHECK(aside <= 0 && aside >= -IM_ONE && v.grid.left >= DIP(16));
    CHECK(fits(w, h));
    // From the first line to the last everything can be brought between the row and the foot.
    im_fixed last = v.digits.bottom;
    if (message_shown(&v))
        last = v.notice.bottom;
    CHECK(page_scrolls(&v) == (last + DIP(2) > room.bottom));
    if (game.paused)
        return 0;
    v.page.offset = v.page.limit;
    layout(&v);
    CHECK((message_shown(&v) ? v.notice.bottom : v.digits.bottom) <= room.bottom);
    CHECK(!v.page.limit || v.grid.top < DIP(76));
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
int size_tests(void) {
    if (!view_init(&v, &game))
        return 101;
    v.scale = IM_ONE;
    v.best_ms = LONG + 1000;
    int error = normal();
    v.own_size = false;
    if (!error)
        error = net();
    game.paused = false;
    view_release(&v);
    return error;
}
