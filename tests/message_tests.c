/* The words, lines, buttons and life of the message under the keys. */
#include "window.h"
#include <impossible/text.h>

#define DIP(x) ((x) * IM_ONE)

static View v;
static Game game;

static const Element *named(const char *name) {
    for (int i = 0; i < v.count; i++)
        if (im_equal(v.nodes[i].name, name))
            return &v.nodes[i];
    return NULL;
}
static bool says(const char *strong, const char *text) {
    return im_equal(v.strong, strong) && im_equal(v.said, text);
}
/* Exactly these buttons, in the message and to the keyboard. */
static bool offers(bool close, bool next, bool result) {
    layout(&v);
    const bool want[] = {close, next, result, result};
    const char *names[] = {"Close", v.hint.stage ? hint_button(v.hint.stage) : NULL, "Statistics",
                           "New puzzle"};
    for (int i = 0; i < 4; i++) {
        Command c = SAY_CLOSE + i;
        const Element *e = NULL;
        for (int k = 0; k < v.count; k++)
            if (v.nodes[k].button == c)
                e = &v.nodes[k];
        if (message_has(&v, c) != want[i] || key_available(&v, c) != want[i] || !e == want[i] ||
            (e && (!im_equal(e->name, names[i]) || e->box.left < v.notice.left ||
                   e->box.right > v.notice.right || e->box.bottom > v.notice.bottom)))
            return false;
    }
    return true;
}

static bool words(void) {
    static const struct {
        unsigned wrong;
        int first;
        const char *text;
    } checks[] = {{0, 0, "Everything is right so far."},
                  {1, 0, "One number is wrong. The first is at row 1, column 1."},
                  {2, 80, "2 numbers are wrong. The first is at row 9, column 9."},
                  {51, 13, "51 numbers are wrong. The first is at row 2, column 5."}};
    for (unsigned i = 0; i < sizeof checks / sizeof checks[0]; i++) {
        v.check = (Check){checks[i].wrong, checks[i].first};
        message_check(&v);
        if (!says("", checks[i].text) || !offers(true, false, false) || v.height != 752)
            return false;
    }
    static const struct {
        Move move;
        const char *text;
    } moves[] = {{FIXED_CELL, "That number is part of the puzzle."},
                 {OCCUPIED, "Erase the number before adding notes."},
                 {WRONG, "That number does not fit here."},
                 {NO_DATE, "Windows gave no date. Place the last number again."},
                 {BAD_MOVE, "This result could not be saved."},
                 {FULL_WRONG, "One number is wrong. The first is at row 1, column 1."}};
    v.check = (Check){1, 0};
    for (unsigned i = 0; i < sizeof moves / sizeof moves[0]; i++) {
        message_clear(&v);
        v.move = moves[i].move;
        message_move(&v);
        if (!says("", moves[i].text) || !offers(true, false, false))
            return false;
    }
    message_clear(&v);
    v.move = CHANGED;
    message_move(&v);
    return !message_shown(&v) && offers(false, false, false) && v.height == 656 && !v.notice.bottom;
}

static bool results(void) {
    static const struct {
        int level;
        uint64_t elapsed, best;
        const char *strong, *text;
    } ends[] = {{0, 476000, 252000, "Solved in 07:56.", "Your best Easy time is 04:12."},
                {4, 476000, 476000, "Solved in 07:56.", "That is your best Master time."},
                {1, 476000, 476001, "Solved in 07:56.", "That is your best Medium time."},
                {3, 3600000, 59000, "Solved in 60:00.", "Your best Expert time is 00:59."},
                {0, 0, 0, "Solved in 00:00.", "That is your best Easy time."}, // one square of an own puzzle
                {0, 476000, 0, "Solved in 07:56.", "Your best Easy time is 00:00."},
                {0, 476000, NO_BEST, "Solved in 07:56.", " "},
                {-1, 476000, NO_BEST, "Solved in 07:56.", " "}};
    message_result(&v);
    if (message_shown(&v)) // nothing is solved
        return false;
    game.board.solved = true;
    bool good = true;
    for (unsigned i = 0; good && i < sizeof ends / sizeof ends[0]; i++) {
        v.level = ends[i].level;
        game.elapsed = ends[i].elapsed;
        v.best_ms = ends[i].best;
        message_result(&v);
        good = says(ends[i].strong, ends[i].text) && offers(false, false, true);
    }
    game.board.solved = false;
    message_clear(&v);
    return good;
}

