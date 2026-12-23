/* The program in each of the 14 states of the design and in the questions that tools/check_questions.py holds
   against the design's dialog, for the capture and for the tests. */
#include "states.h"
#include <impossible/text.h>

Game game;
View view;
const char *scene;
SaveFile file;
static uint64_t still(void) { return 0; }
Flow flow = {.view = &view, .file = &file, .now = still};
const char *const states[STATES] = {"playing",
                                    "all-notes",
                                    "hint",
                                    "clash",
                                    "solved",
                                    "paused",
                                    "own-puzzle",
                                    "colours-and-lock",
                                    "new-puzzle",
                                    "difficulty-menu",
                                    "more-menu",
                                    "statistics",
                                    "how-to-play",
                                    "settings",
                                    [DESIGNED + ASK_OPENING] = "opening",
                                    [DESIGNED + ASK_NEWER] = "newer-file",
                                    [DESIGNED + ASK_UNREAD] = "unreadable-file",
                                    [DESIGNED + ASK_LEAVING] = "close-without-saving"};

/* The day of the design's page. */
static bool design_day(Date *day) {
    *day = (Date){2026, 12, 17};
    return true;
}
bool prepare(void) {
    bool medium = im_equal(scene, "all-notes") || im_equal(scene, "hint"), clash = im_equal(scene, "clash");
    const char *board =
        medium ? "000070009890420070600019025004060007000541000300080500180230006060058034200090000"
               : "009004012821609040030801000003450078007060400450087900000706050010305284390200700";
    uint8_t clues[81];
    for (int i = 0; i < 81; i++)
        clues[i] = board[i] - '0';
    if (game_init(&game, clues) != SOLVE_UNIQUE || !view_init(&view, &game))
        return false;
    if (im_equal(scene, "hint")) {
        view.title = 1;
        if (hint_start(&game, &view.hint, CHAIN_BUDGET) != HINT_WHERE)
            return false;
        game.board.selected = view.hint.target;
        message_hint(&view, hint_next(&game, &view.hint));
    } else if (im_equal(scene, "own-puzzle")) {
        static Own own;
        own_open(&own, &view, 0);
        int cells[] = {0, 1, 4, 9, 12, 13, 14, 19, 20, 25};
        int digits[] = {5, 3, 7, 6, 1, 9, 5, 9, 8, 6};
        for (int i = 0; i < 11; i++) {
            view.target = i < 10 ? cells[i] : 27;
            own_command(&own, &view, CELL);
            if (i < 10)
                own_command(&own, &view, DIGIT_1 + digits[i] - 1);
        }
    } else if (im_equal(scene, "solved")) {
        for (int i = 0; i < 81; i++)
            if (!clues[i]) {
                game.board.selected = i;
                Move m = game_edit(&game, PLACE, game.answer[i], 0);
                if (m != CHANGED && m != FINISHED)
                    return false;
            }
        if (!game.board.solved)
            return false;
        game.elapsed = 476000;
        view.level = 0;
        view.best_ms = 252000;
        message_result(&view);
    } else if (medium) {
        view.title = 1;
        game.board.selected = 38;
        if (game_edit(&game, FILL, 0, 0) != CHANGED)
            return false;
        game.elapsed = 61000;
    } else if (clash) {
        if (game_edit(&game, PLACE, 9, 0) != CHANGED)
            return false;
        game.elapsed = 12000;
        view.check = game_check(&game);
        message_check(&view);
    } else {
        for (int i = 0, k = 0; i < 81; i++)
            if (!clues[i]) {
                if (k == 0 || k == 9 || k == 13) {
                    game.board.selected = i;
                    if (game_edit(&game, PLACE, game.answer[i], 0) != CHANGED)
                        return false;
                }
                k++;
            }
        if (game_edit(&game, FILL, 0, 0) != CHANGED)
            return false;
        for (int i = 0; i < 81; i++) {
            uint16_t mask = game.board.notes[i];
            game.board.notes[i] = 0;
            if (i == 22 || i == 53 || i == 60)
                for (int d = 1, n = 0; d <= 9 && n < 3; d++)
                    if (mask & (1u << d)) {
                        game.board.notes[i] |= 1u << d;
                        n++;
                    }
        }
        game.board.selected = 41;
        if (game_edit(&game, PLACE, game.answer[41], 0) != CHANGED)
            return false;
        game.elapsed = 158000;
        if (im_equal(scene, "colours-and-lock")) {
            game.board.colour[2] = game.board.colour[20] = game.board.colour[29] = 1;
            game.board.colour[6] = game.board.colour[24] = game.board.colour[42] = 2;
            game.board.colour[60] = 3;
            view.lock = 3;
        }
    }
    game.started = 0;
    layout(&view);
    view.menus.today = design_day;
    game.paused = im_equal(scene, "paused");
    layout(&view);
    if (im_equal(scene, "new-puzzle"))
        return question_show(&view, &(Ask){.title = "Start a new puzzle?",
                                           .text = "This replaces your current puzzle and its time.",
                                           .yes = "Start"});
    for (int i = 0; i < ASKS; i++)
        if (im_equal(scene, states[DESIGNED + i])) {
            if (i != ASK_LEAVING) { // the page is empty until the file is read
                static Game none;
                view.game = &none;
                view.vacant = view.hide_counts = view.hide_timer = true;
                view.title = LEVELS + 2;
            }
            return question_show(&view, &flow_asks[i]);
        }
    bool numbers = im_equal(scene, "statistics");
    if (numbers || im_equal(scene, "how-to-play")) {
        file.current.stats[0] = (Statistics){40, 30, 252000, 40 * 402000};
        file.current.stats[1] = (Statistics){30, 20, 535000, 30 * 750000};
        file.current.stats[2] = (Statistics){17, 11, 1147000, 17 * 1488000};
        Date day;
        file.current.streak = (Streak){design_day(&day) ? ordinal(day) : 0, 5};
        return flow_command(&flow, numbers ? PICK_STATISTICS : PICK_HELP);
    }
    if (im_equal(scene, "settings")) {
        file.current.prefs = (Preferences){.clashes = 1, .same = 1, .peers = 1, .remaining = 1, .timer = 1};
        return flow_command(&flow, PICK_SETTINGS);
    }
    bool more = im_equal(scene, "more-menu");
    return (!more && !im_equal(scene, "difficulty-menu")) ||
           menu_open(&view, more ? MORE : DIFFICULTY, false, false);
}

