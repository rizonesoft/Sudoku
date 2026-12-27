/* The page as a screen reader has it: what is told of each part, what a client can do with it alone, what it
   is refused, and what is said. The program's own entry point is here, with a window that is not there. */
#include "window.h"
#include <impossible/text.h>
#include <impossible/file.h>
#include <impossible/clipboard.h>
#include <impossible/thread.h>
#include <impossible/window.h>

static const char *folder;
im_result test_folder(const char *name, char **out);
im_result test_folder(const char *name, char **out) {
    (void)name;
    im_text t = {0};
    im_add(&t, folder);
    *out = t.data;
    return t.failed ? IM_NO_MEMORY : IM_OK;
}
#define im_main program_main
#define im_window_invalidate(win, l, t, r, b) ((void)(win), (void)((l) + (t) + (r) + (b)), true)
#define im_window_close close_window
#define im_clock_local_date read_date
#define im_window_set_theme_mode set_theme
static bool closed;
static int themes;
static bool close_window(im_window *win) { return win && (closed = true); }
static im_status read_date(im_local_date *out);
static bool set_theme(im_window *win, im_window_theme_mode mode) { return win && ++themes && mode < 3; }
#include "../src/main.c"
#undef im_main
#undef im_clock_local_date

#define CHECK(x)                                                                                             \
    do {                                                                                                     \
        if (!(x))                                                                                            \
            return __LINE__;                                                                                 \
    } while (0)

static im_window window;
static Date day_now = {2026, 12, 17};
static im_status read_date(im_local_date *out) {
    *out = (im_local_date){.year = day_now.year, .month = day_now.month, .day = day_now.day};
    return day_now.year ? IM_STATUS_OK : IM_ERR_CLOCK;
}
static bool test_day(Date *d) {
    *d = day_now;
    return true;
}
static int saves;
static void count_save(Preferences *p) {
    (void)p;
    saves++;
}
/* Every puzzle is an easy one, so that none takes long. */
static MakeStatus trouble;
static MakeStatus fill(Stock *stock, int level) {
    static Stock easy;
    easy.next = stock->next;
    easy.count[EASY] = 0;
    MakeStatus status = trouble != MAKE_OK ? trouble : stock_idle(&easy, EASY);
    if (status == MAKE_OK) {
        Puzzle p = easy.slots[EASY][0];
        p.level = level;
        stock->slots[level][stock->count[level]++] = p;
    }
    stock->next = easy.next > stock->next ? easy.next : stock->next + 1;
    return status;
}
static MakeStatus one_day(Date selected, Date opened, uint32_t attempts, Daily *out) {
    (void)attempts;
    static Stock stock;
    stock_init(&stock, 77 + (uint32_t)ordinal(selected));
    MakeStatus status = stock_idle(&stock, EASY);
    if (status == MAKE_OK)
        *out = (Daily){.selected = selected, .opened = opened, .puzzle = stock.slots[EASY][0]};
    return status;
}

/* A step that did not work says which it was. */
static bool did(bool ok, const char *what, const char *name) {
    if (!ok) {
        im_print(what);
        im_print(name);
        im_print("\n");
    }
    return ok;
}
/* What the bridge would send. */
static char heard[8192];
static int focuses, choices, changes[32], dead;
static im_peer_id told_focus, told_choice;
static bool refused;
static im_peer_id meddled;
static bool meddle; // the listener asks for something while the page is still being told
static void listen(im_peer_tree *tree, const im_peer_event *e, void *context) {
    (void)context;
    dead += e->peer && !im_peer_is_alive(tree, e->peer); // told of an element that is not there
    if (e->kind == IM_PEER_EVENT_NOTIFICATION) {
        size_t n = im_length(heard);
        if (n + e->new_text_len + 2 < sizeof heard) {
            memcpy(heard + n, e->new_text, e->new_text_len);
            memcpy(heard + n + e->new_text_len, "|", 2);
        }
    } else if (e->kind == IM_PEER_EVENT_FOCUS_CHANGED) {
        focuses++;
        told_focus = e->peer;
    } else if (e->kind == IM_PEER_EVENT_SELECTION_ITEM_SELECTED) {
        choices++;
        told_choice = e->peer;
    } else if (e->kind == IM_PEER_EVENT_PROPERTY_CHANGED && e->property < 32)
        changes[e->property]++;
    if (meddle) {
        meddle = false;
        refused = im_peer_toggle(&reader.tree, meddled) == IM_PEER_ERR_DISABLED;
    }
}
static void quiet(void) {
    heard[0] = 0;
    focuses = choices = 0;
    memset(changes, 0, sizeof changes);
}
static bool say_only(const char *text) {
    bool same = im_equal(heard, text);
    if (!same) {
        im_print("heard: ");
        im_print(heard);
        im_print("\n");
    }
    quiet();
    return same;
}

/* The peers are the list, in its order, and the focus is the page's. */
static const Page *list;
static bool peers_are_the_list(void) {
    im_peer_tree *t = &reader.tree;
    list = accessible_page(&reader);
    if (!reader.made || list->full || im_peer_get_info(t, t->root, &(im_peer_info){0}) != IM_PEER_OK)
        return false;
    static im_peer_id at[PARTS], next[PARTS];
    at[0] = t->root;
    im_peer_info info;
    im_peer_get_info(t, t->root, &info);
    im_peer_get_info(t, info.first_child, &info); // the title bar comes first
    if (info.role != IM_ROLE_TITLEBAR)
        return false;
    next[0] = info.next_sibling;
    for (int i = 0; i < list->count; i++) {
        const Part *p = &list->parts[i];
        if (i) {
            at[i] = next[p->parent];
            if (im_peer_get_info(t, at[i], &info) != IM_PEER_OK)
                return false;
            next[p->parent] = info.next_sibling;
            next[i] = info.first_child;
        } else
            im_peer_get_info(t, at[0], &info);
        char name[2200];
        uint32_t states = p->states | (p->fixed ? IM_PEER_STATE_READONLY : 0) |
                          (i == list->focus ? IM_PEER_STATE_FOCUSED : 0);
        if (im_peer_compute_name(t, at[i], name, sizeof name, NULL) != IM_PEER_OK ||
            !im_equal(name, p->name) || info.role != p->role || info.pattern_mask != p->patterns ||
            info.state_flags != states || memcmp(&info.bounds, &p->box, sizeof p->box) ||
            !im_equal(info.help_text ? info.help_text : "", p->help ? p->help : "") ||
            !im_equal(info.accelerator_key ? info.accelerator_key : "", p->shortcut ? p->shortcut : ""))
            return false;
    }
    for (int i = 0; i < list->count; i++)
        if (next[i])
            return false; // one too many
    return list->focus >= 0 ? t->focused_peer == at[list->focus] : true;
}
static bool frame(void) {
    bool ok = flow_tick(&flow);
    game_tick(view.game, now());
    menu_refresh(&view);
    layout(&view);
    accessible_update(&reader);
    flow_idle(&flow);
    return ok && peers_are_the_list();
}
static void strike(int k, uint32_t mods) {
    im_event e = {.kind = IM_KEY_DOWN, .key = k, .mods = mods, .physical_shift = mods & IM_MOD_SHIFT};
    event(&window, &e);
    e.kind = IM_KEY_UP;
    event(&window, &e);
}
static bool press_key(int k, uint32_t mods) {
    strike(k, mods);
    return frame();
}
/* The element with this name that can be used, or whose name begins so when the text ends with "*". A menu
   has the name of its button and is left out. */
static im_peer_id look(const char *name) {
    im_peer_tree *t = &reader.tree;
    size_t n = im_length(name);
    bool part = n && name[n - 1] == '*';
    im_peer_id best_one = IM_PEER_NONE;
    if (!reader.made)
        return best_one;
    for (uint32_t i = 0; i < t->slot_count; i++) {
        const im_peer_slot *s = &t->slots[i];
        const char *has = s->alive && s->explicit_name.data ? s->explicit_name.data : NULL;
        if (!has || s->role == IM_ROLE_MENU ||
            !(s->state_flags & IM_PEER_STATE_ENABLED && s->state_flags & IM_PEER_STATE_CONTROL_ELEMENT))
            continue;
        if (part ? !memcmp(has, name, s->explicit_name.len < n - 1 ? 1 : n - 1) &&
                       s->explicit_name.len >= n - 1
                 : im_equal(has, name)) {
            im_peer_info info;
            im_peer_id id = s->parent;
            // The slot's own id is what its parent knows it by.
            im_peer_get_info(t, id, &info);
            for (im_peer_id c = info.first_child; c; c = info.next_sibling) {
                im_peer_get_info(t, c, &info);
                if (info.bounds.left == s->bounds.left && info.bounds.top == s->bounds.top &&
                    info.role == s->role)
                    best_one = c;
            }
            return best_one;
        }
    }
    return best_one;
}
static im_peer_id square(int i) {
    im_text t = {0};
    im_add(&t, "Row ");
    im_add_number(&t, i / 9 + 1, 1);
    im_add(&t, ", column ");
    im_add_number(&t, i % 9 + 1, 1);
    im_add(&t, ",*");
    im_peer_id id = look(t.data);
    im_text_free(&t);
    return id;
}
static bool invokes(const char *name) {
    im_peer_id id = look(name);
    im_peer_result r = id ? im_peer_invoke(&reader.tree, id) : IM_PEER_ERR_NOT_FOUND;
    return did((r == IM_PEER_OK || r == IM_PEER_ERR_REMOVED) && frame(), "not invoked: ", name);
}
static bool toggles(const char *name) {
    im_peer_id id = look(name);
    return did(id && im_peer_toggle(&reader.tree, id) == IM_PEER_OK && frame(), "not toggled: ", name);
}
static bool expands(const char *name) {
    im_peer_id id = look(name);
    return did(id && im_peer_expand(&reader.tree, id) == IM_PEER_OK && frame(), "not expanded: ", name);
}
static bool sets(int i, const char *text) {
    im_peer_id id = square(i);
    return id && im_peer_set_value(&reader.tree, id, text, im_length(text)) == IM_PEER_OK && frame();
}
static int hole(int from) {
    while (view.game->board.grid[from])
        from++;
    return from;
}
static uint32_t seed = 4242;
/* A new easy puzzle in play, saved, and everything told that is to tell. */
static bool fresh_of(int level) {
    static Stock own;
    stock_init(&own, seed);
    if (stock_idle(&own, level) != MAKE_OK)
        return false;
    Daily made = {.puzzle = own.slots[level][0]};
    question_close(&view);
    menu_close(&view);
    calendar_close(&view);
    flow.step = FLOW_REST;
    file.dirty = false;
    file.last = SAVE_WRITTEN;
    if (save_replace(&file, GENERATED, &made) != SAVE_WRITTEN)
        return false;
    view.entering = view.notes = false;
    view.game = &file.current.game;
    view.lock = 0;
    view.focus = view.pressed = NONE;
    message_clear(&view);
    flow_identity(&flow);
    bool ok = frame();
    quiet();
    saves = 0;
    return ok;
}
static bool fresh(void) { return fresh_of(EASY); }
static bool same_session(const Game *was) {
    static Game a, b;
    a = *was;
    b = *view.game;
    a.last = b.last = 0;
    a.elapsed = b.elapsed = 0;
    return !memcmp(&a, &b, sizeof a);
}
/* The same through patterns and through keys, from the same game. */
static bool same_as_keys(const Game *start, const int *keys, int count) {
    static Game by_patterns;
    by_patterns = *view.game;
    file.current.game = *start;
    message_clear(&view);
    view.focus = NONE;
    for (int i = 0; i < count; i++)
        if (!press_key(keys[i] & 255, keys[i] >> 8))
            return false;
    bool same = !memcmp(&by_patterns.board, &view.game->board, sizeof(Position)) &&
                by_patterns.cursor == view.game->cursor && by_patterns.used == view.game->used;
    file.current.game = by_patterns;
    return frame() && same;
}