static void copy(const char *text) {
    int n = 0;
    for (; text[n]; n++)
        v.hint.text[n] = text[n];
    v.hint.text[n] = 0;
}
static bool hints(void) {
    static const HintStatus steps[] = {HINT_WHERE, HINT_WHY, HINT_PLACE, HINT_REMOVE};
    for (int i = 0; i < 4; i++) {
        v.hint.stage = steps[i];
        v.hint.target = 52;
        copy("The digit is 7.");
        message_hint(&v, steps[i]);
        // Only the digit to place is strong.
        if (!says(steps[i] == HINT_PLACE ? "7" : "", "The digit is 7.") || v.hint_cell != 52 ||
            !offers(true, true, false))
            return false;
    }
    // A last number refused for its date keeps the step, and none of its words is strong.
    v.hint.stage = HINT_PLACE;
    message_hint(&v, HINT_REFUSED);
    if (!says("", "This result could not be saved.") || v.hint_cell != 52)
        return false;
    message_hint(&v, HINT_NO_DATE);
    if (!says("", "Windows gave no date. Place the last number again.") || v.hint_cell != 52 ||
        !offers(true, true, false))
        return false;
    static const struct {
        HintStatus status;
        const char *text;
    } ends[] = {{HINT_LIMIT, "No next step was found."},
                {HINT_STALLED, "No next step was found."},
                {HINT_INVALID, "This hint could not be shown."},
                {HINT_CONTRADICTION, "This hint could not be shown."},
                {HINT_SOLVED, ""},
                {HINT_PAUSED, ""},
                {HINT_APPLIED, ""}};
    for (unsigned i = 0; i < sizeof ends / sizeof ends[0]; i++) {
        v.hint.stage = HINT_WHY;
        v.hint.target = v.hint_cell = 52;
        message_hint(&v, ends[i].status);
        bool shown = ends[i].text[0];
        if (!says("", ends[i].text) || v.hint_cell != -1 || v.hint.target != -1 ||
            !offers(shown, false, false))
            return false;
    }
    return true;
}

/* Every line adds 20 to the card and the window, holds as many words as fit, and moves nothing above. */
static int up(int a, int b) { return (a + b - 1) / b; }
static bool tall(int count) {
    message_hint(&v, HINT_WHY);
    layout(&v);
    return v.height == 732 + 20 * count && v.notice.bottom - v.notice.top == DIP(64 + 20 * count);
}
static bool lines(void) {
    im_rect digits = v.digits;
    v.hint.stage = HINT_WHY;
    v.hint.target = 0;
    im_fixed letter = text_width(&v, "n", REGULAR, 14), space = text_width(&v, " ", REGULAR, 14);
    int row = (DIP(390) + space) / (4 * letter + space), wide = DIP(390) / letter;
    char *s = v.hint.text;
    for (int words = 1; words * 5 < HINT_TEXT; words++) {
        for (int k = 0; k < 5; k++)
            s[words * 5 - 5 + k] = k < 4 ? 'n' : ' ';
        s[words * 5 - 1] = 0;
        if (!tall(up(words, row)) || memcmp(&digits, &v.digits, sizeof digits))
            return false;
        s[words * 5 - 1] = ' ';
    }
    // A word wider than the line goes on in the next.
    for (int n = 1; n < 300; n++) {
        s[n - 1] = 'n';
        s[n] = 0;
        if (!tall(up(n, wide)))
            return false;
    }
    return true;
}

/* Tab goes from the digits to the message and round. Enter and Space send its commands. */
static bool keys(void) {
    v.hint.stage = HINT_WHY;
    v.hint.target = 0;
    copy("Because.");
    message_hint(&v, HINT_WHY);
    layout(&v);
    im_event tab = {.kind = IM_KEY_DOWN, .key = 9},
             back = {.kind = IM_KEY_DOWN, .key = 9, .mods = IM_MOD_SHIFT};
    v.focus = DIGIT_9;
    static const Command order[] = {SAY_CLOSE, SAY_NEXT, DIFFICULTY};
    for (int i = 0; i < 3; i++)
        if (handle(&v, &tab) || v.focus != order[i])
            return false;
    if (handle(&v, &back) || v.focus != SAY_NEXT)
        return false;
    for (int key = 13; key <= 32; key += 19) {
        Command c = handle(&v, &(im_event){.kind = IM_KEY_DOWN, .key = key});
        if (!c)
            c = handle(&v, &(im_event){.kind = IM_KEY_UP, .key = key});
        if (c != SAY_NEXT)
            return false;
    }
    // A message that goes leaves the keyboard to the grid, where its ring shows, and a mouse leaves no ring.
    for (int by_key = 0; by_key < 2; by_key++) {
        Hint kept = v.hint;
        v.focus = SAY_CLOSE;
        v.keyboard = by_key;
        v.grid_keyboard = false;
        message_clear(&v);
        layout(&v);
        if (v.focus || v.grid_keyboard != by_key)
            return false;
        v.hint = kept;
        message_hint(&v, HINT_WHY);
        layout(&v);
    }
    v.grid_keyboard = false;
    // Each device presses each button once.
    const Element *next = named("Show digit");
    if (!next)
        return false;
    im_rect r = next->box;
    for (int device = 0; device <= 2; device++) {
        bool touch = device != IM_POINTER_KIND_MOUSE; // Windows gives a pen as a contact too
        im_event e = {.kind = touch ? IM_TOUCH_DOWN : IM_POINTER_DOWN,
                      .pointer_kind = (im_pointer_kind)device,
                      .pointer_id = 3,
                      .mouse_button = device ? 0 : IM_MOUSE_BUTTON_PRIMARY,
                      .x = (r.left + r.right) / 2 / IM_ONE,
                      .y = (r.top + r.bottom) / 2 / IM_ONE};
        im_event up = e;
        up.kind = touch ? IM_TOUCH_UP : IM_POINTER_UP;
        if (handle(&v, &e))
            return false;
        layout(&v);
        next = named("Show digit"); // under the press its letters are those of every pressed button
        if (next->ink != SECONDARY || handle(&v, &up) != SAY_NEXT || handle(&v, &up))
            return false;
        layout(&v);
        next = named("Show digit");
        if (next->ink != ACTION_TEXT)
            return false;
    }
    message_clear(&v);
    layout(&v);
    return !message_has(&v, SAY_CLOSE);
}

