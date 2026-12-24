/* What is on the page for a screen reader. The list is made from what is drawn, and then the peers are
   brought to it, so that each change is one event. Actions go the way of the keyboard. */
#include "accessible.h"
#include <impossible/text.h>

#define DIP(x) ((x) * IM_ONE)
/* The kinds of keys, in the upper bits. The lower ones say which. */
#define KEY(kind, serial, n) (((PartKey)(kind) << 56) | ((PartKey)(serial) << 24) | (PartKey)(n))
enum Kind {
    IS_WINDOW = 1,
    IS_COMMAND, /* a button of the page or of its message */
    IS_TEXT,
    IS_GRID,
    IS_SQUARE,
    IS_MENU,
    IS_ENTRY,
    IS_CALENDAR,
    IS_TURN,
    IS_DAY,
    IS_DIALOG,
    IS_LINE,
    IS_ANSWER,
    IS_SETTING
};
enum { CLOCK, HIDDEN, MESSAGE, PLACE_TEXT, LEFT_TEXT, MONTH };
static int kind(const Part *p) { return (int)(p->key >> 56); }
static int which(const Part *p) { return (int)(p->key & ((1 << 24) - 1)); }

enum {
    HERE = IM_PEER_STATE_ENABLED | IM_PEER_STATE_CONTROL_ELEMENT | IM_PEER_STATE_CONTENT_ELEMENT,
    USED = HERE | IM_PEER_STATE_KEYBOARD_FOCUSABLE,
    READ = HERE
};

/* Words of a page are kept with it. */
static void add(Page *g, const char *text) {
    size_t n = im_length(text);
    if (g->used + n + 1 > WORDS) {
        g->full = true;
        return;
    }
    memcpy(g->words + g->used, text, n + 1);
    g->used += n;
}
static void number(Page *g, unsigned n) {
    char text[16];
    clock_number(text, n, 1);
    add(g, text);
}
static char *begin(Page *g) {
    if (g->used + 1 >= WORDS) {
        g->full = true;
        return g->words;
    }
    g->words[g->used] = 0;
    return g->words + g->used;
}
static void end(Page *g) { g->used += g->used < WORDS - 1; }
/* The page writes over its words, so the list has its own. */
static const char *keep(Page *g, const char *text) {
    uintptr_t at = (uintptr_t)text, mine_from = (uintptr_t)g->words;
    if (at >= mine_from && at - mine_from < WORDS)
        return text;
    char *mine = begin(g);
    add(g, text);
    end(g);
    return mine;
}

static Part *part(Page *g, int parent, PartKey key, im_peer_role role, const char *name, im_rect box,
                  uint32_t states, uint32_t patterns) {
    if (g->count == PARTS) {
        g->full = true;
        return &g->parts[PARTS - 1];
    }
    Part *p = &g->parts[g->count++];
    *p = (Part){.key = key,
                .parent = parent,
                .role = role,
                .name = keep(g, name),
                .box = box,
                .states = states,
                .patterns = patterns};
    return p;
}

static const char *const colours[] = {"", "orange", "green", "violet"};
/* The digit, the notes and the marks of a square, as they are drawn. */
static void square_words(Page *g, const View *v, int i) {
    const Game *game = v->game;
    const Position *p = &game->board;
    if (p->grid[i]) {
        number(g, p->grid[i]);
        if (game->clues[i] && !v->entering)
            add(g, ", fixed");
        if (grid_clash(v, i) >= 0)
            add(g, ", clashes");
    } else if (p->notes[i]) {
        const char *between = "notes ";
        for (int d = 1; d <= 9; d++)
            if (p->notes[i] & (1u << d)) {
                add(g, between);
                number(g, d);
                between = ", ";
            }
    } else
        add(g, "empty");
    if (p->colour[i] && p->colour[i] < 4) {
        add(g, ", ");
        add(g, colours[p->colour[i]]);
    }
}
static void place_words(Page *g, int i) {
    add(g, "Row ");
    number(g, i / 9 + 1);
    add(g, ", column ");
    number(g, i % 9 + 1);
}

static void grid_parts(Accessible *a, Page *g, uint32_t reach) {
    const View *v = a->view;
    const Game *game = v->game;
    if (game->paused) {
        part(g, 0, KEY(IS_GRID, a->puzzle, 1), IM_ROLE_GROUP, "Sudoku grid", v->grid, READ & reach, 0);
        return;
    }
    int grid = g->count;
    Part *board = part(g, 0, KEY(IS_GRID, a->puzzle, 0), IM_ROLE_DATAGRID, "Sudoku grid", v->grid,
                       READ & reach, IM_PAT_GRID | IM_PAT_SELECTION);
    if (v->entering) {
        board->patterns |= IM_PAT_INVOKE;
        board->shortcut = "Ctrl+V";
        board->help = "Invoke pastes a puzzle from the clipboard.";
    }
    for (int i = 0; i < 81; i++) {
        const char *name = begin(g);
        place_words(g, i);
        add(g, ", ");
        square_words(g, v, i);
        end(g);
        uint32_t patterns = IM_PAT_GRID_ITEM | IM_PAT_SELECTION_ITEM | IM_PAT_VALUE | IM_PAT_INVOKE;
        Part *p = part(g, grid, KEY(IS_SQUARE, a->puzzle, i), IM_ROLE_DATAITEM, name, grid_cell(v->grid, i),
                       USED & reach, patterns);
        static const char *const digits[] = {"", "1", "2", "3", "4", "5", "6", "7", "8", "9"};
        p->value = digits[game->board.grid[i]];
        p->selected = i == game->board.selected;
        p->fixed = (game->clues[i] && !v->entering) || game->board.solved;
        p->row = i / 9;
        p->column = i % 9;
        if (p->selected && !v->focus)
            g->focus = g->count - 1;
    }
}