static int squares(void) {
    CHECK(fresh());
    static Game start;
    start = *view.game;
    int i = hole(0), second = hole(i + 1), clue = 0;
    while (!view.game->clues[clue])
        clue++;
    const Position *b = &view.game->board;
    char text[8];
    bool fixed, chosen;
    im_peer_id grid = look("Sudoku grid"), item, holder;
    int32_t rows, columns;
    im_peer_grid_item_info at;
    CHECK(im_peer_grid_get(&reader.tree, grid, &rows, &columns) == IM_PEER_OK && rows == 9 && columns == 9);
    for (int n = 0; n < 81; n++) {
        CHECK(im_peer_grid_get_item(&reader.tree, grid, n / 9, n % 9, &item) == IM_PEER_OK &&
              item == square(n));
        CHECK(im_peer_grid_item_get(&reader.tree, item, &at) == IM_PEER_OK && at.row == n / 9 &&
              at.column == n % 9 && at.containing_grid == grid && at.row_span == 1);
        CHECK(im_peer_get_value(&reader.tree, item, text, sizeof text, NULL) == IM_PEER_OK);
        CHECK(b->grid[n] ? text[0] == '0' + b->grid[n] && !text[1] : !text[0]);
        CHECK(im_peer_value_is_readonly(&reader.tree, item, &fixed) == IM_PEER_OK &&
              fixed == !!view.game->clues[n]);
        CHECK(im_peer_selection_item_is_selected(&reader.tree, item, &chosen, &holder) == IM_PEER_OK &&
              chosen == (n == b->selected) && holder == grid);
    }
    im_peer_selection_info info;
    uint32_t count;
    CHECK(im_peer_selection_get(&reader.tree, grid, &info) == IM_PEER_OK && info.selected_count == 1 &&
          info.is_selection_required && !info.can_select_multiple);
    CHECK(im_peer_selection_get_items(&reader.tree, grid, &item, 1, &count) == IM_PEER_OK && count == 1 &&
          item == square(b->selected));
    // A value goes to its own square, chosen or not, with Notes on and with a lock.
    int digit = view.game->answer[second];
    char one[2] = {'0' + digit};
    for (int way = 0; way < 4; way++) {
        CHECK(fresh());
        start = *view.game;
        view.notes = way & 1;
        view.lock = way & 2 ? digit % 9 + 1 : 0;
        CHECK(frame());
        quiet();
        CHECK(sets(second, one) && b->grid[second] == digit && b->selected == second && saves);
        CHECK(view.notes == (way & 1) && view.lock == (way & 2 ? digit % 9 + 1 : 0));
        CHECK(changes[IM_PEER_PROP_VALUE] == 1);
        CHECK(focuses < 2);
        CHECK(reader.tree.focused_peer == square(second));
        static Game was;
        was = *view.game;
        saves = 0;
        CHECK(sets(second, one) && same_session(&was) && !saves); // it has it already
        view.notes = false;
        view.lock = 0;
        CHECK(frame());
        start.board.selected = second;
        CHECK(same_as_keys(&start, (int[]){'0' + digit}, 1));
        CHECK(sets(second, "") && !b->grid[second]);
        CHECK(same_as_keys(&start, (int[]){'0' + digit, 46}, 2));
        saves = 0;
        was = *view.game;
        CHECK(sets(second, "") && same_session(&was) && !saves);
    }
    // Notes go with the empty value too.
    CHECK(fresh() && im_peer_selection_item_select(&reader.tree, square(second)) == IM_PEER_OK && frame());
    CHECK(toggles("Notes") && press_key('4', 0) && b->notes[second] == 1 << 4 && sets(second, ""));
    CHECK(!b->notes[second] && view.notes);
    // What is no digit changes nothing.
    static char large[5001];
    memset(large, '5', 5000);
    const char *const wrong[] = {"0", "10", " ", " 5", "5 ", "a", "\n", "٣", "５", "-1", "55", large};
    static Game was;
    was = *view.game;
    saves = 0;
    for (unsigned n = 0; n < sizeof wrong / sizeof wrong[0]; n++)
        CHECK(im_peer_set_value(&reader.tree, square(second), wrong[n], im_length(wrong[n])) ==
              IM_PEER_ERR_INVALID);
    CHECK(im_peer_set_value(&reader.tree, square(second), "5\0x", 3) == IM_PEER_ERR_INVALID);
    CHECK(im_peer_set_value(&reader.tree, square(clue), "5", 1) == IM_PEER_ERR_READONLY);
    CHECK(im_peer_set_value(&reader.tree, square(clue), "", 0) == IM_PEER_ERR_READONLY);
    CHECK(im_peer_set_value(&reader.tree, look("Difficulty"), "Hard", 4) == IM_PEER_ERR_READONLY);
    CHECK(im_peer_selection_item_remove(&reader.tree, square(b->selected)) == IM_PEER_ERR_INVALID);
    CHECK(same_session(&was) && !saves && frame());
    // To choose is not to enter, and to invoke is a click.
    CHECK(fresh());
    view.lock = digit;
    CHECK(frame() && im_peer_selection_item_select(&reader.tree, square(second)) == IM_PEER_OK && frame());
    CHECK(b->selected == second && !b->grid[second] && !saves);
    CHECK(im_peer_invoke(&reader.tree, square(second)) == IM_PEER_OK && frame() && b->grid[second] == digit);
    CHECK(im_peer_invoke(&reader.tree, square(clue)) == IM_PEER_OK && frame() && b->selected == clue);
    return 0;
}

/* Everything that was on the page before something came over it. */
static im_peer_id kept[PARTS];
static int kept_count;
static void keep_all(void) {
    im_peer_tree *t = &reader.tree;
    im_peer_info info;
    kept_count = 0;
    im_peer_id stack[PARTS];
    int depth = 0;
    stack[depth++] = t->root;
    while (depth) {
        im_peer_id id = stack[--depth];
        im_peer_get_info(t, id, &info);
        if (info.pattern_mask && info.role != IM_ROLE_TEXT)
            kept[kept_count++] = id;
        if (info.next_sibling)
            stack[depth++] = info.next_sibling;
        if (info.first_child && info.role != IM_ROLE_TITLEBAR)
            stack[depth++] = info.first_child;
    }
}
static int refuse_all(const Game *was, im_peer_id but) {
    im_peer_tree *t = &reader.tree;
    FlowStep step = flow.step;
    bool menu = menu_shown(&view), day = view.calendar.open, question = question_shown(&view);
    for (int i = 0; i < kept_count; i++) {
        if (kept[i] == but)
            continue;
        CHECK(im_peer_invoke(t, kept[i]) != IM_PEER_OK && im_peer_toggle(t, kept[i]) != IM_PEER_OK);
        CHECK(im_peer_set_value(t, kept[i], "5", 1) != IM_PEER_OK);
        CHECK(im_peer_set_value(t, kept[i], "", 0) != IM_PEER_OK);
        CHECK(im_peer_expand(t, kept[i]) != IM_PEER_OK && im_peer_collapse(t, kept[i]) != IM_PEER_OK);
        CHECK(im_peer_selection_item_select(t, kept[i]) != IM_PEER_OK && !accessible_focus(&reader, kept[i]));
        CHECK(same_session(was) && !saves && flow.step == step && menu == menu_shown(&view) &&
              day == view.calendar.open && question == question_shown(&view));
    }
    return 0;
}
static int covered(void) {
    // A menu, the calendar, three dialogs and the pause, each before and after the next drawing.
    for (int over = 0; over < 6; over++) {
        CHECK(fresh() && press_key('N', 0) && press_key('N', 0));
        saves = 0;
        keep_all();
        CHECK(kept_count > 90);
        im_peer_id but = over < 2 ? look("Difficulty") : IM_PEER_NONE;
        if (over < 2)
            menu_open(&view, DIFFICULTY, true, false);
        if (over == 1)
            CHECK(frame() && expands("Puzzle of the day") && view.calendar.open);
        if (over > 1 && over < 5)
            menu_action(&window, over == 2 ? PICK_HELP : over == 3 ? PICK_SETTINGS : PICK_STATISTICS);
        static Game was;
        if (over == 5) {
            sets(hole(0), "5"); // the clock runs
            keep_all();
            menu_action(&window, PAUSE);
            was = *view.game;
            saves = 0;
            int line = refuse_all(&was, IM_PEER_NONE);
            if (line)
                return line;
            CHECK(frame() && !square(40) && look("Sudoku grid") && look(view.hidden));
            CHECK(!look("Undo") && !look("Notes") && !look("Difficulty") && !look("More"));
            line = refuse_all(&was, IM_PEER_NONE);
            if (line)
                return line;
            continue;
        }
        was = *view.game;
        int line = refuse_all(&was, but);
        if (line)
            return line;
        CHECK(frame());
        line = refuse_all(&was, but);
        if (line)
            return line;
    }
    // Another puzzle has other squares, before anything is drawn.
    CHECK(fresh());
    keep_all();
    im_peer_id old = square(hole(0));
    seed++;
    static Stock other;
    stock_init(&other, seed);
    CHECK(stock_idle(&other, EASY) == MAKE_OK);
    Daily made = {.puzzle = other.slots[EASY][0]};
    CHECK(save_replace(&file, GENERATED, &made) == SAVE_WRITTEN);
    static Game was;
    was = *view.game;
    saves = 0;
    char text[8];
    CHECK(im_peer_set_value(&reader.tree, old, "5", 1) == IM_PEER_ERR_REMOVED && same_session(&was) &&
          !saves);
    CHECK(im_peer_get_value(&reader.tree, old, text, sizeof text, NULL) == IM_PEER_ERR_REMOVED && frame());
    CHECK(im_peer_selection_item_select(&reader.tree, old) == IM_PEER_ERR_REMOVED);
    // The same puzzle begun again keeps its squares, and an answer to a question that is gone is refused.
    old = square(hole(0));
    CHECK(sets(hole(0), "5"));
    CHECK(expands("More") && invokes("Start this puzzle again") && question_shown(&view));
    im_peer_id yes = look("Start again") ? look("Start again") : look("Start");
    CHECK(yes && press_key(27, 0) && !question_shown(&view));
    was = *view.game;
    CHECK(im_peer_invoke(&reader.tree, yes) == IM_PEER_ERR_REMOVED && same_session(&was));
    return 0;
}