/* A plain button at rest has a darker line at its foot in the light theme, as Windows' own buttons have. */
static bool edge(void) {
    static uint32_t pixels[40 * 60];
    im_surface s = {.pixels = pixels, .width = 60, .height = 40, .stride = 60, .scale = IM_ONE};
    im_appearance system;
    im_appearance_defaults(&system);
    Style style;
    appearance(&style, &system, USE_LIGHT);
    s.palette = style.palette;
    for (int i = 0; i < 40 * 60; i++)
        pixels[i] = style.colour[BASE];
    plain_button(&s, &style, (im_rect){DIP(5), DIP(5), DIP(55), DIP(35)}, IM_REST);
    int foot = 0, side = 0;
    for (int y = 30; y < 40; y++) {
        int light = pixels[y * 60 + 30] >> 8 & 255;
        foot = !foot || light < foot ? light : foot;
    }
    for (int x = 0; x < 10; x++) {
        int light = pixels[20 * 60 + x] >> 8 & 255;
        side = !side || light < side ? light : side;
    }
    return foot + 10 < side;
}
/* The letters of a line stand on a whole pixel: 15 above and 4 below it at 14, which leaves the odd one over.
 */
static bool foot(void) {
    const im_font *font = &v.fonts.face[REGULAR];
    return text_foot(font, DIP(14), 0, DIP(20)) == DIP(15) &&
           text_foot(font, DIP(16), IM_ONE / 4, DIP(20) + IM_ONE / 4) == DIP(16);
}

/* The card is outlined on all four sides, a pixel wide, in both themes. */
static bool card(void) {
    enum { W = 450, H = 752 };
    static uint32_t pixels[W * H];
    im_appearance system;
    im_appearance_defaults(&system);
    im_surface s = {.pixels = pixels, .width = W, .height = H, .stride = W, .scale = IM_ONE};
    v.check = (Check){0};
    message_check(&v);
    bool good = true;
    for (int theme = USE_LIGHT; good && theme <= USE_DARK; theme++) {
        Style style;
        appearance(&style, &system, theme);
        s.palette = style.palette;
        good = render(&v, &s, &style, true, false);
        im_rect b = {(v.notice.left + IM_ONE / 2) / IM_ONE, (v.notice.top + IM_ONE / 2) / IM_ONE,
                     (v.notice.right + IM_ONE / 2) / IM_ONE - 1, (v.notice.bottom + IM_ONE / 2) / IM_ONE - 1};
        int x = (b.left + b.right) / 2 - 60, y = (b.top + b.bottom) / 2;
        const int at[4][4] = {{b.left, y, 1, 0}, {b.right, y, -1, 0}, {x, b.top, 0, 1}, {x, b.bottom, 0, -1}};
        for (int i = 0; good && i < 4; i++) {
            const uint32_t *p = &pixels[at[i][1] * W + at[i][0]];
            int step = at[i][3] * W + at[i][2];
            int line = p[0] >> 8 & 255, inside = p[step] >> 8 & 255, next = p[2 * step] >> 8 & 255;
            good = line + 3 < inside && inside - next < 3 && next - inside < 3;
        }
    }
    message_clear(&v);
    layout(&v);
    return good;
}

int message_tests(void) {
    if (!view_init(&v, &game))
        return 140;
    layout(&v);
    if (!words())
        return 141;
    if (!results())
        return 142;
    if (!hints())
        return 143;
    if (!lines())
        return 144;
    if (!keys())
        return 145;
    if (!edge())
        return 146;
    if (!foot())
        return 147;
    if (!card())
        return 148;
    return 0;
}