static const char *shortcut(Command c) {
    switch (c) {
    case PAUSE:
        return "P";
    case TOOL_UNDO:
        return "Ctrl+Z";
    case TOOL_REDO:
        return "Ctrl+Y";
    case TOOL_ERASE:
        return "Delete";
    case TOOL_NOTES:
        return "N";
    case TOOL_HINT:
        return "H";
    default:
        return NULL;
    }
}
/* Why a control is off, for a client that cannot see the page that it is on. */
static const char *why_off(const View *v, Command c) {
    const Game *game = v->game;
    if (v->vacant)
        return "No puzzle is open.";
    if (game->paused)
        return "The puzzle is paused.";
    if (c == TOOL_UNDO)
        return "There is nothing to undo.";
    if (c == TOOL_REDO)
        return "There is nothing to redo.";
    if (game->board.solved)
        return "The puzzle is solved.";
    if (c == TOOL_ERASE)
        return game->clues[game->board.selected] && !v->entering ? "That number is part of the puzzle."
                                                                 : "This square is empty.";
    return c >= DIGIT_1 && c <= DIGIT_9 ? "All nine are placed." : "Not for a puzzle of your own.";
}
static void command_part(Page *g, const View *v, const Element *e, uint32_t reach) {
    Command c = e->button;
    bool opens = c == DIFFICULTY || c == MORE;
    bool owner =
        opens && ((menu_shown(v) && v->menus.owner == (int)c) || (v->calendar.open && c == DIFFICULTY));
    uint32_t states = (owner ? USED : USED & reach) & (command_enabled(v, c) ? ~0u : ~IM_PEER_STATE_ENABLED);
    Part *p = part(g, 0, KEY(IS_COMMAND, 0, c), IM_ROLE_BUTTON, e->name, e->box, states, IM_PAT_INVOKE);
    p->shortcut = shortcut(c);
    p->help = command_enabled(v, c) ? NULL : why_off(v, c);
    if (opens) {
        p->patterns = IM_PAT_EXPAND_COLLAPSE;
        p->open = owner;
    }
    if (c == DIFFICULTY) {
        p->patterns |= IM_PAT_VALUE;
        p->value = level_names[v->title];
        p->fixed = true;
    }
    if (c == TOOL_NOTES) {
        p->patterns = IM_PAT_TOGGLE;
        p->on = v->notes;
    }
    if (c >= DIGIT_1 && c <= DIGIT_9) {
        int digit = c - DIGIT_1 + 1;
        char *name = begin(g);
        number(g, digit);
        if (!v->hide_counts && !v->entering) {
            add(g, ", ");
            add(g, v->remaining[digit - 1]);
        }
        end(g);
        p->name = name;
        p->on = v->lock == digit;
        if (!v->entering)
            p->patterns |= IM_PAT_TOGGLE;
    }
    if (v->focus == c)
        g->focus = g->count - 1;
}
static void page_parts(Accessible *a, Page *g, uint32_t reach) {
    View *v = a->view;
    // The row above the grid, the grid, the keys under it, the message and the footer: as they are read.
    int row = 0;
    while (row < v->count && v->nodes[row].button != MORE)
        row++;
    for (int i = 0; i < row + 1 && i < v->count; i++) {
        const Element *e = &v->nodes[i];
        if (e->button)
            command_part(g, v, e, reach);
        else if (e->name == v->clock)
            part(g, 0, KEY(IS_TEXT, 0, CLOCK), IM_ROLE_TEXT, e->name, e->box, READ & reach, 0);
    }
    for (int i = row + 1; i < v->count; i++) // what stands over a hidden grid
        if (v->nodes[i].name == v->hidden)
            part(g, 0, KEY(IS_TEXT, a->puzzle, HIDDEN), IM_ROLE_TEXT, v->hidden, v->nodes[i].box,
                 READ & reach, 0);
        else if (v->nodes[i].button == RESUME)
            command_part(g, v, &v->nodes[i], reach);
    grid_parts(a, g, reach);
    for (int i = 0; i < v->key_count; i++)
        if (v->keys[i].button)
            command_part(g, v, &v->keys[i], reach);
    for (int i = row + 1; i < v->count; i++) {
        const Element *e = &v->nodes[i];
        if (e->name == v->said) {
            const char *whole = begin(g);
            if (v->result)
                add(g, v->strong);
            add(g, v->result && im_equal(v->said, " ") ? "" : v->result ? " " : "");
            add(g, v->result && v->said[0] == ' ' ? v->said + 1 : v->said);
            end(g);
            part(g, 0, KEY(IS_TEXT, 0, MESSAGE), IM_ROLE_TEXT, whole, e->box, READ & reach, 0);
        } else if (e->button && e->button != RESUME) { // laid out from the right, and read from the left
            int last = i;
            while (last + 1 < v->count && v->nodes[last + 1].button)
                last++;
            for (int k = last; k >= i; k--)
                command_part(g, v, &v->nodes[k], reach);
            i = last;
        } else if (e->name == v->place || e->name == v->left)
            part(g, 0, KEY(IS_TEXT, 0, e->name == v->place ? PLACE_TEXT : LEFT_TEXT), IM_ROLE_TEXT, e->name,
                 e->box, READ & reach, 0);
    }
}