static bool closes(const char *name) {
    im_peer_id id = look(name);
    return did(id && im_peer_window_close(&reader.tree, id) == IM_PEER_OK && frame() &&
                   !question_shown(&view),
               "not closed: ", name);
}
static bool value_is(const char *name, const char *text) {
    char has[80];
    im_peer_id id = look(name);
    return id && im_peer_get_value(&reader.tree, id, has, sizeof has, NULL) == IM_PEER_OK &&
           im_equal(has, text);
}
static bool state_is(const char *name, bool on) {
    im_peer_toggle_state s;
    im_peer_id id = look(name);
    return id && im_peer_get_toggle_state(&reader.tree, id, &s) == IM_PEER_OK &&
           (s == IM_TOGGLE_STATE_ON) == on;
}
static bool open_is(const char *name, bool open) {
    im_peer_expand_state s;
    im_peer_id id = look(name);
    return id && im_peer_get_expand_state(&reader.tree, id, &s) == IM_PEER_OK &&
           (s == IM_EXPAND_EXPANDED) == open;
}
static bool until_made(void) {
    for (int i = 0; i < 20000 && flow.step == FLOW_MAKING; i++) {
        im_thread_sleep_ms(1);
        if (!frame())
            return false;
    }
    return flow.step == FLOW_REST;
}
/* Every command of the page, its menus and its dialogs, by patterns alone. */
static int page_commands(void) {
    CHECK(fresh());
    const Position *b = &view.game->board;
    static Game start;
    start = *view.game;
    int i = hole(0), digit = view.game->answer[i];
    char key[4] = {'0' + digit, ',', '*'};
    CHECK(im_peer_selection_item_select(&reader.tree, square(i)) == IM_PEER_OK && frame());
    start.board.selected = i;
    CHECK(invokes(key) && b->grid[i] == digit && same_as_keys(&start, (int[]){'0' + digit}, 1));
    CHECK(invokes("Undo") && !b->grid[i] && same_as_keys(&start, (int[]){'0' + digit, 2 << 8 | 'Z'}, 2));
    CHECK(invokes("Redo") && b->grid[i] == digit);
    CHECK(!look("Redo")); // nothing more: it is switched off
    CHECK(invokes("Erase") && !b->grid[i]);
    CHECK(state_is("Notes", false) && toggles("Notes") && state_is("Notes", true) && view.notes);
    CHECK(changes[IM_PEER_PROP_TOGGLE_STATE] == 1 && invokes(key) && b->notes[i] == 1 << digit);
    CHECK(toggles("Notes") && !view.notes);
    CHECK(state_is(key, false) && toggles(key) && state_is(key, true) && view.lock == digit);
    CHECK(toggles(key) && !view.lock);
    CHECK(invokes("Check") && look("Everything is right so far.") && invokes("Close") &&
          !message_shown(&view));
    // A hint in its steps, and the button of the message each time.
    CHECK(fresh() && invokes("Hint") && view.hint_cell >= 0);
    int target = view.hint_cell;
    for (int n = 0; n < 4 && message_has(&view, SAY_NEXT); n++)
        CHECK(look(view.said) && invokes(hint_button(view.hint.stage)));
    CHECK(b->grid[target] == view.game->answer[target]);
    // The menus.
    CHECK(fresh() && open_is("More", false) && expands("More") && open_is("More", true) && expands("More"));
    CHECK(menu_shown(&view) && invokes("Fill in all notes") && b->notes[hole(0)] && !menu_shown(&view));
    CHECK(expands("More") && invokes("Colour this square") && b->colour[b->selected] == 1);
    CHECK(expands("More") && im_peer_collapse(&reader.tree, look("More")) == IM_PEER_OK && frame() &&
          !menu_shown(&view));
    CHECK(im_peer_collapse(&reader.tree, look("More")) == IM_PEER_OK && frame() && !menu_shown(&view));
    static Game was;
    was = *view.game;
    CHECK(expands("More") && invokes("Start this puzzle again") && question_shown(&view));
    CHECK(reader.tree.focused_peer == look("Cancel"));
    CHECK(invokes("Cancel") && !question_shown(&view) && same_session(&was));
    CHECK(expands("More") && invokes("Start this puzzle again") && invokes("Start") && !b->notes[hole(0)]);
    CHECK(expands("More") && invokes("How to play") && look("Notes (N) writes small candidates.*"));
    CHECK(look("Fill every row, column and box*") && !look("Undo") && closes("How to play"));
    CHECK(expands("More") && invokes("Statistics") && look("Easy, *") && look("Level, Best and Average"));
    CHECK(closes("Statistics"));
    // The pause.
    CHECK(sets(hole(0), key[0] == '1' ? "2" : "1") && invokes("Pause (P)") && view.game->paused);
    CHECK(look(view.hidden) && !square(3) && invokes("Resume") && !view.game->paused && square(3));
    // Another level, asked about first, and refused once.
    was = *view.game;
    CHECK(value_is("Difficulty", level_names[view.title]) && expands("Difficulty") && invokes("Medium"));
    CHECK(question_shown(&view) && invokes("Cancel") && same_session(&was) && view.title == EASY);
    CHECK(expands("Difficulty") && invokes("Medium") && invokes("Start") && until_made());
    CHECK(view.title == MEDIUM && value_is("Difficulty", "Medium") && !question_shown(&view));
    CHECK(invokes("New puzzle") && until_made());
    // The day's puzzle at once, and an earlier one from its calendar.
    CHECK(expands("Difficulty") && invokes("Puzzle of the day") && until_made() && view.title == LEVELS);
    CHECK(file.current.selected.day == 17 && expands("Difficulty") && expands("Puzzle of the day"));
    CHECK(view.calendar.open && look("December 2026") && !look("Next month"));
    CHECK(look("Thursday 17 December 2026, today, open now") && !look("Friday 18 December 2026"));
    CHECK(invokes("Previous month") && look("November 2026") && invokes("Next month") &&
          look("December 2026"));
    im_peer_id grid = look("Puzzle of the day"), day;
    int32_t rows, columns;
    CHECK(im_peer_grid_get(&reader.tree, grid, &rows, &columns) == IM_PEER_OK && rows == 6 && columns == 7);
    CHECK(im_peer_grid_get_item(&reader.tree, grid, 1, 0, &day) == IM_PEER_OK);
    CHECK(im_peer_selection_item_select(&reader.tree, day) == IM_PEER_OK && frame() && view.calendar.open);
    CHECK(reader.tree.focused_peer == day && day == look("Monday 7 December 2026"));
    CHECK(im_peer_collapse(&reader.tree, look("Difficulty")) == IM_PEER_OK && frame() &&
          !view.calendar.open && !menu_shown(&view));
    CHECK(expands("Difficulty") && expands("Puzzle of the day") && invokes("Monday 7 December 2026"));
    CHECK(until_made() && file.current.selected.day == 7 && value_is("Difficulty", "Puzzle of the day"));
    return 0;
}
/* A puzzle of one's own: the numbers can be changed, and there is no Undo. */
static int own_entry(void) {
    CHECK(fresh() && expands("Difficulty") && invokes("Enter your own…") && view.entering && !look("Undo"));
    const Position *b = &view.game->board;
    CHECK(sets(0, "5") && b->grid[0] == 5 && sets(0, "3") && b->grid[0] == 3 && sets(1, "3"));
    CHECK(look("Row 1, column 1, 3, clashes") && sets(1, "") && !b->grid[1] && sets(1, "4"));
    CHECK(look("Row 1, column 1, 3") && look("2 numbers"));
    static Game was;
    was = *view.game;
    CHECK(im_peer_set_value(&reader.tree, square(1), "x", 1) == IM_PEER_ERR_INVALID && same_session(&was));
    CHECK(im_peer_toggle(&reader.tree, look("7*")) == IM_PEER_ERR_UNSUPPORTED && invokes("Start"));
    CHECK(view.entering && message_shown(&view)); // too few numbers
    CHECK(invokes("Cancel") && !view.entering && view.game == &file.current.game && look("Undo") == 0);
    return 0;
}
static int settings(void) {
    static const char *const names[] = {"",
                                        "Mark clashes",
                                        "Check as I go",
                                        "Highlight the same digit",
                                        "Highlight row, column and box",
                                        "Count digits left",
                                        "Show the timer"};
    CHECK(fresh() && expands("More") && invokes("Settings") && question_shown(&view));
    im_peer_info info;
    for (int n = SET_CLASHES; n < SETTINGS; n++) {
        bool on = setting_get(&file.current, n);
        quiet();
        CHECK(state_is(names[n], on) && toggles(names[n]) && state_is(names[n], !on));
        CHECK(setting_get(&file.current, n) == !on && changes[IM_PEER_PROP_TOGGLE_STATE] == 1);
        CHECK(reader.tree.focused_peer == look(names[n]));
        im_peer_get_info(&reader.tree, look(names[n]), &info);
        CHECK(info.role == IM_ROLE_TOGGLESWITCH && info.help_text && info.help_text[0]);
    }
    CHECK(!view.hide_counts == setting_get(&file.current, SET_LEFT));
    static const char *const themes_named[] = {"Use system setting", "Light", "Dark"};
    for (int n = 2; n >= 0; n--) {
        int before = themes;
        CHECK(expands("App theme") && open_is("App theme", true) && invokes(themes_named[n]));
        CHECK(file.current.prefs.theme == n);
        CHECK(themes == before + 1);
        CHECK(value_is("App theme", themes_named[n]));
        CHECK(question_shown(&view) && open_is("App theme", false));
    }
    for (int n = SET_CLASHES; n < SETTINGS; n++)
        CHECK(toggles(names[n]));
    // What is out of sight comes into view, and only then can it have the focus.
    view.client_height = 420 * IM_ONE;
    view.text_scale = 200;
    CHECK(frame());
    im_peer_id last = look("Show the timer");
    settings_choose(&view, SET_THEME);
    CHECK(frame() && im_peer_get_info(&reader.tree, last, &info) == IM_PEER_OK);
    CHECK(info.state_flags & IM_PEER_STATE_OFFSCREEN && im_peer_set_focus(&reader.tree, last) != IM_PEER_OK);
    CHECK(im_peer_scroll_into_view(&reader.tree, last) == IM_PEER_OK && frame());
    im_peer_get_info(&reader.tree, last, &info);
    const im_dialog_layout *l = &view.question.dialog.layout;
    CHECK(!(info.state_flags & IM_PEER_STATE_OFFSCREEN) &&
          info.bounds.bottom <= title_height(&view) + l->commands.top &&
          info.bounds.top >= title_height(&view) + l->content.top);
    im_peer_id first = look("App theme");
    CHECK(im_peer_scroll_into_view(&reader.tree, first) == IM_PEER_OK && frame());
    im_peer_get_info(&reader.tree, first, &info);
    CHECK(!(info.state_flags & IM_PEER_STATE_OFFSCREEN) &&
          info.bounds.top >= title_height(&view) + l->content.top);
    CHECK(accessible_focus(&reader, last) == false || view.cards.at == SET_TIMER);
    view.client_height = 656 * IM_ONE;
    view.text_scale = 100;
    CHECK(frame() && closes("Settings"));
    // Reset is asked about, and No is what Enter says.
    file.current.stats[EASY] = (Statistics){3, 2, 60000, 200000};
    CHECK(expands("More") && invokes("Statistics") && look("Easy, best 01:00, average 01:06"));
    CHECK(invokes("Reset…") && look("Reset statistics?") && reader.tree.focused_peer == look("Cancel"));
    CHECK(invokes("Cancel") && file.current.stats[EASY].solved == 3);
    if (question_shown(&view))
        CHECK(press_key(27, 0));
    CHECK(expands("More") && invokes("Statistics") && invokes("Reset…") && invokes("Reset"));
    CHECK(!file.current.stats[EASY].solved);
    while (question_shown(&view))
        CHECK(press_key(27, 0));
    return 0;
}