/* tests/test_window.py compares these with the files of Windows. */
const Contrast themes[THEMES] = {
    {"hc1.theme", 0x2d3236, 0xffffff, 0x70ebde, 0xa6a6a6, 0xa1bfde, 0x212d3b, 0x2d3236, 0xb6f6f0},
    {"hc2.theme", 0x000000, 0xffffff, 0x8080ff, 0xa6a6a6, 0xd6b4fd, 0x2b2b2b, 0x000000, 0xffee32},
    {"hcblack.theme", 0x202020, 0xffffff, 0x75e9fc, 0xa6a6a6, 0x8ee3f0, 0x263b50, 0x202020, 0xffffff},
    {"hcwhite.theme", 0xfffaef, 0x3d3d3d, 0x1c5e75, 0x676767, 0x903909, 0xfff5e3, 0xfffaef, 0x202020},
};
void use_contrast(im_appearance *system, const Contrast *t) {
    uint32_t *slot = system->palette.slot;
    system->palette.theme = IM_CONTRAST;
    slot[IM_SLOT_COLOR_WINDOW] = 0xff000000 | t->window;
    slot[IM_SLOT_COLOR_WINDOW_TEXT] = 0xff000000 | t->text;
    slot[IM_SLOT_COLOR_HOTLIGHT] = 0xff000000 | t->link;
    slot[IM_SLOT_COLOR_GRAY_TEXT] = slot[IM_SLOT_COLOR_DISABLED_TEXT] = 0xff000000 | t->grey;
    slot[IM_SLOT_COLOR_HIGHLIGHT] = slot[IM_SLOT_COLOR_CONTROL_ACCENT] = 0xff000000 | t->highlight;
    slot[IM_SLOT_COLOR_HIGHLIGHT_TEXT] = 0xff000000 | t->on_highlight;
    slot[IM_SLOT_COLOR_BUTTON_FACE] = 0xff000000 | t->button;
    slot[IM_SLOT_COLOR_BUTTON_TEXT] = 0xff000000 | t->on_button;
}