static bool cut(im_rect box, im_rect room) {
    return box.bottom <= room.top || box.top >= room.bottom || box.right <= room.left ||
           box.left >= room.right;
}
static void menu_parts(Page *g, const View *v) {
    const Menus *m = &v->menus;
    const char *name = m->owner == MORE ? "More" : m->owner == THEME_BUTTON ? "App theme" : "Difficulty";
    int menu = g->count, place = 0;
    part(g, 0, KEY(IS_MENU, m->opening, m->owner), IM_ROLE_MENU, name, m->box, USED, 0);
    g->focus = menu;
    im_rect room = m->menu.layout.viewport;
    room = (im_rect){m->box.left + room.left, m->box.top + room.top, m->box.left + room.right,
                     m->box.top + room.bottom};
    Element parts[MENU_NODES + 1];
    int n = menu_elements(v, parts);
    for (int i = 0; i < n; i++) {
        if (!parts[i].button)
            continue;
        while (m->items[place].kind == IM_MENU_SEPARATOR)
            place++;
        const im_menu_item *item = &m->items[place];
        Part *p =
            part(g, menu, KEY(IS_ENTRY, m->opening, place), IM_ROLE_MENUITEM, item->label, parts[i].box,
                 item->disabled ? USED & ~IM_PEER_STATE_ENABLED : USED, IM_PAT_INVOKE | IM_PAT_SCROLL_ITEM);
        if (cut(p->box, room))
            p->states |= IM_PEER_STATE_OFFSCREEN;
        p->help = item->hint && *item->hint && m->sends[place] != COLOUR_CELL ? keep(g, item->hint) : NULL;
        p->shortcut = m->sends[place] == COLOUR_CELL ? item->hint : NULL;
        if (item->disabled)
            p->help = m->sends[place] == PICK_DAY      ? "Windows gives no date."
                      : m->sends[place] == PICK_OWN    ? "You are entering a puzzle."
                      : v->entering                    ? "Not for a puzzle of your own."
                      : v->game->paused                ? "The puzzle is paused."
                      : m->sends[place] == START_AGAIN ? "Nothing has been entered yet."
                                                       : "Every square is filled.";
        if (m->sends[place] == PICK_LEVEL || m->sends[place] == SETTING) {
            p->patterns |= IM_PAT_SELECTION_ITEM;
            p->selected = item->icon == IM_ICON_CHECKMARK;
        }
        if (m->sends[place] == PICK_DAY)
            p->patterns |= IM_PAT_EXPAND_COLLAPSE;
        if (m->menu.focus == (size_t)place)
            g->focus = g->count - 1;
        place++;
    }
}
static void calendar_parts(Page *g, const View *v) {
    const Calendar *c = &v->calendar;
    int whole = g->count;
    part(g, 0, KEY(IS_CALENDAR, c->opening, 0), IM_ROLE_CALENDAR, "Puzzle of the day", c->box, USED,
         IM_PAT_GRID | IM_PAT_SELECTION | IM_PAT_EXPAND_COLLAPSE)
        ->open = true; // Collapse is Escape: back to the entry it came from
    g->focus = whole;
    im_rect head = calendar_box(c, 0);
    head.right = head.left;
    head.left = c->box.left;
    const char *month = begin(g);
    char date[32];
    calendar_name((Date){c->year, c->month, 1}, date);
    const char *p = date; // "Tuesday 1 December 2026" without its day
    for (int gaps = 0; gaps < 2; p++)
        gaps += *p == ' ';
    add(g, p);
    end(g);
    part(g, whole, KEY(IS_TEXT, c->opening, MONTH), IM_ROLE_TEXT, month, head, READ, 0);
    for (int i = 0; i < 2; i++) {
        Part *turn = part(g, whole, KEY(IS_TURN, c->opening, i), IM_ROLE_BUTTON,
                          i ? "Next month" : "Previous month", calendar_box(c, i),
                          calendar_enabled(c, i) ? HERE : HERE & ~IM_PEER_STATE_ENABLED, IM_PAT_INVOKE);
        turn->shortcut = i ? "Page Down" : "Page Up";
        if (!calendar_enabled(c, i))
            turn->help = i ? "Later puzzles are not made yet." : "There is no earlier month.";
    }
    for (int i = 0; i < 42; i++) {
        Date day = calendar_day(c, i);
        uint32_t n = ordinal(day);
        if (!n)
            continue;
        calendar_name(day, date);
        const char *name = begin(g);
        add(g, date);
        if (n == ordinal(c->today))
            add(g, ", today");
        if (n == ordinal(c->chosen)) // the ring
            add(g, ", open now");
        end(g);
        Part *d = part(g, whole, KEY(IS_DAY, c->opening, n), IM_ROLE_DATAITEM, name, calendar_box(c, i + 2),
                       calendar_enabled(c, i + 2) ? USED : USED & ~IM_PEER_STATE_ENABLED,
                       IM_PAT_INVOKE | IM_PAT_GRID_ITEM | IM_PAT_SELECTION_ITEM);
        d->row = i / 7;
        d->column = i % 7;
        d->selected = n == ordinal(c->focus); // choosing a day is going to it, as with the arrows
        d->help = calendar_enabled(c, i + 2) ? NULL : "This day has not come yet.";
        if (n == ordinal(c->focus))
            g->focus = g->count - 1;
    }
}