/* In a window that is too low for the page, what is out of sight says so and can be brought back. */
static int small_window(void) {
    CHECK(fresh());
    view.own_size = false;
    view.client_width = view.client_height = 320 * IM_ONE;
    CHECK(frame() && page_scrolls(&view));
    static const char *const moving[] = {"Hint", "Notes", "Check"};
    static const char *const staying[] = {"New puzzle", "Pause", "More"};
    im_peer_info info;
    for (int turn = 0; turn < 2; turn++) { // at the end of the page, and at its beginning
        CHECK(press_key(turn ? 0x24 : 0x23, 0) && frame());
        for (int i = 0; i < 3; i++) {
            im_peer_get_info(&reader.tree, look(moving[i]), &info);
            CHECK(!(info.state_flags & IM_PEER_STATE_OFFSCREEN) == !turn);
            CHECK(info.pattern_mask & IM_PAT_SCROLL_ITEM);
        }
        im_peer_get_info(&reader.tree, square(0), &info);
        CHECK(!(info.state_flags & IM_PEER_STATE_OFFSCREEN) == !!turn);
        for (int i = 0; i < 3; i++) {
            im_peer_get_info(&reader.tree, look(staying[i]), &info);
            CHECK(!(info.state_flags & IM_PEER_STATE_OFFSCREEN) && !(info.pattern_mask & IM_PAT_SCROLL_ITEM));
        }
    }
    Position before = view.game->board;
    im_peer_id hint = look("Hint"), first = square(0);
    CHECK(im_peer_scroll_into_view(&reader.tree, hint) == IM_PEER_OK && frame());
    im_peer_get_info(&reader.tree, hint, &info);
    CHECK(!(info.state_flags & IM_PEER_STATE_OFFSCREEN) && info.bounds.bottom <= view.page.room.bottom);
    im_peer_get_info(&reader.tree, first, &info);
    CHECK(info.state_flags & IM_PEER_STATE_OFFSCREEN);
    CHECK(im_peer_scroll_into_view(&reader.tree, first) == IM_PEER_OK && frame());
    im_peer_get_info(&reader.tree, first, &info);
    CHECK(!(info.state_flags & IM_PEER_STATE_OFFSCREEN) && info.bounds.top >= view.page.room.top);
    CHECK(!memcmp(&before, &view.game->board, sizeof before));
    view.client_width = 450 * IM_ONE;
    view.client_height = 656 * IM_ONE;
    view.own_size = true;
    CHECK(frame() && !page_scrolls(&view));
    im_peer_get_info(&reader.tree, look("Hint"), &info);
    CHECK(!(info.pattern_mask & IM_PAT_SCROLL_ITEM));
    return 0;
}
static bool chosen(const char *name) {
    bool yes = false;
    im_peer_id id = look(name);
    return id && im_peer_selection_item_is_selected(&reader.tree, id, &yes, NULL) == IM_PEER_OK && yes;
}
static bool fixed_value(im_peer_id id) {
    bool yes = false;
    return id && im_peer_value_is_readonly(&reader.tree, id, &yes) == IM_PEER_OK && yes;
}
/* What a client reads of a part, and what is told when it changes. */
static int particulars(void) {
    im_peer_tree *t = &reader.tree;
    im_peer_info info, other;
    CHECK(fresh());
    // The value of the level button is read, not set, and is cut to the room that there is.
    im_peer_id level = look("Difficulty");
    char few[3] = "??";
    size_t length = 0;
    CHECK(fixed_value(level) && im_peer_get_value(t, level, few, sizeof few, &length) == IM_PEER_OK);
    CHECK(im_equal(few, "Ea") && length == 4);
    // A digit says how many are left only while the page does.
    CHECK(!look("5") && look("5, *"));
    view.hide_counts = true;
    CHECK(frame() && look("5"));
    view.hide_counts = false;
    // The menu's focus is on the level that is chosen, and moves with the arrows.
    CHECK(frame() && press_key('P', 0) && press_key('P', 0));
    quiet();
    CHECK(im_peer_expand(t, level) == IM_PEER_OK && changes[IM_PEER_PROP_EXPAND_STATE] == 1);
    CHECK(t->focused_peer == look("Easy") && view.keyboard && view.menus.menu.keyboard); // before a frame
    CHECK(frame() && chosen("Easy") && !chosen("Medium"));
    CHECK(press_key(40, 0) && t->focused_peer == look("Medium") && press_key(27, 0));
    CHECK(changes[IM_PEER_PROP_EXPAND_STATE] == 2);
    // By keys, each change is told once.
    quiet();
    int digit = view.game->answer[hole(0)];
    CHECK(press_key('0' + digit, IM_MOD_SHIFT) && changes[IM_PEER_PROP_TOGGLE_STATE] == 1);
    CHECK(press_key('0' + digit, IM_MOD_SHIFT) && changes[IM_PEER_PROP_TOGGLE_STATE] == 2);
    view.game->board.selected = 40;
    CHECK(frame());
    quiet();
    CHECK(press_key(39, 0) && choices == 1 && frame() && choices == 1);
    quiet(); // and by a client too, for which the SDK tells of the square that it asked for
    CHECK(im_peer_selection_item_select(t, square(50)) == IM_PEER_OK && frame() && choices == 1);
    CHECK(changes[IM_PEER_PROP_IS_SELECTED] == 2); // one square is left and one is chosen
    // The calendar: the month left of its buttons, the days in their columns, and the focus on the chosen
    // one.
    CHECK(expands("Difficulty") && invokes("Puzzle of the day") && until_made());
    CHECK(expands("Difficulty") && im_peer_expand(t, look("Puzzle of the day")) == IM_PEER_OK);
    static const char ringed[] = "Thursday 17 December 2026, today, open now";
    im_peer_id today = look(ringed), day;
    CHECK(today && t->focused_peer == today && chosen(ringed));
    CHECK(!chosen("Wednesday 16 December 2026"));
    im_peer_id month = look("Puzzle of the day");
    CHECK(im_peer_grid_get_item(t, month, 2, 3, &day) == IM_PEER_OK && day == today);
    im_peer_grid_item_info place;
    CHECK(im_peer_grid_item_get(t, today, &place) == IM_PEER_OK && place.row == 2 && place.column == 3);
    im_peer_get_info(t, month, &other);
    im_peer_get_info(t, look("December 2026"), &info);
    im_fixed left = other.bounds.left, end = info.bounds.right;
    im_peer_get_info(t, look("Previous month"), &other);
    CHECK(info.bounds.left == left && end > left && end <= other.bounds.left);
    view.question.keyboard = view.keyboard = false;
    quiet();
    CHECK(im_peer_selection_item_select(t, look("Monday 7 December 2026")) == IM_PEER_OK);
    CHECK(t->focused_peer == look("Monday 7 December 2026")); // before a frame
    // What Select says it did is so, and the day whose puzzle is open is told by its name.
    im_peer_id only;
    uint32_t held;
    CHECK(chosen("Monday 7 December 2026") && !chosen(ringed) && choices == 1);
    CHECK(im_peer_selection_get_items(t, month, &only, 1, &held) == IM_PEER_OK && held == 1 &&
          only == look("Monday 7 December 2026"));
    CHECK(press_key(39, 0) && chosen("Tuesday 8 December 2026") && choices == 2);
    CHECK(frame() && press_key(27, 0) && press_key(27, 0) && !menu_shown(&view));
    // The focus that a client gives is one by the keyboard, and shows.
    CHECK(fresh());
    view.keyboard = false;
    view.grid_keyboard = true;
    CHECK(accessible_focus(&reader, look("Notes")) && view.keyboard && !view.grid_keyboard);
    CHECK(t->focused_peer == look("Notes")); // before a frame
    int i = view.game->board.selected;
    view.keyboard = false;
    CHECK(accessible_focus(&reader, square(i)) && !view.focus && view.keyboard && view.grid_keyboard);
    CHECK(accessible_focus(&reader, look("Notes")) && im_peer_invoke(t, square(i)) == IM_PEER_OK);
    CHECK(!view.focus && t->focused_peer == square(i));
    // What the page has become since its last frame counts, not what it was.
    menu_action(&window, PICK_SETTINGS);
    CHECK(im_peer_toggle(t, look("Notes")) != IM_PEER_OK && !view.notes && frame());
    im_peer_id settings_window = look("Settings");
    im_peer_window_info open;
    CHECK(im_peer_window_get(t, settings_window, &open) == IM_PEER_OK && open.is_modal);
    CHECK(fixed_value(look("App theme")) && t->focused_peer != look("App theme"));
    view.question.keyboard = false;
    CHECK(accessible_focus(&reader, look("App theme")) && view.question.keyboard);
    view.question.keyboard = false;
    CHECK(accessible_focus(&reader, look("Close")) && view.question.keyboard);
    CHECK(t->focused_peer == look("Close"));
    // The dialog closes with the menu that is open over it, at once.
    CHECK(expands("App theme") && menu_shown(&view));
    CHECK(im_peer_window_close(t, settings_window) == IM_PEER_OK);
    CHECK(!menu_shown(&view) && !question_shown(&view) && !look("App theme") && frame());
    // A client that acts while it is being told is refused, and the page stays whole.
    meddled = look("Notes");
    refused = false;
    meddle = true;
    CHECK(press_key(39, 0));
    CHECK(!meddle);
    CHECK(refused && !view.notes);
    // The choice of the grid is counted without being asked for.
    im_peer_id grid = look("Sudoku grid");
    uint32_t count = 0;
    CHECK(im_peer_selection_get_items(t, grid, NULL, 0, &count) == IM_PEER_OK && count == 1);
    // Two things at once are two sentences, and a hint on the chosen square says where it is.
    CHECK(fresh());
    int here = hole(0);
    view.game->board.selected = here;
    CHECK(frame());
    quiet();
    view.game->board.notes[here] = 1 << 3;
    view.lock = 5;
    CHECK(frame() && say_only("notes 3. 5 locked. Choose squares to place it.|"));
    view.lock = 0;
    CHECK(frame() && press_key('H', 0) && press_key(27, 0));
    here = view.game->board.selected;
    quiet();
    CHECK(press_key('H', 0) && view.game->board.selected == here && view.hint.stage == HINT_WHERE);
    im_text words = {0};
    im_add(&words, "Row ");
    im_add_number(&words, here / 9 + 1, 1);
    im_add(&words, ", column ");
    im_add_number(&words, here % 9 + 1, 1);
    im_add(&words, ". ");
    im_add(&words, view.said);
    im_add(&words, "|");
    CHECK(say_only(words.data));
    im_text_free(&words);
    return 0;
}