/* "Medium, best 08:55, average 12:30": a line of two values takes its words from the first line. */
static void line_words(Page *g, const Reading *r, const ReadLine *l) {
    if (l->strong) {
        add(g, l->strong);
        add(g, " ");
    }
    add(g, l->text);
    if (!l->value)
        return;
    const char *dot = l->value;
    while (*dot && !((uint8_t)dot[0] == 0xc2 && (uint8_t)dot[1] == 0xb7))
        dot++;
    if (!*dot || l == r->lines) {
        add(g, ", ");
        for (const char *p = l->value; *p; p++) {
            char one[2] = {*p};
            if ((uint8_t)*p == 0xc2)
                add(g, "and"), p++;
            else
                add(g, one);
        }
        return;
    }
    char first[16] = "";
    memcpy(first, l->value, (size_t)(dot - l->value) - 1);
    add(g, ", best ");
    add(g, first);
    add(g, ", average ");
    add(g, dot + 3);
}
static void dialog_parts(Accessible *a, Page *g, uint32_t reach) {
    const View *v = a->view;
    const Question *q = &v->question;
    Element parts[QUESTION_NODES];
    int n = question_elements(v, parts), whole = g->count, line = 0, setting = 0;
    const im_dialog_layout *l = &q->dialog.layout;
    im_rect room = {l->bounds.left, title_height(v) + l->content.top, l->bounds.right,
                    title_height(v) + l->commands.top};
    bool all = !q->ask.reading && !q->ask.settings;
    Part *d = part(g, 0, KEY(IS_DIALOG, q->opening, 0), IM_ROLE_WINDOW, q->ask.title, parts[1].box,
                   HERE | IM_PEER_STATE_MODAL, IM_PAT_WINDOW);
    d->help = q->ask.text ? keep(g, q->ask.text) : NULL;
    for (int i = 3; i < n; i++) {
        const Element *e = &parts[i];
        if (e->button) {
            bool yes = e->button == SAY_NEXT;
            part(g, whole, KEY(IS_ANSWER, q->opening, yes), IM_ROLE_BUTTON, e->name, e->box, USED & reach,
                 IM_PAT_INVOKE)
                ->shortcut = yes ? NULL : "Escape";
            if (q->dialog.focus == (yes ? IM_DIALOG_PRIMARY : IM_DIALOG_CLOSE))
                g->focus = g->count - 1;
        } else if (!e->wrapped && e->size)
            // The title over lines stays. All that a question says scrolls together.
            part(g, whole, KEY(IS_TEXT, q->opening, 16 + i), IM_ROLE_TEXT, e->name, e->box,
                 all && cut(e->box, room) ? (READ & reach) | IM_PEER_STATE_OFFSCREEN : READ & reach,
                 all ? IM_PAT_SCROLL_ITEM : 0);
        else if (e->wrapped && q->ask.reading && line < q->ask.reading->count && e->size) {
            const ReadLine *r = &q->ask.reading->lines[line];
            if (e->name != (r->strong ? r->strong : r->text))
                continue; // the value of a line, or the block of several
            im_rect box = {l->content.left, room.top + r->top - q->dialog.offset, l->content.right, 0};
            box.bottom = box.top + r->height;
            const char *name = begin(g);
            line_words(g, q->ask.reading, r);
            end(g);
            part(g, whole, KEY(IS_LINE, q->opening, line++), IM_ROLE_TEXT, name, box,
                 cut(box, room) ? (READ & reach) | IM_PEER_STATE_OFFSCREEN : READ & reach,
                 IM_PAT_SCROLL_ITEM);
        } else if (q->ask.settings && e->fill == CARD) {
            const Element *control = e + 3;
            uint32_t states = USED & reach;
            if (cut(control->box, room))
                states |= IM_PEER_STATE_OFFSCREEN;
            bool theme = setting == SET_THEME;
            Part *p =
                part(g, whole, KEY(IS_SETTING, q->opening, setting),
                     theme ? IM_ROLE_BUTTON : IM_ROLE_TOGGLESWITCH, e[1].name, control->box, states,
                     IM_PAT_SCROLL_ITEM | (theme ? IM_PAT_EXPAND_COLLAPSE | IM_PAT_VALUE : IM_PAT_TOGGLE));
            p->help = e[2].name;
            if (theme) {
                p->value = theme_names[v->cards.theme];
                p->fixed = true;
                p->open = menu_shown(v);
                if (p->open)
                    p->states |= IM_PEER_STATE_ENABLED;
            } else
                p->on = v->cards.switches[setting].is_on;
            if (q->dialog.focus == IM_DIALOG_CONTENT && v->cards.at == setting)
                g->focus = g->count - 1;
            i += theme ? 5 : 3;
            setting++;
        }
    }
}

/* The level, the time and the buttons above the page, and the place and the count under it while they stay.
 */
static bool pinned(const View *v, const Part *p) {
    unsigned kind = p->key >> 56, which = p->key & ((1 << 24) - 1);
    if (kind == IS_COMMAND || which == CLOCK)
        return kind == IS_COMMAND ? which <= MORE : kind == IS_TEXT;
    return kind == IS_TEXT && (which == PLACE_TEXT || which == LEFT_TEXT) && v->page.foot_stays;
}
const Page *accessible_page(Accessible *a) {
    View *v = a->view;
    Page *g = &a->pages[!a->now];
    g->count = 0;
    g->used = 0;
    g->full = !question_place(v); // before its first drawing too
    g->focus = -1;
    bool dialog = question_shown(v), over = menu_shown(v) || v->calendar.open;
    part(g, -1, KEY(IS_WINDOW, 0, 0), IM_ROLE_WINDOW, "Sudoku",
         (im_rect){0, 0, v->client_width, v->client_height}, HERE, 0);
    int page = g->count;
    page_parts(a, g, dialog ? IM_PEER_STATE_KEYBOARD_FOCUSABLE : over ? ~IM_PEER_STATE_ENABLED : ~0u);
    // What the page has scrolled out of the window can be brought back. The row and the foot stay while they
    // can.
    for (int i = page; page_scrolls(v) && i < g->count; i++) {
        Part *p = &g->parts[i];
        if (pinned(v, p))
            continue;
        p->patterns |= IM_PAT_SCROLL_ITEM;
        if (cut(p->box, v->page.room))
            p->states |= IM_PEER_STATE_OFFSCREEN;
    }
    if (dialog)
        dialog_parts(a, g, over ? ~IM_PEER_STATE_ENABLED : ~0u);
    if (v->calendar.open)
        calendar_parts(g, v);
    else if (menu_shown(v))
        menu_parts(g, v);
    return g;
}

/* ---- the peers ---- */

static Page *shown(Accessible *a) { return &a->pages[a->now]; }
static const Part *find(Accessible *a, im_peer_id id) {
    Page *g = shown(a);
    for (int i = 0; i < g->count; i++)
        if (g->ids[i] == id)
            return &g->parts[i];
    return NULL;
}
/* What a client reads. While the page is being told there is no answer that holds. */
static im_peer_result told(Accessible *a, im_peer_id id, const Part **out) {
    if (a->busy)
        return IM_PEER_ERR_DISABLED;
    *out = find(a, id);
    return *out ? IM_PEER_OK : IM_PEER_ERR_REMOVED;
}
/* A key or a pointer that is down has begun something for the focus and the page as they were. What a client
   does ends that, as Escape would, so its release answers nothing and stops nothing. */
static void let_go(View *v) {
    cancel_press(v);
    v->calendar.held = false;
    v->calendar.pressed = -1;
    im_menu *m = &v->menus.menu;
    m->captured = m->panning = false;
    m->pressed_key = 0;
    m->pressed = SIZE_MAX;
    v->question.dialog.captured = v->question.dialog.space_pressed = false;
    if (v->question.ask.settings)
        settings_cancel(v);
}
/* The element as the page has it at this moment, however long ago the client was given it. */
static im_peer_result reach(Accessible *a, im_peer_id id, const Part **out) {
    if (a->busy)
        return IM_PEER_ERR_DISABLED;
    layout(a->view);
    accessible_update(a);
    const Part *p = a->made ? find(a, id) : NULL;
    if (!p)
        return IM_PEER_ERR_REMOVED;
    *out = p;
    if (!(p->states & IM_PEER_STATE_ENABLED))
        return IM_PEER_ERR_DISABLED;
    let_go(a->view);
    return IM_PEER_OK;
}
static void after(Accessible *a) {
    layout(a->view);
    accessible_update(a);
    a->acting = IM_PEER_NONE;
}
/* The bridge compares the property before and after the action, and tells of it. */
static void acts(Accessible *a, im_peer_id id, im_peer_property property) {
    a->acting = id;
    a->telling = property;
}
static void press(Accessible *a, int key, uint32_t mods) {
    im_event e = {.kind = IM_KEY_DOWN, .key = key, .mods = mods, .physical_shift = mods & IM_MOD_SHIFT};
    a->pressing = true; // one action is told of once
    a->send(&e);
    e.kind = IM_KEY_UP;
    a->send(&e);
    a->pressing = false;
}
enum {
    RETURN = 13,
    ESCAPE = 27,
    SPACE = 32,
    PAGE_UP = 33,
    PAGE_DOWN = 34,
    RIGHT = 39,
    DELETE = 46,
    PASTE = 'V'
};

static void choose_square(Accessible *a, int i) {
    View *v = a->view;
    v->focus = NONE;
    v->grid_keyboard = v->keyboard = true;
    if (v->game->board.selected == i)
        return;
    v->target = i;
    a->run(CELL);
}
/* The page's own focus goes to the part, as Tab or an arrow would bring it there. */
static bool focus_part(Accessible *a, const Part *p) {
    View *v = a->view;
    int n = which(p);
    switch (kind(p)) {
    case IS_COMMAND:
        v->focus = (Command)n;
        v->keyboard = true;
        v->grid_keyboard = false;
        return true;
    case IS_SQUARE:
        choose_square(a, n);
        return true;
    case IS_ENTRY:
        menu_focus(v, (size_t)n);
        v->keyboard = true;
        return true;
    case IS_DAY:
        return calendar_focus(v, (uint32_t)n);
    case IS_ANSWER:
        v->question.dialog.focus = n ? IM_DIALOG_PRIMARY : IM_DIALOG_CLOSE;
        v->question.keyboard = true;
        return true;
    case IS_SETTING:
        settings_choose(v, n);
        v->question.keyboard = true;
        return true;
    default:
        return false;
    }
}
bool accessible_focus(Accessible *a, im_peer_id id) {
    const Part *p;
    if (reach(a, id, &p) != IM_PEER_OK || !(p->states & IM_PEER_STATE_KEYBOARD_FOCUSABLE))
        return false;
    bool done = focus_part(a, p);
    after(a);
    return done;
}