/* What is said, once each and in this order. */
static int news(void) {
    CHECK(fresh());
    Game *g = view.game;
    const Position *b = &g->board;
    int i = hole(0), digit = g->answer[i];
    char text[160] = {'0' + digit, '.', '|'};
    CHECK(im_peer_selection_item_select(&reader.tree, square(i)) == IM_PEER_OK && frame() && focuses <= 1);
    CHECK(say_only("")); // the focus has the square's name
    CHECK(press_key('0' + digit, 0) && say_only(text));
    CHECK(press_key(46, 0) && say_only("empty.|") && press_key('N', 0) && say_only("Notes on.|"));
    CHECK(press_key('2', 0) && say_only("notes 2.|") && press_key('6', 0) && say_only("notes 2, 6.|"));
    CHECK(press_key('N', 0) && say_only("Notes off.|") && press_key(46, 0) && say_only("empty.|"));
    CHECK(press_key('Z', IM_MOD_CTRL) && say_only("notes 2, 6.|") && press_key('C', 0) &&
          say_only("orange.|"));
    CHECK(press_key('5', IM_MOD_SHIFT) && say_only("5 locked. Choose squares to place it.|"));
    CHECK(press_key('5', IM_MOD_SHIFT) && say_only("5 no longer locked.|"));
    // A clash names the other square, and Check says it each time.
    int other = -1;
    for (int n = 0; n < 9 && other < 0; n++)
        if (b->grid[i / 9 * 9 + n])
            other = i / 9 * 9 + n;
    int same = b->grid[other];
    CHECK(press_key('0' + same, 0));
    im_text t = {0};
    im_add_number(&t, same, 1);
    im_add(&t, ", clashes with row ");
    int with = grid_clash(&view, i);
    im_add_number(&t, with / 9 + 1, 1);
    im_add(&t, ", column ");
    im_add_number(&t, with % 9 + 1, 1);
    im_add(&t, ".|");
    CHECK(say_only(t.data));
    im_text_free(&t);
    im_text wrong = {0};
    im_add(&wrong, "One number is wrong. The first is at row ");
    im_add_number(&wrong, i / 9 + 1, 1);
    im_add(&wrong, ", column ");
    im_add_number(&wrong, i % 9 + 1, 1);
    im_add(&wrong, ".|");
    CHECK(invokes("Check") && say_only(wrong.data) && invokes("Check") && say_only(wrong.data));
    im_text_free(&wrong);
    // A press that changes nothing, the clock and the counts are silent.
    CHECK(press_key(46, 0));
    quiet();
    for (int n = 0; n < 5; n++) {
        g->elapsed += 1000;
        CHECK(frame());
    }
    CHECK(say_only("") && press_key('P', 0));
    CHECK(im_equal(heard, "") == false && !focuses == false);
    char paused[64];
    size_t n = im_length(view.hidden);
    memcpy(paused, view.hidden, n + 1);
    memcpy(paused + n, "|", 2);
    CHECK(say_only(paused) && press_key('P', 0) && say_only("The puzzle goes on.|"));
    // Several squares at once.
    CHECK(expands("More") && invokes("Fill in all notes") && say_only("The notes have changed.|"));
    // The menus and the help are read by the focus, and a question tells its words.
    CHECK(expands("Difficulty") && say_only("") && press_key(27, 0) && say_only(""));
    CHECK(expands("More") && invokes("Start this puzzle again"));
    CHECK(say_only("This clears your entries, notes and time.|") && press_key(27, 0) && say_only(""));
    // A failed making.
    trouble = MAKE_EXHAUSTED;
    im_mutex_lock(&flow.maker.lock);
    memset(flow.maker.stock.count, 0, sizeof flow.maker.stock.count);
    im_mutex_unlock(&flow.maker.lock);
    CHECK(expands("Difficulty") && invokes("Master") && invokes("Start"));
    CHECK(flow.step == FLOW_MAKING || flow.step == FLOW_UNMADE);
    for (int k = 0; k < 20000 && flow.step == FLOW_MAKING; k++) {
        im_thread_sleep_ms(1);
        CHECK(frame());
    }
    trouble = MAKE_OK;
    size_t length = im_length(heard);
    static const char failed_words[] = "This puzzle could not be made. Try again.|";
    CHECK(length > sizeof failed_words && im_equal(heard + length - (sizeof failed_words - 1), failed_words));
    quiet();
    CHECK(press_key(27, 0) && say_only(""));
    // The file's news.
    file.notices = 1;
    CHECK(frame() &&
          say_only("The saved file was damaged. A copy was kept, and your puzzle is saved again.|"));
    CHECK(frame() && say_only(""));
    // A hint: each step's words, and where it is when nothing else says so.
    CHECK(fresh() && press_key('H', 0));
    for (int k = 0; k < 4 && message_has(&view, SAY_NEXT); k++) {
        size_t m = im_length(view.said), all = im_length(heard);
        CHECK(all > m && !memcmp(heard + all - 1 - m, view.said, m) && heard[all - 1] == '|');
        char next[HINT_TEXT + 1];
        memcpy(next, view.said, m + 1);
        quiet();
        CHECK(invokes(hint_button(view.hint.stage)));
    }
    quiet();
    // The last number and the result in one breath.
    CHECK(fresh());
    g = view.game;
    int last = 80;
    while (g->clues[last])
        last--;
    for (int k = 0; k < last; k++)
        if (!g->clues[k])
            CHECK(im_peer_set_value(&reader.tree, square(k), (char[2]){'0' + g->answer[k]}, 1) == IM_PEER_OK);
    CHECK(im_peer_selection_item_select(&reader.tree, square(last)) == IM_PEER_OK && frame());
    quiet();
    char final[8] = {'0' + g->answer[last], '.', ' '};
    strike('0' + g->answer[last], 0); // told before the next picture
    CHECK(view.result && !memcmp(heard, final, 3) && !memcmp(heard + 3, "Solved in ", 10));
    length = im_length(heard);
    CHECK(heard[length - 1] == '|' && im_length(view.said) > 1 &&
          !memcmp(heard + length - 1 - im_length(view.said), view.said, im_length(view.said)));
    for (size_t k = 0; k + 1 < length; k++)
        CHECK(heard[k] != '|');
    return 0;
}

/* What a client reads between an event and the next picture is the page as it is by then. */
static int at_once(void) {
    im_peer_tree *t = &reader.tree;
    CHECK(fresh());
    int i = hole(0), digit = view.game->answer[i];
    im_peer_id one = square(i), grid = look("Sudoku grid"), item;
    im_peer_info info;
    char name[64], value[4], digit_text[2] = {'0' + digit};
    CHECK(im_peer_selection_item_select(t, one) == IM_PEER_OK && frame());
    strike('0' + digit, 0);
    CHECK(im_peer_get_value(t, one, value, sizeof value, NULL) == IM_PEER_OK && im_equal(value, digit_text));
    CHECK(im_peer_compute_name(t, one, name, sizeof name, NULL) == IM_PEER_OK &&
          im_equal(name + 17, digit_text));
    // The pause takes the squares away, from a client that kept them too.
    keep_all();
    strike('P', 0);
    CHECK(view.game->paused);
    CHECK(im_peer_get_info(t, one, &info) != IM_PEER_OK && im_peer_get_info(t, grid, &info) != IM_PEER_OK);
    CHECK(im_peer_compute_name(t, one, name, sizeof name, NULL) != IM_PEER_OK);
    CHECK(im_peer_get_value(t, one, value, sizeof value, NULL) != IM_PEER_OK);
    CHECK(im_peer_grid_get_item(t, grid, 0, 0, &item) != IM_PEER_OK);
    CHECK(!square(i) && look("Resume"));
    for (uint32_t n = 0; n < t->slot_count; n++) // nothing that can be walked to tells of the grid
        CHECK(!t->slots[n].alive || t->slots[n].role != IM_ROLE_DATAITEM);
    CHECK(frame());
    strike('P', 0);
    CHECK(square(i) && square(i) != one && frame());
    // And so does another puzzle.
    one = square(i);
    grid = look("Sudoku grid");
    menu_open(&view, DIFFICULTY, false, true);
    CHECK(frame() && invokes("Medium") && invokes("Start"));
    if (flow.step == FLOW_MAKING)
        CHECK(until_made());
    CHECK(im_peer_get_info(t, one, &info) != IM_PEER_OK);
    CHECK(im_peer_grid_get_item(t, grid, 0, 0, &item) != IM_PEER_OK);
    return 0;
}

/* Each opening has elements of its own, also when nothing was drawn between two of them. */
static int openings(void) {
    im_peer_tree *t = &reader.tree;
    CHECK(fresh() && sets(hole(0), "5"));
    static Game was;
    was = *view.game;
    for (int drawn = 0; drawn < 2; drawn++) {
        CHECK(expands("More") && invokes("Start this puzzle again"));
        im_peer_id yes = look("Start"), no = look("Cancel"), whole = look("Start this puzzle again?");
        CHECK(yes && no && whole);
        strike(27, 0);
        if (drawn)
            CHECK(frame());
        menu_action(&window, START_AGAIN); // the bridge has heard nothing yet
        CHECK(question_shown(&view));
        CHECK(im_peer_invoke(t, yes) == IM_PEER_ERR_REMOVED && im_peer_invoke(t, no) == IM_PEER_ERR_REMOVED);
        CHECK(im_peer_window_close(t, whole) == IM_PEER_ERR_REMOVED && question_shown(&view));
        CHECK(frame() && look("Start") != yes && press_key(27, 0) && same_session(&was));
        // The same without any news between closing and opening.
        CHECK(expands("More") && invokes("Start this puzzle again"));
        yes = look("Start");
        question_close(&view);
        CHECK(flow_command(&flow, QUESTION_CLOSED) && flow_command(&flow, START_AGAIN) &&
              im_peer_invoke(t, yes) == IM_PEER_ERR_REMOVED);
        CHECK(frame() && press_key(27, 0) && same_session(&was));
        // A menu's entry and a day of the calendar.
        CHECK(expands("Difficulty"));
        im_peer_id hard = look("Hard");
        menu_close(&view);
        CHECK(menu_open(&view, DIFFICULTY, false, true));
        if (drawn)
            CHECK(frame());
        CHECK(im_peer_invoke(t, hard) == IM_PEER_ERR_REMOVED && !question_shown(&view) && frame());
        CHECK(expands("Puzzle of the day"));
        im_peer_id day = look("Monday 7 December 2026"), back = look("Previous month");
        calendar_close(&view);
        CHECK(calendar_open(&view));
        if (drawn)
            CHECK(frame());
        CHECK(im_peer_invoke(t, day) == IM_PEER_ERR_REMOVED &&
              im_peer_invoke(t, back) == IM_PEER_ERR_REMOVED);
        CHECK(im_peer_selection_item_select(t, day) == IM_PEER_ERR_REMOVED);
        CHECK(view.calendar.open && view.calendar.month == 12 && !question_shown(&view) && frame());
        // Its Collapse leads back to its entry, and that of the button closes both.
        CHECK(open_is("Puzzle of the day", true));
        CHECK(im_peer_expand(t, look("Puzzle of the day")) == IM_PEER_OK && frame() && view.calendar.open);
        CHECK(im_peer_collapse(t, look("Puzzle of the day")) == IM_PEER_OK && frame());
        CHECK(!view.calendar.open && menu_shown(&view) && t->focused_peer == look("Puzzle of the day"));
        CHECK(im_peer_collapse(t, look("Difficulty")) == IM_PEER_OK && frame() && !menu_shown(&view));
        CHECK(view.focus == DIFFICULTY && same_session(&was));
    }
    return 0;
}