static im_peer_result invoke(im_peer_tree *tree, im_peer_id id, void *context) {
    (void)tree;
    Accessible *a = context;
    View *v = a->view;
    const Part *p;
    im_peer_result r = reach(a, id, &p);
    if (r != IM_PEER_OK)
        return r;
    int n = which(p);
    if (kind(p) == IS_TURN)
        press(a, n ? PAGE_DOWN : PAGE_UP, 0);
    else if (kind(p) == IS_GRID)
        press(a, PASTE, IM_MOD_CTRL);
    else if (kind(p) == IS_SQUARE) { // a click, which enters a locked digit
        v->target = n;
        v->focus = NONE;
        a->run(v->lock && key_enabled(v, LOCK_CELL) ? LOCK_CELL : CELL);
    } else if (focus_part(a, p))
        press(a, kind(p) == IS_ANSWER ? SPACE : RETURN, 0);
    after(a);
    return IM_PEER_OK;
}
static im_peer_result toggle(im_peer_tree *tree, im_peer_id id, void *context) {
    (void)tree;
    Accessible *a = context;
    const Part *p;
    im_peer_result r = reach(a, id, &p);
    if (r != IM_PEER_OK)
        return r;
    int n = which(p);
    acts(a, id, IM_PEER_PROP_TOGGLE_STATE);
    if (kind(p) == IS_COMMAND && n >= DIGIT_1 && n <= DIGIT_9)
        press(a, '1' + n - DIGIT_1, IM_MOD_SHIFT);
    else if (focus_part(a, p))
        press(a, SPACE, 0);
    after(a);
    return IM_PEER_OK;
}
static im_peer_result toggle_state(im_peer_tree *tree, im_peer_id id, void *context,
                                   im_peer_toggle_state *out) {
    (void)tree;
    const Part *p;
    im_peer_result r = told(context, id, &p);
    if (r != IM_PEER_OK)
        return r;
    *out = p->on ? IM_TOGGLE_STATE_ON : IM_TOGGLE_STATE_OFF;
    return IM_PEER_OK;
}
static im_peer_result unfold(Accessible *a, im_peer_id id, bool open) {
    const Part *p;
    im_peer_result r = reach(a, id, &p);
    if (r != IM_PEER_OK)
        return r;
    if (p->open == open)
        return IM_PEER_OK;
    acts(a, id, IM_PEER_PROP_EXPAND_STATE);
    bool calendar = kind(p) == IS_CALENDAR;
    if (!open)
        press(a, ESCAPE, 0);
    else if (focus_part(a, p))
        press(a, kind(p) == IS_ENTRY ? RIGHT : SPACE, 0);
    if (!open && !calendar && menu_shown(a->view))
        press(a, ESCAPE, 0); // the calendar goes back to the menu it came from
    after(a);
    return IM_PEER_OK;
}
static im_peer_result expand(im_peer_tree *tree, im_peer_id id, void *context) {
    (void)tree;
    return unfold(context, id, true);
}
static im_peer_result collapse(im_peer_tree *tree, im_peer_id id, void *context) {
    (void)tree;
    return unfold(context, id, false);
}
static im_peer_result expand_state(im_peer_tree *tree, im_peer_id id, void *context,
                                   im_peer_expand_state *out) {
    (void)tree;
    const Part *p;
    im_peer_result r = told(context, id, &p);
    if (r != IM_PEER_OK)
        return r;
    *out = p->open ? IM_EXPAND_EXPANDED : IM_EXPAND_COLLAPSED;
    return IM_PEER_OK;
}
static im_peer_result get_value(im_peer_tree *tree, im_peer_id id, void *context, char *out, size_t room,
                                size_t *length) {
    (void)tree;
    const Part *p;
    im_peer_result r = told(context, id, &p);
    if (r != IM_PEER_OK)
        return r;
    const char *text = p->value ? p->value : "";
    size_t n = im_length(text);
    if (length)
        *length = n;
    if (out && room) {
        n = n < room ? n : room - 1;
        memcpy(out, text, n);
        out[n] = 0;
    }
    return IM_PEER_OK;
}
static im_peer_result read_only(im_peer_tree *tree, im_peer_id id, void *context, bool *out) {
    (void)tree;
    const Part *p;
    im_peer_result r = told(context, id, &p);
    if (r != IM_PEER_OK)
        return r;
    *out = p->fixed;
    return IM_PEER_OK;
}
/* A digit or nothing, as with Notes off. */
static im_peer_result set_value(im_peer_tree *tree, im_peer_id id, void *context, const char *text,
                                size_t length) {
    (void)tree;
    Accessible *a = context;
    View *v = a->view;
    const Part *p;
    im_peer_result r = reach(a, id, &p);
    if (r != IM_PEER_OK)
        return r;
    if (kind(p) != IS_SQUARE || p->fixed)
        return IM_PEER_ERR_READONLY;
    if (length > 1 || (length && (text[0] < '1' || text[0] > '9')))
        return IM_PEER_ERR_INVALID;
    int i = which(p), digit = length ? text[0] - '0' : 0;
    const Position *board = &v->game->board;
    if (digit ? board->grid[i] == digit : !board->grid[i] && !board->notes[i])
        return IM_PEER_OK;
    if (digit && !key_enabled(v, DIGIT_1 + digit - 1))
        return IM_PEER_ERR_DISABLED; // all nine are placed
    acts(a, id, IM_PEER_PROP_VALUE);
    bool notes = v->notes;
    choose_square(a, i);
    v->notes = false;
    press(a, digit ? '0' + digit : DELETE, 0);
    v->notes = notes;
    after(a);
    // The page can still say no: the last number of the day's puzzle needs the date.
    bool entered = digit ? board->grid[i] == digit : !board->grid[i] && !board->notes[i];
    return entered ? IM_PEER_OK : IM_PEER_ERR_DISABLED;
}