/* The clipboard of the test. */
static const char *copied;
static im_clipboard_error trouble_reading;
static im_clipboard_error read_copied(char *text, size_t *length) {
    if (trouble_reading != IM_CLIPBOARD_OK)
        return trouble_reading;
    *length = im_length(copied);
    memcpy(text, copied, *length);
    return IM_CLIPBOARD_OK;
}
static bool help_is(const char *name, const char *text) {
    im_peer_tree *t = &reader.tree;
    size_t n = im_length(name);
    im_peer_info info;
    char has[80];
    for (int i = 0; i < reader.pages[reader.now].count; i++) {
        im_peer_id id = reader.pages[reader.now].ids[i];
        if (im_peer_compute_name(t, id, has, sizeof has, NULL) == IM_PEER_OK && !memcmp(has, name, n) &&
            (!has[n] || has[n] == ',') && im_peer_get_info(t, id, &info) == IM_PEER_OK &&
            info.role != IM_ROLE_MENU && info.help_text && im_equal(info.help_text, text))
            return !(info.state_flags & IM_PEER_STATE_ENABLED);
    }
    return did(false, "no reason given: ", name);
}
/* What goes wrong is said, changes nothing, and can be done again. */
static int errors(void) {
    im_peer_tree *t = &reader.tree;
    static Game was;
    // Why something is off, and that it does nothing.
    CHECK(fresh() && help_is("Undo", "There is nothing to undo.") &&
          help_is("Redo", "There is nothing to redo."));
    int clue = 0, free = hole(0);
    while (!view.game->clues[clue])
        clue++;
    CHECK(accessible_focus(&reader, square(clue)) && help_is("Erase", "That number is part of the puzzle."));
    CHECK(accessible_focus(&reader, square(free)) && help_is("Erase", "This square is empty."));
    was = *view.game;
    saves = 0;
    quiet();
    for (int i = 0; i < reader.pages[reader.now].count; i++) {
        const Part *p = &reader.pages[reader.now].parts[i];
        im_peer_id id = reader.pages[reader.now].ids[i];
        if (p->role == IM_ROLE_BUTTON && !(p->states & IM_PEER_STATE_ENABLED))
            CHECK(p->help && im_peer_invoke(t, id) != IM_PEER_OK && im_peer_toggle(t, id) != IM_PEER_OK &&
                  !accessible_focus(&reader, id));
    }
    CHECK(same_session(&was) && !saves && frame() && say_only(""));
    CHECK(expands("More") && help_is("Start this puzzle again", "Nothing has been entered yet."));
    CHECK(press_key(27, 0) && expands("Difficulty") && expands("Puzzle of the day"));
    CHECK(help_is("Next month", "Later puzzles are not made yet."));
    CHECK(help_is("Friday 18 December 2026", "This day has not come yet."));
    // The date goes, and the calendar with it. It comes back as another.
    im_peer_id day = look("Monday 7 December 2026");
    day_now = (Date){0};
    CHECK(im_peer_invoke(t, day) != IM_PEER_OK || !question_shown(&view));
    CHECK(frame() && !view.calendar.open && !question_shown(&view) && same_session(&was));
    CHECK(expands("Difficulty") && help_is("Puzzle of the day", "Windows gives no date.") &&
          press_key(27, 0));
    day_now = (Date){2026, 12, 17};
    CHECK(expands("Difficulty") && expands("Puzzle of the day"));
    day_now = (Date){2026, 12, 5};
    CHECK(frame() && view.calendar.open && look("Saturday 5 December 2026, today"));
    CHECK(!look("Monday 7 December 2026") && t->focused_peer == look("Saturday 5 December 2026, today"));
    day_now = (Date){2026, 12, 17};
    CHECK(frame() && look("Thursday 17 December 2026, today") && press_key(27, 0) && press_key(27, 0));
    // The last number of the day's puzzle while there is no date.
    CHECK(expands("Difficulty") && invokes("Puzzle of the day"));
    if (question_shown(&view) && flow.step == FLOW_ASKED)
        CHECK(invokes("Start"));
    CHECK(until_made() && view.title == LEVELS);
    Game *g = view.game;
    int last = 80;
    while (g->clues[last])
        last--;
    char digit[2] = {'0' + g->answer[last]};
    for (int k = 0; k < last; k++)
        if (!g->clues[k])
            CHECK(im_peer_set_value(t, square(k), (char[2]){'0' + g->answer[k]}, 1) == IM_PEER_OK);
    CHECK(frame());
    quiet();
    was = *g;
    day_now = (Date){0};
    CHECK(!sets(last, digit) && say_only("Windows gave no date. Place the last number again.|"));
    CHECK(!g->board.grid[last] && !g->board.solved && !view.result);
    day_now = (Date){2026, 12, 17};
    CHECK(sets(last, digit) && g->board.solved && view.result && look("Solved in *"));
    CHECK(help_is("Hint", "The puzzle is solved.") && help_is("Pause (P)", "The puzzle is solved."));
    // One's own puzzle from the clipboard: refused, not there, not to be had, and then right.
    CHECK(fresh() && expands("Difficulty") && invokes("Enter your own…") && view.entering);
    CHECK(sets(0, "5"));
    static Game draft;
    draft = *view.game;
    static const struct {
        const char *text;
        im_clipboard_error error;
        const char *said;
    } wrong[] = {{"123", IM_CLIPBOARD_OK, "The grid has fewer than 81 squares.|"},
                 {"5x", IM_CLIPBOARD_OK, "Use digits, dots, spaces, tabs or line breaks only.|"},
                 {"", IM_CLIPBOARD_ERR_NO_DATA, "There is no text to paste.|"},
                 {"", IM_CLIPBOARD_ERR_TOO_LARGE, "The pasted text is too long. Paste only the grid.|"},
                 {"", IM_CLIPBOARD_ERR_BUSY, "The clipboard could not be read. Try again.|"}};
    im_clipboard_error (*real)(char *, size_t *) = flow.own.read;
    flow.own.read = read_copied;
    im_peer_id at = t->focused_peer;
    for (unsigned n = 0; n < sizeof wrong / sizeof wrong[0]; n++) {
        copied = wrong[n].text;
        trouble_reading = wrong[n].error;
        quiet();
        CHECK(invokes("Sudoku grid") && say_only(wrong[n].said));
        CHECK(same_session(&draft) && t->focused_peer == at);
    }
    copied = "530070000600195000098000060800060003400803001700020006060000280000419005000080079";
    trouble_reading = IM_CLIPBOARD_OK;
    CHECK(invokes("Sudoku grid") && look("30 numbers") && look("Row 9, column 9, 9"));
    CHECK(t->focused_peer == look("Row 1, column 3, empty") && invokes("Start"));
    flow.own.read = real;
    CHECK(!view.entering && file.current.origin == OWN_PUZZLE && view.game->clues[0] == 5);
    CHECK(im_peer_invoke(t, look("Sudoku grid")) == IM_PEER_ERR_UNSUPPORTED && fresh());
    return 0;
}

/* A digit is locked until its ninth is placed or the puzzle is done, whoever places it. */
static int locks(void) {
    im_peer_tree *t = &reader.tree;
    for (int way = 0; way < 2; way++) {
        CHECK(fresh());
        Game *g = view.game;
        int digit = g->answer[hole(0)], last = -1;
        for (int i = 0; i < 81; i++)
            if (!g->clues[i] && (way || g->answer[i] == digit)) {
                if (last >= 0)
                    CHECK(im_peer_set_value(t, square(last), (char[2]){'0' + g->answer[last]}, 1) ==
                          IM_PEER_OK);
                last = i;
            }
        digit = g->answer[last];
        char key[4] = {'0' + digit, ',', '*'};
        CHECK(frame() && toggles(key) && view.lock == digit);
        quiet();
        CHECK(im_peer_set_value(t, square(last), (char[2]){'0' + digit}, 1) == IM_PEER_OK);
        CHECK(!view.lock && g->board.solved == (way == 1)); // before the next picture
        char word[] = "0 no longer locked.";
        word[0] += digit;
        size_t n = im_length(heard), size = sizeof word - 1;
        bool told_so = false;
        for (size_t k = 0; k + size <= n; k++)
            told_so |= !memcmp(heard + k, word, size);
        CHECK(told_so && frame() && !view.lock);
        CHECK(help_is((char[2]){'0' + digit}, way ? "The puzzle is solved." : "All nine are placed."));
        // Undo brings the number back to be placed, and not the lock.
        CHECK(invokes("Undo") && !g->board.grid[last] && !view.lock && state_is(key, false));
        CHECK(im_peer_invoke(t, square(last)) == IM_PEER_OK && frame() && !g->board.grid[last]);
        CHECK(toggles(key) && view.lock == digit && im_peer_invoke(t, square(last)) == IM_PEER_OK && frame());
        CHECK(g->board.grid[last] == digit && !view.lock);
    }
    return 0;
}

/* Where each question begins, and what Enter says there. */
static int beginnings(void) {
    im_peer_tree *t = &reader.tree;
    static Game was;
    CHECK(fresh() && sets(hole(0), "5"));
    was = *view.game;
    CHECK(expands("Difficulty") && invokes("Hard") && t->focused_peer == look("Cancel"));
    CHECK(press_key(13, 0) && !question_shown(&view) && same_session(&was));
    CHECK(expands("More") && invokes("Start this puzzle again") && t->focused_peer == look("Cancel"));
    CHECK(press_key(13, 0) && !question_shown(&view) && same_session(&was));
    CHECK(expands("More") && invokes("Statistics") && t->focused_peer == look("Close"));
    CHECK(invokes("Reset…") && t->focused_peer == look("Cancel") && press_key(13, 0));
    CHECK(t->focused_peer == look("Close") && press_key(13, 0) && !question_shown(&view));
    CHECK(expands("More") && invokes("How to play") && t->focused_peer == look("Close") && press_key(13, 0));
    CHECK(expands("More") && invokes("Settings") && t->focused_peer == look("Close") && press_key(13, 0));
    CHECK(!question_shown(&view) && same_session(&was));
    // A making that fails: Cancel while it lasts, and then the one answer that goes on.
    trouble = MAKE_EXHAUSTED;
    im_mutex_lock(&flow.maker.lock);
    memset(flow.maker.stock.count, 0, sizeof flow.maker.stock.count);
    im_mutex_unlock(&flow.maker.lock);
    CHECK(expands("Difficulty") && invokes("Master") && invokes("Start"));
    CHECK(flow.step != FLOW_MAKING || t->focused_peer == look("Cancel"));
    for (int k = 0; k < 20000 && flow.step == FLOW_MAKING; k++) {
        im_thread_sleep_ms(1);
        CHECK(frame());
    }
    CHECK(flow.step == FLOW_UNMADE && t->focused_peer == look("Try again"));
    CHECK(!memcmp(&was.board, &view.game->board, sizeof was.board));
    trouble = MAKE_OK;
    CHECK(press_key(13, 0) && until_made() && view.title == MASTER && !question_shown(&view));
    // What cannot be saved: the question stays, and the same again once it can.
    CHECK(fresh() && sets(hole(0), "5"));
    file.current.stats[EASY] = (Statistics){3, 2, 60000, 200000};
    was = *view.game;
    file.sealed = true;
    static const char *const ways[][3] = {{"More", "Start this puzzle again", "Start"},
                                          {"Difficulty", "Medium", "Start"},
                                          {"More", "Statistics", "Reset"}};
    for (int n = 0; n < 3; n++) {
        CHECK(expands(ways[n][0]) && invokes(ways[n][1]) && (n < 2 || invokes("Reset…")));
        quiet();
        CHECK(invokes(ways[n][2]));
        if (flow.step == FLOW_MAKING)
            for (int k = 0; k < 20000 && flow.step == FLOW_MAKING; k++) {
                im_thread_sleep_ms(1);
                CHECK(frame());
            }
        CHECK(question_shown(&view) && !memcmp(&was.board, &view.game->board, sizeof was.board));
        CHECK(file.current.stats[EASY].solved == 3);
        size_t all = im_length(heard);
        static const char words[] = "This could not be saved. Try again.|";
        CHECK(all >= sizeof words - 1 && im_equal(heard + all - (sizeof words - 1), words));
        CHECK(look("This could not be saved. Try again."));
        // The same words again are what happened this time.
        for (int more = 0; more < 2; more++) {
            quiet();
            CHECK(invokes(n == 1 ? "Try again" : ways[n][2]) && say_only(words) && frame() && say_only(""));
        }
        CHECK(invokes("Cancel"));
        while (question_shown(&view))
            CHECK(press_key(27, 0));
        CHECK(same_session(&was));
    }
    // Closing asks, Cancel stays, and Close leaves without what cannot be saved.
    file.dirty = true;
    closed = false;
    CHECK(!request_close(&window));
    CHECK(frame() && look("Close without saving?") && t->focused_peer == look("Cancel") && !closed);
    CHECK(press_key(13, 0) && !question_shown(&view) && !flow.over && same_session(&was));
    file.sealed = false;
    CHECK(fresh());
    return 0;
}

/* A player who has nothing but names and what is said solves a puzzle by hints. Returns how many of them took
   notes away, -1 when it did not come to an end. */
static int by_ear(int level) {
    static const char *const next[] = {"Why?", "Show digit", "Place it", "Remove notes"};
    int removed = 0;
    if (!fresh_of(level))
        return -1;
    quiet();
    for (int n = 0; n < 2000; n++) {
        const char *button = "Hint";
        for (unsigned k = 0; k < sizeof next / sizeof next[0]; k++)
            if (look(next[k]))
                button = next[k];
        if (!invokes(button))
            return -1;
        removed += button == next[3];
        // Each step says what the page says of it, and a digit that is placed what it is and where.
        size_t all = im_length(heard), said = im_length(view.said);
        if (!all && !focuses) // a square that gets the focus says itself what is in it now
            return -1;
        if (view.result)
            return look("Solved in *") && look("Statistics") ? removed : -1;
        if (message_shown(&view) && (all < said + 1 || memcmp(heard + all - said - 1, view.said, said)))
            return -1;
        quiet();
    }
    return -1;
}
static int by_hints(void) {
    CHECK(by_ear(EASY) >= 0);
    CHECK(by_ear(EXPERT) > 0);
    // A hint that is not there says so.
    CHECK(fresh());
    quiet();
    message_hint(&view, HINT_STALLED);
    CHECK(frame() && say_only("No next step was found.|") && look("No next step was found."));
    message_hint(&view, HINT_INVALID);
    CHECK(frame() && say_only("This hint could not be shown.|") && look("This hint could not be shown."));
    CHECK(invokes("Close") && !message_shown(&view));
    return 0;
}

/* The board changes elsewhere than where the player is, as an undo or a hint can do it. */
static int elsewhere(void) {
    CHECK(fresh());
    Position *b = &view.game->board;
    int first = hole(0), i = hole(first + 1), other = hole(i + 1);
    b->selected = first;
    CHECK(frame());
    quiet();
    char place_of[] = "Row 0, column 0, notes 2, 7.|";
    place_of[4] += i / 9 + 1;
    place_of[14] += i % 9 + 1;
    b->notes[i] = 1 << 2 | 1 << 7;
    CHECK(frame() && say_only(place_of));
    memcpy(place_of + 17, "orange.|", 9);
    b->colour[i] = 1;
    CHECK(frame() && say_only(place_of));
    memcpy(place_of + 17, "0.|", 4);
    place_of[17] += view.game->answer[i];
    b->notes[i] = 0;
    b->grid[i] = view.game->answer[i];
    CHECK(frame() && say_only(place_of));
    memcpy(place_of + 17, "empty.|", 8);
    b->grid[i] = 0;
    CHECK(frame() && say_only(place_of));
    // Two digits at once: how many are left.
    b->grid[i] = view.game->answer[i];
    b->grid[other] = view.game->answer[other];
    CHECK(frame());
    im_text left = {0};
    im_add(&left, view.left);
    im_add(&left, ".|");
    CHECK(im_length(view.left) > 6 && say_only(left.data));
    im_text_free(&left);
    // Another puzzle, and a question that takes the place of another.
    CHECK(fresh_of(MEDIUM));
    CHECK(expands("Difficulty") && invokes("Easy"));
    if (flow.step == FLOW_ASKED)
        CHECK(invokes("Start"));
    CHECK(until_made());
    quiet();
    CHECK(expands("Difficulty") && invokes("Hard"));
    if (flow.step == FLOW_ASKED)
        CHECK(invokes("Start"));
    CHECK(until_made());
    size_t all = im_length(heard);
    CHECK(all >= 18 && !memcmp(heard + all - 18, "New puzzle, Hard.|", 18));
    CHECK(expands("More") && invokes("Statistics"));
    quiet();
    CHECK(invokes("Reset\u2026"));
    CHECK(say_only("Reset statistics? This clears all times and counts, also the days in a row.|"));
    CHECK(invokes("Cancel") && say_only("Statistics|") && closes("Statistics"));
    return 0;
}

/* The focus is where the page has it after each step, and it comes back. */
static bool focused_on(int i) {
    return reader.tree.focused_peer == square(i) && view.game->board.selected == i && !view.focus;
}
static int focus(void) {
    CHECK(fresh());
    int i = hole(40);
    CHECK(accessible_focus(&reader, square(i)) && frame() && reader.tree.focused_peer == square(i));
    CHECK(press_key('N', 0) && press_key('4', 0) && view.game->board.notes[i] == 1 << 4 && press_key('N', 0));
    CHECK(press_key(39, 0) && reader.tree.focused_peer == square(i % 9 == 8 ? i - 8 : i + 1));
    CHECK(accessible_focus(&reader, look("Notes")) && frame() && view.focus == TOOL_NOTES);
    CHECK(press_key(32, 0) && view.notes && press_key(32, 0) && !view.notes);
    CHECK(!accessible_focus(&reader, look("Sudoku grid")) && !accessible_focus(&reader, look(view.left)));
    for (int n = 0; n < 60; n++)
        CHECK(press_key(9, n < 30 ? 0 : IM_MOD_SHIFT));
    CHECK(accessible_focus(&reader, square(i)) && frame());
    // Each arrow from each square, over the edges too: one event for the focus and one for the choice, both
    // of the square that has its row and column in its name, and none with the next drawing.
    static const struct {
        int key, down, right;
    } arrows[] = {{37, 0, 8}, {38, 8, 0}, {39, 0, 1}, {40, 1, 0}};
    for (int from = 0; from < 81; from++)
        for (int k = 0; k < 4; k++) {
            CHECK(accessible_focus(&reader, square(from)) && frame() && focused_on(from));
            int to = (from / 9 + arrows[k].down) % 9 * 9 + (from % 9 + arrows[k].right) % 9;
            quiet();
            CHECK(press_key(arrows[k].key, 0) && focuses == 1 && choices == 1 && focused_on(to));
            CHECK(told_focus == square(to) && told_choice == square(to) && !heard[0]);
            CHECK(frame() && focuses == 1 && choices == 1);
        }
    // The walk by keys alone, 100 times, with nothing that sets the focus right: each step says where it is.
    CHECK(accessible_focus(&reader, square(i)) && frame());
    im_peer_id home = square(i);
    enum { ALT = 18, ESCAPE = 27, ENTER = 13, TAB = 9, UP = 38, DOWN = 40, RIGHT = 39, LEFT = 37 };
    for (int n = 0; n < 100; n++) {
        CHECK(press_key(ALT, 0) && reader.tree.focused_peer == look("Difficulty"));
        CHECK(press_key(DOWN, 0) && press_key(DOWN, 0) && menu_shown(&view) && press_key(ESCAPE, 0));
        CHECK(!menu_shown(&view) && reader.tree.focused_peer == look("Difficulty")); // as Windows' own menus
        CHECK(press_key(ESCAPE, 0) && reader.tree.focused_peer == home);
        CHECK(press_key(ALT, 0) && press_key(RIGHT, 0) && reader.tree.focused_peer == look("More"));
        CHECK(press_key(DOWN, 0) && press_key(UP, 0) && reader.tree.focused_peer == look("Settings"));
        CHECK(press_key(ENTER, 0) && flow.step == FLOW_SETTINGS && press_key(TAB, 0) && press_key(TAB, 0));
        CHECK(press_key(ESCAPE, 0) && !question_shown(&view) && reader.tree.focused_peer == home);
        CHECK(press_key('P', 0) && reader.tree.focused_peer == look("Resume") && press_key(ENTER, 0));
        CHECK(focused_on(i) && square(i) != home); // a pause takes the squares away, and this is a new one
        home = square(i);
        // The next key acts there.
        CHECK(press_key(RIGHT, 0) && press_key(LEFT, 0) && reader.tree.focused_peer == home);
    }
    // A client that opens them gives their button the focus, and closing leaves it there.
    CHECK(expands("Difficulty") && press_key(DOWN, 0) && press_key(ESCAPE, 0));
    CHECK(reader.tree.focused_peer == look("Difficulty"));
    CHECK(expands("More") && invokes("Settings") && press_key(TAB, 0) && press_key(ESCAPE, 0));
    CHECK(reader.tree.focused_peer == look("More"));
    return 0;
}