static im_peer_result selection(im_peer_tree *tree, im_peer_id id, void *context,
                                im_peer_selection_info *out) {
    (void)tree;
    const Part *whole;
    im_peer_result r = told(context, id, &whole);
    if (r != IM_PEER_OK)
        return r;
    Page *g = shown(context);
    *out = (im_peer_selection_info){.is_selection_required = true};
    for (int i = 0; i < g->count; i++)
        out->selected_count +=
            g->parts[i].selected && g->parts[i].parent >= 0 && g->ids[g->parts[i].parent] == id;
    return IM_PEER_OK;
}
static im_peer_result selected_items(im_peer_tree *tree, im_peer_id id, void *context, im_peer_id *out,
                                     uint32_t room, uint32_t *count) {
    (void)tree;
    const Part *whole;
    im_peer_result r = told(context, id, &whole);
    if (r != IM_PEER_OK)
        return r;
    Page *g = shown(context);
    uint32_t n = 0;
    for (int i = 0; i < g->count; i++)
        if (g->parts[i].selected && g->parts[i].parent >= 0 && g->ids[g->parts[i].parent] == id) {
            if (out && n < room)
                out[n] = g->ids[i];
            n++;
        }
    if (count)
        *count = n;
    return IM_PEER_OK;
}
static im_peer_result select_item(im_peer_tree *tree, im_peer_id id, void *context) {
    Accessible *a = context;
    const Part *p;
    im_peer_result r = reach(a, id, &p);
    if (r != IM_PEER_OK)
        return r;
    if (kind(p) == IS_ENTRY)
        return p->selected ? IM_PEER_OK : invoke(tree, id, context);
    acts(a, id, IM_PEER_PROP_IS_SELECTED);
    bool done = focus_part(a, p);
    after(a);
    return done ? IM_PEER_OK : IM_PEER_ERR_INVALID;
}
static im_peer_result keep_choice(im_peer_tree *tree, im_peer_id id, void *context) {
    (void)tree;
    (void)id;
    (void)context;
    return IM_PEER_ERR_INVALID; // one is always chosen
}
static im_peer_result is_selected(im_peer_tree *tree, im_peer_id id, void *context, bool *out,
                                  im_peer_id *container) {
    (void)tree;
    Accessible *a = context;
    const Part *p;
    im_peer_result r = told(a, id, &p);
    if (r != IM_PEER_OK)
        return r;
    if (out)
        *out = p->selected;
    if (container)
        *container = shown(a)->ids[p->parent];
    return IM_PEER_OK;
}
static im_peer_result grid_size(im_peer_tree *tree, im_peer_id id, void *context, int32_t *rows,
                                int32_t *columns) {
    (void)tree;
    const Part *p;
    im_peer_result r = told(context, id, &p);
    if (r != IM_PEER_OK)
        return r;
    *rows = kind(p) == IS_GRID ? 9 : 6;
    *columns = kind(p) == IS_GRID ? 9 : 7;
    return IM_PEER_OK;
}
static im_peer_result grid_item(im_peer_tree *tree, im_peer_id id, void *context, int32_t row, int32_t column,
                                im_peer_id *out) {
    (void)tree;
    const Part *whole;
    im_peer_result r = told(context, id, &whole);
    if (r != IM_PEER_OK)
        return r;
    Page *g = shown(context);
    for (int i = 0; i < g->count; i++) {
        const Part *p = &g->parts[i];
        if (p->patterns & IM_PAT_GRID_ITEM && g->ids[p->parent] == id && p->row == row &&
            p->column == column) {
            *out = g->ids[i];
            return IM_PEER_OK;
        }
    }
    return IM_PEER_ERR_OUT_OF_RANGE;
}
static im_peer_result item_place(im_peer_tree *tree, im_peer_id id, void *context,
                                 im_peer_grid_item_info *out) {
    (void)tree;
    Accessible *a = context;
    const Part *p;
    im_peer_result r = told(a, id, &p);
    if (r != IM_PEER_OK)
        return r;
    *out = (im_peer_grid_item_info){p->row, p->column, 1, 1, shown(a)->ids[p->parent]};
    return IM_PEER_OK;
}
static im_peer_result scroll_to(im_peer_tree *tree, im_peer_id id, void *context) {
    (void)tree;
    Accessible *a = context;
    const Part *p;
    im_peer_result r = reach(a, id, &p);
    if (r != IM_PEER_OK)
        return r;
    if (kind(p) == IS_ENTRY) {
        menu_reveal(a->view, (size_t)which(p));
        after(a);
        a->send(&(im_event){.kind = IM_POINTER_LEAVE});
        return IM_PEER_OK;
    }
    if (!question_shown(a->view)) {
        page_show(a->view, p->box);
        after(a);
        a->send(&(im_event){.kind = IM_POINTER_LEAVE});
        return IM_PEER_OK;
    }
    im_content_dialog *d = &a->view->question.dialog;
    im_fixed top = title_height(a->view) + d->layout.content.top,
             bottom = title_height(a->view) + d->layout.commands.top;
    im_fixed to = d->offset;
    if (p->box.bottom > bottom)
        to += p->box.bottom - bottom + DIP(8);
    if (p->box.top - (to - d->offset) < top)
        to = d->offset + p->box.top - top - DIP(8);
    d->offset = to < 0 ? 0 : to > d->layout.limit ? d->layout.limit : to;
    after(a);
    a->send(&(im_event){.kind = IM_POINTER_LEAVE}); // the window draws what has moved
    return IM_PEER_OK;
}
static im_peer_result window_info(im_peer_tree *tree, im_peer_id id, void *context,
                                  im_peer_window_info *out) {
    (void)tree;
    const Part *p;
    im_peer_result r = told(context, id, &p);
    if (r != IM_PEER_OK)
        return r;
    *out = (im_peer_window_info){.is_modal = true,
                                 .interaction_state = IM_WINDOW_INTERACTION_READY_FOR_USER_INTERACTION};
    return IM_PEER_OK;
}
static im_peer_result window_close(im_peer_tree *tree, im_peer_id id, void *context) {
    (void)tree;
    Accessible *a = context;
    const Part *p;
    im_peer_result r = reach(a, id, &p);
    if (r != IM_PEER_OK)
        return r;
    if (menu_shown(a->view))
        press(a, ESCAPE, 0);
    press(a, ESCAPE, 0);
    after(a);
    return IM_PEER_OK;
}
static const im_peer_pattern_ops patterns = {.invoke = invoke,
                                             .toggle = toggle,
                                             .get_toggle_state = toggle_state,
                                             .get_value = get_value,
                                             .set_value = set_value,
                                             .value_is_readonly = read_only,
                                             .expand = expand,
                                             .collapse = collapse,
                                             .get_expand_state = expand_state,
                                             .selection_get = selection,
                                             .selection_get_items = selected_items,
                                             .selection_item_select = select_item,
                                             .selection_item_add = select_item,
                                             .selection_item_remove = keep_choice,
                                             .selection_item_is_selected = is_selected,
                                             .scroll_into_view = scroll_to,
                                             .grid_get = grid_size,
                                             .grid_get_item = grid_item,
                                             .grid_item_get = item_place,
                                             .window_get = window_info,
                                             .window_close = window_close};

static bool equal(const char *a, const char *b) { return a == b || (a && b && im_equal(a, b)); }
static void changed(im_peer_tree *t, im_peer_id id, im_peer_property property, int from, int to) {
    im_peer_event e = {.kind = IM_PEER_EVENT_PROPERTY_CHANGED,
                       .peer = id,
                       .property = property,
                       .old_int = from,
                       .new_int = to};
    im_peer_raise_event(t, &e);
}
/* Bring one peer to its part. `old` is what it was, or NULL for a new one. */
static bool bring(Accessible *a, im_peer_id id, const Part *p, const Part *old) {
    im_peer_tree *t = &a->tree;
    int told = a->acting == id ? (int)a->telling : -1;
    // SELECTED is left out: the SDK would tell of the flag beside the event that its pattern sends.
    uint32_t states = p->states | (p->fixed ? IM_PEER_STATE_READONLY : 0) |
                      (t->focused_peer == id ? IM_PEER_STATE_FOCUSED : 0);
    if (im_peer_set_state_flags(t, id, states) != IM_PEER_OK ||
        im_peer_set_bounds(t, id, p->box) != IM_PEER_OK)
        return false;
    if (old && !equal(old->name, p->name) &&
        im_peer_set_name(t, id, p->name, im_length(p->name)) != IM_PEER_OK)
        return false;
    const char *help = p->help ? p->help : "", *shortcut = p->shortcut ? p->shortcut : "";
    if (!equal(old ? old->help : NULL, p->help) &&
        im_peer_set_help_text(t, id, help, im_length(help)) != IM_PEER_OK)
        return false;
    if (!equal(old ? old->shortcut : NULL, p->shortcut) &&
        im_peer_set_accelerator_key(t, id, shortcut, im_length(shortcut)) != IM_PEER_OK)
        return false;
    if (!old)
        return true;
    if (old->patterns != p->patterns && im_peer_set_patterns(t, id, p->patterns, &patterns, a) != IM_PEER_OK)
        return false;
    if (!equal(old->value, p->value) && p->value && told != IM_PEER_PROP_VALUE) {
        const char *was = old->value ? old->value : "";
        im_peer_event e = {.kind = IM_PEER_EVENT_PROPERTY_CHANGED,
                           .peer = id,
                           .property = IM_PEER_PROP_VALUE,
                           .old_text = was,
                           .old_text_len = im_length(was),
                           .new_text = p->value,
                           .new_text_len = im_length(p->value)};
        im_peer_raise_event(t, &e);
    }
    if (old->on != p->on && told != IM_PEER_PROP_TOGGLE_STATE)
        changed(t, id, IM_PEER_PROP_TOGGLE_STATE, old->on, p->on);
    if (old->open != p->open && told != IM_PEER_PROP_EXPAND_STATE)
        changed(t, id, IM_PEER_PROP_EXPAND_STATE, old->open, p->open);
    if (old->selected != p->selected && told != IM_PEER_PROP_IS_SELECTED)
        changed(t, id, IM_PEER_PROP_IS_SELECTED, old->selected, p->selected);
    if (!old->selected && p->selected && told != IM_PEER_PROP_IS_SELECTED)
        im_peer_raise_event(t, &(im_peer_event){.kind = IM_PEER_EVENT_SELECTION_ITEM_SELECTED, .peer = id});
    return true;
}
/* The number of the puzzle that is shown. A new one has new elements. */
static void count_what_is_new(Accessible *a) {
    const View *v = a->view;
    const Heard *h = &a->heard;
    if (!a->listening || h->entering != v->entering ||
        (!v->entering && memcmp(h->clues, v->game->clues, sizeof h->clues)))
        a->puzzle++;
}
static bool bring_all(Accessible *a, const Page *was, Page *is) {
    im_peer_tree *t = &a->tree;
    static int from[PARTS]; // the place in the old list, or -1
    static bool kept[PARTS];
    memset(kept, 0, sizeof kept);
    int at = 0;
    for (int i = 0; i < is->count; i++) {
        from[i] = -1;
        for (int k = 0; k < was->count; k++, at++) {
            at = at < was->count ? at : 0;
            if (was->parts[at].key == is->parts[i].key) {
                from[i] = at;
                kept[at++] = true;
                break;
            }
        }
        is->ids[i] = from[i] < 0 ? IM_PEER_NONE : was->ids[from[i]];
    }
    // What is new comes first and the focus goes there, so that it never is on something that is gone.
    im_peer_id last[PARTS];
    for (int i = 0; i < is->count; i++) {
        const Part *p = &is->parts[i];
        if (p->parent >= 0)
            last[i] = IM_PEER_NONE;
        if (!is->ids[i]) {
            im_peer_desc d = {.role = p->role,
                              .state_flags = p->states,
                              .bounds = p->box,
                              .explicit_name = p->name,
                              .pattern_mask = p->patterns,
                              .pattern_ops = &patterns,
                              .pattern_ctx = a};
            im_peer_id parent = p->parent < 0 ? IM_PEER_NONE : is->ids[p->parent];
            if (im_peer_create(t, parent, &d, &is->ids[i]) != IM_PEER_OK)
                return false;
            if (p->parent >= 0 && im_peer_move_after(t, is->ids[i], last[p->parent]) != IM_PEER_OK)
                return false;
        }
        if (p->parent >= 0)
            last[p->parent] = is->ids[i];
        else if (im_title_bar_create_peer(&a->view->caption, t, is->ids[i], &last[i]) != IM_PEER_OK ||
                 im_peer_move_after(t, last[i], IM_PEER_NONE) != IM_PEER_OK)
            return false;
        if (!bring(a, is->ids[i], p, from[i] < 0 ? NULL : &was->parts[from[i]]))
            return false;
    }
    if (is->focus >= 0)
        im_peer_set_focus(t, is->ids[is->focus]);
    for (int i = 0; i < was->count; i++)
        if (!kept[i] && im_peer_is_alive(t, was->ids[i]) && im_peer_remove(t, was->ids[i]) != IM_PEER_OK)
            return false;
    return true;
}
void accessible_update(Accessible *a) {
    if (a->busy || a->pressing)
        return;
    a->busy = true;
    count_what_is_new(a);
    int focus = shown(a)->count && shown(a)->focus >= 0 ? shown(a)->focus : -1;
    im_peer_id was = focus < 0 ? IM_PEER_NONE : shown(a)->ids[focus];
    Page *old = shown(a), *new = (Page *)accessible_page(a);
    if (!a->made)
        old->count = 0;
    a->now = !a->now;
    a->made = !new->full && bring_all(a, old, new);
    if (!a->made) {
        im_peer_remove(&a->tree, a->tree.root); // nobody hears an old page
        new->count = 0;
    }
    bool moved = a->made && new->focus >= 0 && new->ids[new->focus] != was;
    if (a->made) { // without peers, or without memory to say it, the news waits for the next time
        static Heard before;
        bool listened = a->listening;
        before = a->heard;
        const char *news = accessible_news(a, moved);
        if (*news &&
            im_peer_raise_notification(&a->tree, a->tree.root, IM_NOTIFY_ACTION_COMPLETED, IM_NOTIFY_ALL,
                                       news, im_length(news), "Sudoku") != IM_PEER_OK) {
            a->heard = before;
            a->listening = listened;
        }
    }
    a->busy = false;
}
bool accessible_init(Accessible *a, View *view, im_allocator allocator) {
    a->view = view;
    a->allocator = allocator;
    return im_peer_tree_init(&a->tree, allocator) == IM_PEER_OK;
}
void accessible_release(Accessible *a) {
    im_peer_remove(&a->tree, a->tree.root); // the title bar's own peers too
    im_peer_tree_destroy(&a->tree);
    a->made = false;
}