/* Memory that ends at one place after the other. */
static int left_over = -1;
static void *little(void *context, size_t size) {
    (void)context;
    if (!left_over)
        return NULL;
    left_over -= left_over > 0;
    return im_alloc(size);
}
static void give_back(void *context, void *memory, size_t size) {
    (void)context;
    (void)size;
    im_free(memory);
}
static int no_memory(void) {
    for (int way = 0; way < 3; way++) {
        int room = 0, gone = 0;
        for (bool whole = false; !whole; room += room < 40 ? 1 : 7) {
            CHECK(fresh() && room < 20000);
            im_peer_id before = square(hole(0));
            if (way == 0)
                CHECK(flow_command(&flow, PICK_SETTINGS));
            else if (way == 1)
                CHECK(flow_command(&flow, FILL_CELLS) &&
                      save_edit(&file, FILL, 0, now(), (Date){0}) == CHANGED);
            else {
                accessible_release(&reader);
                CHECK(im_peer_tree_init(&reader.tree, reader.allocator) == IM_PEER_OK);
            }
            left_over = room;
            layout(&view);
            accessible_update(&reader);
            bool made = reader.made;
            CHECK(made ? peers_are_the_list() : !reader.tree.root);
            char text[8];
            if (!made && way < 2)
                CHECK(im_peer_get_value(&reader.tree, before, text, sizeof text, NULL) != IM_PEER_OK &&
                      ++gone);
            CHECK(im_peer_set_value(&reader.tree, before, "5", 1) != IM_PEER_OK || made);
            left_over = -1;
            CHECK(frame());
            whole = made;
            question_close(&view);
            flow.step = FLOW_REST;
        }
        CHECK(gone || way == 2);
    }
    // While it is played: a client hears of nothing that is not there, and what happened once the page is
    // back.
    uint64_t live;
    CHECK(fresh() && im_peer_add_listener(&reader.tree, listen, NULL, &live) == IM_PEER_OK);
    int i = hole(0), digit = view.game->answer[i], broken = 0;
    char word[4] = {'0' + digit, '.', '|'};
    CHECK(im_peer_selection_item_select(&reader.tree, square(i)) == IM_PEER_OK && frame());
    for (int room = 0; room < 40; room++) {
        quiet();
        dead = 0;
        left_over = room;
        strike('0' + digit, 0);
        left_over = -1;
        CHECK(!dead && view.game->board.grid[i] == digit);
        if (!reader.made) {
            broken++;
            CHECK(!reader.tree.root && !heard[0]);
        }
        bool whole = reader.made;
        CHECK(frame() && !dead && (whole ? im_equal(heard, word) : focuses > 0)); // the name says it
        CHECK(press_key(46, 0) && !view.game->board.grid[i]);
    }
    CHECK(broken && im_peer_remove_listener(&reader.tree, live) == IM_PEER_OK);
    uint64_t listener;
    CHECK(im_peer_add_listener(&reader.tree, listen, NULL, &listener) == IM_PEER_OK);
    return 0;
}
static bool touches(im_event_kind kind, im_pointer_kind device, int x, int y) {
    im_event e = {.kind = kind,
                  .pointer_kind = device,
                  .pointer_id = 7,
                  .x = x,
                  .y = y,
                  .mouse_button = IM_MOUSE_BUTTON_PRIMARY};
    event(&window, &e);
    return peers_are_the_list(); // before the next picture
}
static void middle(im_peer_id id, int *x, int *y) {
    im_peer_info info;
    im_peer_get_info(&reader.tree, id, &info);
    *x = (info.bounds.left + info.bounds.right) / (2 * IM_ONE);
    *y = (info.bounds.top + info.bounds.bottom) / (2 * IM_ONE);
}
/* What a hand has begun ends when a client acts, and never answers for another button. */
static int half_done(void) {
    im_peer_tree *t = &reader.tree;
    im_event down = {.kind = IM_KEY_DOWN, .key = 32}, up = {.kind = IM_KEY_UP, .key = 32};
    CHECK(fresh());
    file.current.stats[EASY] = (Statistics){3, 2, 60000, 200000};
    CHECK(expands("More") && invokes("Statistics") && invokes("Reset…"));
    CHECK(t->focused_peer == look("Cancel"));
    event(&window, &down);
    CHECK(accessible_focus(&reader, look("Reset")));
    event(&window, &up);
    CHECK(frame() && look("Reset statistics?") && file.current.stats[EASY].solved == 3);
    CHECK(press_key(27, 0) && press_key(27, 0) && !question_shown(&view));
    // A pointer that holds a tool stops no value, and its release does nothing more.
    int x, y, i = hole(0), digit = view.game->answer[i];
    middle(look("Notes"), &x, &y);
    CHECK(touches(IM_POINTER_DOWN, IM_POINTER_KIND_MOUSE, x, y) && view.pressed == TOOL_NOTES);
    CHECK(sets(i, (char[2]){'0' + digit}) && view.game->board.grid[i] == digit);
    CHECK(touches(IM_POINTER_UP, IM_POINTER_KIND_MOUSE, x, y) && !view.notes);
    CHECK(touches(IM_POINTER_DOWN, IM_POINTER_KIND_MOUSE, x, y) && toggles("Notes") && view.notes);
    CHECK(touches(IM_POINTER_UP, IM_POINTER_KIND_MOUSE, x, y) && view.notes && toggles("Notes"));
    // The same with an entry of a menu.
    CHECK(expands("More"));
    middle(look("How to play"), &x, &y);
    CHECK(touches(IM_POINTER_DOWN, IM_POINTER_KIND_MOUSE, x, y) && view.menus.menu.captured);
    CHECK(invokes("Fill in all notes") && !menu_shown(&view) && view.game->board.notes[hole(i + 1)]);
    CHECK(touches(IM_POINTER_UP, IM_POINTER_KIND_MOUSE, x, y) && !question_shown(&view) && frame());
    // And with a day of the calendar.
    CHECK(expands("Difficulty") && expands("Puzzle of the day"));
    middle(look("Monday 7 December 2026"), &x, &y);
    CHECK(touches(IM_POINTER_DOWN, IM_POINTER_KIND_MOUSE, x, y) && view.calendar.held);
    CHECK(im_peer_selection_item_select(t, look("Tuesday 8 December 2026")) == IM_PEER_OK);
    CHECK(touches(IM_POINTER_UP, IM_POINTER_KIND_MOUSE, x, y) && view.calendar.open);
    CHECK(press_key(27, 0) && press_key(27, 0) && !menu_shown(&view));
    return 0;
}
static bool in_sight(im_peer_id id, im_fixed top, im_fixed bottom) {
    im_peer_info info;
    im_peer_get_info(&reader.tree, id, &info);
    return !(info.state_flags & IM_PEER_STATE_OFFSCREEN) && info.bounds.top >= top &&
           info.bounds.bottom <= bottom;
}
static bool out_of_sight(im_peer_id id) {
    im_peer_info info;
    return id && im_peer_get_info(&reader.tree, id, &info) == IM_PEER_OK &&
           info.state_flags & IM_PEER_STATE_OFFSCREEN;
}
/* In a low window: what is scrolled away says so, comes back when asked, and is told of while a finger moves
   it. */
static int low_window(void) {
    im_peer_tree *t = &reader.tree;
    CHECK(fresh());
    view.client_height = 150 * IM_ONE;
    CHECK(frame() && expands("More"));
    const Menus *m = &view.menus;
    im_fixed top = m->box.top + m->menu.layout.viewport.top;
    im_fixed bottom = m->box.top + m->menu.layout.viewport.bottom;
    im_peer_id last = look("Settings");
    im_peer_id first = look("Fill in all notes");
    CHECK(m->menu.layout.extent > m->menu.layout.height && in_sight(first, top, bottom));
    CHECK(out_of_sight(last));
    im_peer_info first_info;
    CHECK(im_peer_get_info(t, first, &first_info) == IM_PEER_OK);
    CHECK(accessible_focus(&reader, last) && in_sight(last, top, bottom) && t->focused_peer == last);
    CHECK(out_of_sight(first) && im_peer_scroll_into_view(t, first) == IM_PEER_OK);
    CHECK(in_sight(first, top, bottom) && out_of_sight(last) && t->focused_peer == first_info.parent &&
          frame());
    CHECK(in_sight(first, top, bottom) && out_of_sight(last) && t->focused_peer == first_info.parent);
    CHECK(accessible_focus(&reader, last) && in_sight(last, top, bottom) && t->focused_peer == last);
    CHECK(press_key(27, 0));
    view.client_height = 300 * IM_ONE;
    // A finger and a pen move the lines, and a client has them where they are now.
    CHECK(expands("More") && invokes("How to play"));
    const im_content_dialog *d = &view.question.dialog;
    for (int pen = 0; pen < 2; pen++) {
        im_pointer_kind device = pen ? IM_POINTER_KIND_PEN : IM_POINTER_KIND_TOUCH;
        view.question.dialog.offset = 0;
        CHECK(frame() && d->layout.limit > 60 * IM_ONE);
        int x = (d->layout.content.left + d->layout.content.right) / (2 * IM_ONE);
        int y = (title_height(&view) + d->layout.content.bottom) / IM_ONE - 8;
        CHECK(touches(IM_TOUCH_DOWN, device, x, y));
        CHECK(touches(IM_TOUCH_MOVE, device, x, y - 60) && d->offset == 60 * IM_ONE);
        CHECK(touches(IM_TOUCH_UP, device, x, y - 60));
    }
    CHECK(closes("How to play"));
    // All that a question says scrolls, its title too.
    view.text_scale = 225;
    CHECK(frame() && expands("More") && invokes("Statistics") && invokes("Reset…"));
    file.sealed = true;
    CHECK(invokes("Reset"));
    file.sealed = false;
    im_peer_id title = IM_PEER_NONE, warning = look("This could not be saved. Try again.");
    const Page *g = accessible_page(&reader);
    for (int i = 0; i < g->count; i++)
        if (g->parts[i].role == IM_ROLE_TEXT && im_equal(g->parts[i].name, "Reset statistics?"))
            title = reader.pages[reader.now].ids[i];
    CHECK(warning && title && d->layout.limit > 0);
    im_fixed from = title_height(&view), to = from + d->layout.commands.top;
    CHECK(out_of_sight(title) && im_peer_scroll_into_view(t, title) == IM_PEER_OK && frame());
    CHECK(in_sight(title, from, to) && out_of_sight(warning));
    CHECK(im_peer_scroll_into_view(t, warning) == IM_PEER_OK && frame() && !out_of_sight(warning));
    view.text_scale = 100;
    view.client_height = 656 * IM_ONE;
    CHECK(frame() && press_key(27, 0) && press_key(27, 0) && !question_shown(&view));
    // The page under a finger, in a window that it does not fit into.
    view.own_size = false;
    view.client_width = view.client_height = 320 * IM_ONE;
    CHECK(frame() && page_scrolls(&view) && press_key(0x24, 0) && !view.page.offset);
    CHECK(touches(IM_TOUCH_DOWN, IM_POINTER_KIND_TOUCH, 160, 260));
    for (int y = 240; y > 160; y -= 20)
        CHECK(touches(IM_TOUCH_MOVE, IM_POINTER_KIND_TOUCH, 160, y));
    CHECK(view.page.offset > 0 && touches(IM_TOUCH_UP, IM_POINTER_KIND_TOUCH, 160, 180));
    view.client_width = 450 * IM_ONE;
    view.client_height = 656 * IM_ONE;
    view.own_size = true;
    CHECK(frame());
    return 0;
}
static int quickly(void) {
    CHECK(fresh() && save_edit(&file, FILL, 0, now(), (Date){0}) == CHANGED);
    // The way into Settings and the way out are two kinds of work, and each has to be quick.
    int64_t best[2] = {INT64_MAX, INT64_MAX};
    for (int n = 0; n < 40; n++) {
        im_event escape = {.kind = IM_KEY_DOWN, .key = 27};
        Command command = NONE;
        if (n % 2) // the page alone changes, so all of the work is left to be measured
            CHECK(window_event(&view, &escape, &command) && command == QUESTION_CLOSED);
        else
            CHECK(flow_command(&flow, PICK_SETTINGS));
        if (n % 2)
            flow_command(&flow, command);
        layout(&view);
        int before = reader.pages[reader.now].count;
        int64_t from = im_clock_monotonic_ns();
        accessible_update(&reader);
        int64_t took = im_clock_monotonic_ns() - from;
        CHECK(reader.pages[reader.now].count != before);
        best[n % 2] = took < best[n % 2] ? took : best[n % 2];
        CHECK(peers_are_the_list());
    }
    im_text t = {0};
    im_add(&t, "microseconds: ");
    im_add_number(&t, (unsigned)(best[0] / 1000), 1);
    im_add(&t, " to open, ");
    im_add_number(&t, (unsigned)(best[1] / 1000), 1);
    im_add(&t, " to close\n");
    im_print(t.data);
    im_text_free(&t);
    CHECK(best[0] < 2000000 && best[1] < 2000000);
    return 0;
}

int im_main(void) {
    static int (*const parts[])(void) = {squares,     covered,      page_commands, own_entry,  settings,
                                         particulars, small_window, news,          at_once,    openings,
                                         errors,      locks,        beginnings,    by_hints,   elsewhere,
                                         focus,       no_memory,    half_done,     low_window, quickly};
    int argc, failures = 0;
    char **argv = im_args(&argc);
    if (!argv || argc != 2)
        return 2;
    folder = argv[1];
    if (!view_init(&view, &flow.empty) ||
        !accessible_init(&reader, &view, (im_allocator){.alloc = little, .free = give_back}))
        return 1;
    reader.send = read_event;
    reader.run = read_command;
    read_window = &window;
    view.menus.today = test_day;
    view.text_scale = 100;
    view.client_width = 450 * IM_ONE;
    view.client_height = 656 * IM_ONE;
    view.scale = IM_ONE;
    file.place = count_save;
    flow.maker.fill = fill;
    flow.maker.day = one_day;
    if (!flow_open(&flow, 20000) || flow_unopened(&flow))
        return 1;
    uint64_t listener;
    if (im_peer_add_listener(&reader.tree, listen, NULL, &listener) != IM_PEER_OK)
        return 1;
    for (unsigned i = 0; i < sizeof parts / sizeof parts[0]; i++) {
        int line = parts[i]();
        if (line) {
            im_text t = {0};
            im_add(&t, "tests/accessible_tests.c:");
            im_add_number(&t, line, 1);
            im_add(&t, "\n");
            im_print(t.data);
            im_text_free(&t);
            failures++;
        }
    }
    accessible_release(&reader);
    return failures ? 1 : 0;
}
