#pragma once
#include "hint.h"
#include "grid.h"
#include "menus.h"
#include "settings.h"
#include <button.h>
#include <controls/title_bar.h>
#include <controls/tooltip.h>
#include <icon.h>
#include <gesture.h>
#include <dirty.h>
#include <impossible/window.h>

typedef enum {
    NONE,
    DIFFICULTY,
    PAUSE,
    NEW_GAME,
    MORE,
    TOOL_UNDO,
    TOOL_REDO,
    TOOL_ERASE,
    TOOL_NOTES,
    TOOL_CHECK,
    TOOL_HINT,
    DIGIT_1,
    DIGIT_9 = DIGIT_1 + 8,
    LOCK_CELL,
    CELL,
    COLOUR_CELL,
    SAY_CLOSE,
    SAY_NEXT,
    SAY_STATISTICS,
    SAY_NEW,
    OWN_CANCEL,
    OWN_START,
    PICK_LEVEL, /* what a menu sends, some with a value in the view */
    PICK_DAY,
    PICK_OWN,
    FILL_CELLS,
    START_AGAIN,
    PICK_STATISTICS,
    PICK_HELP,
    PICK_SETTINGS,
    MENU_FAILED,
    QUESTION_YES,
    QUESTION_CLOSED,
    RESUME,
    OWN_PASTE,
    THEME_BUTTON,
    SETTING /* turn `setting` of the view to `setting_to` */
} Command;
typedef struct {
    const char *name;
    im_rect box;
    Command button;
    im_icon_id icon;
    int size, radius;
    im_fixed digit_size;
    im_rect caption;
    Command owner;
    Face face;
    Role ink, fill;
    bool wrapped; /* text that message_draw or question_draw writes */
    bool pinned;  /* of the row or the foot, which do not scroll */
} Element;
/* What moves the page, and what was last brought into view. */
typedef struct Scroll {
    im_fixed offset, limit;
    im_rect room; /* between the row and the foot, or the end of the window when the foot scrolls too */
    int64_t rest; /* less than a pixel, or in 120ths, that the next event adds to */
    im_scroll_inertia run;
    im_gesture_recognizer touch;
    bool touched, moving, dragged; /* a finger is down on it, that moves it, or the bar has it */
    im_fixed grip;
    uint32_t contact;
    bool foot_stays; /* it scrolls with the page where little is left between the row and it */
    bool known, paused, played, seen; /* `seen`: the focus or the square was in view, */
    im_rect was;                      /* in this room, */
    im_fixed stood;                   /* this far down the page */
    unsigned said;
    Command focus;
    int square;
} Scroll;
typedef struct View {
    Game *game;
    Move move;
    Check check;
    Hint hint;
    Command feedback;
    Grid board;
    im_allocator allocator;
    bool peers, same, clashes, grid_keyboard, focus_lost;
    int hovered_cell, hint_cell;
    Typeface fonts;
    int title, lock, height;
    int lock_before, lock_held; /* what the hold of a key changed, while its contact can still take it back */
    bool hold_locked;
    bool notes, entering, hide_timer, result;
    bool vacant;                          /* no puzzle has been read yet, so nothing is told of one */
    int level;                            /* below 0 for a puzzle of one's own */
    uint64_t best_ms;                     /* of that level, NO_BEST before the first */
    char said[HINT_TEXT + 1], strong[40]; /* the message, and its strong part */
    unsigned times_said;                  /* another number for each message, also for the same words */
    char place[32], left[24], clock[24];
    im_rect grid, tools, digits, notice;
    char hidden[56]; /* what stands over the grid during a pause */
    Element nodes[22], keys[39];
    int key_count;
    char digits_text[9][2], remaining[9][7];
    bool hide_counts, double_click, held;
    uint32_t down_ms;
    im_gesture_recognizer taps;
    Command last_tap;
    im_pointer_kind last_device;
    int target;
    int count;
    Command focus, hover, pressed;
    bool keyboard, active;
    uint32_t hover_contact;
    im_pointer_kind hover_device;
    bool hovers;          /* a mouse or a pen is over the window, */
    int hover_x, hover_y; /* last seen here, in device pixels */
    uint32_t contact;
    im_pointer_kind device;
    int key;
    im_fixed scale;
    im_title_bar caption;
    uint32_t *brand; /* the premultiplied icon, ICON_SIZE square, and then `icon` made from it */
    im_picture icon;
    im_fixed native_left, native_right; /* space Windows keeps for its caption buttons */
    bool native_unknown;                /* Windows gave no measurement on the last paint */
    uint32_t now_ms;
    unsigned text_scale;
    bool reduced; /* Windows asks for little motion */
    im_tooltip_service tips;
    im_tooltip tip;
    Command tip_owner;
    im_palette palette;
    uint64_t ground;                      /* another number for each set of colours */
    im_fixed client_width, client_height; /* of the window as last drawn, in 16.16 DIPs */
    bool own_size;                        /* the window has the page's own size and follows it */
    Scroll page;
    Menus menus;
    Calendar calendar;
    Question question;
    unsigned openings; /* how often a menu, the calendar or a question has opened */
    Cards cards;
    int setting;
    unsigned setting_to;
    int picked_level;
    Date day, picked_day; /* the day of the puzzle shown, if it is one of the day */
} View;
enum { ICON_SIZE = 64, LEAST_SIZE = 320 /* of the window, both ways */ };
/* The size or the line of a text in the size that Windows asks for, and the title bar with such a text. */
im_fixed grown(const View *v, int size);
/* One line of what stands over the hidden grid: a sentence, or the words of it that have room. Copies it to
   `line`, and returns what follows, or NULL after the last. */
const char *cover_line(View *v, const char *p, char *line, im_fixed *width);
im_fixed title_height(const View *v);
#define NO_BEST UINT64_MAX
/* Straight ARGB pixels owned by the caller. Release with im_free. */
uint32_t *window_icon(void);
bool view_init(View *v, Game *game);
void view_release(View *v);
/* What the title bar has at a client pixel, for the hit test of the window. */
im_title_part title_hit(const View *v, int x, int y, unsigned dpi);
void title_reserve(View *v, const im_caption_metrics *native);
void layout(View *v);
Command handle(View *v, const im_event *event);
uint32_t next_frame(const View *v);
im_fixed dip(const View *v, int pixels);
bool page_scrolls(const View *v);
void page_limit(View *v, im_fixed limit); /* how much of the page has no room */
bool page_follow(View *v);
void page_seen(View *v); /* the page has moved to what is new, and is laid out again */
bool page_show(View *v, im_rect box);
void page_stop(View *v);
void page_step(View *v);
bool page_event(View *v, const im_event *e);
im_rect page_bar(const View *v);
void cancel_press(View *v);
void track_square(View *v, const im_event *e, im_pointer_kind device);
void hover_end(View *v);
/* What the time and the window's new size do to the page. It is laid out after that. */
bool view_step(View *v, int width, int height, im_fixed scale, bool active);
/* The colours that the next pictures have. */
void view_style(View *v, const Style *style, bool active, bool mica);
/* Draw the whole window, or pieces of it. When it fails `dest` keeps its pixels. */
bool render(View *v, im_surface *dest, const Style *style, bool active, bool mica);
bool render_pieces(View *v, im_surface *dest, const Style *style, bool active, bool mica,
                   const im_dirty_list *pieces);
/* How each part of the window looks and where it is, as it was last drawn or as it is now. */
typedef struct {
    im_irect box; /* with its ring, its shadow and its line, in device pixels */
    uint64_t look;
} Patch;
enum { PATCHES = 81 + 61 + 8 };
typedef struct Picture {
    uint64_t whole; /* what every pixel may depend on, and 0 before the first */
    int width, height, count;
    Patch parts[PATCHES];
} Picture;
uint64_t look_more(uint64_t look, const void *bytes, size_t n);
void picture_take(View *v, Picture *out, int width, int height);
/* Add where the two differ: the box that was and the box that is, or all of it. */
void picture_changes(const Picture *was, const Picture *is, im_dirty_list *out);
/* Element `index` of the page as it is drawn: the command that it belongs to, and with that its look. */
uint64_t element_look(View *v, int index, Command *last);
im_rect element_reach(const View *v, const Element *e); /* all that it draws, in device pixels */
void key_layout(View *v);
bool tools_fit(View *v, im_fixed width);
im_fixed tools_height(const View *v, int lines);
im_fixed digit_extra(const View *v);
bool key_available(const View *v, Command c);
bool key_enabled(const View *v, Command c);
bool command_enabled(const View *v, Command c);
Element *element(View *v, int index);
/* One more part of the page. */
Element *node(View *v, const char *name, im_rect rect, Role ink);
void key_background(View *v, im_surface *s, const Style *style, Element *e, im_rect b, im_button_state state);
/* In a contrast theme Notes stands on the highlight while it is on. */
bool notes_marked(const View *v, const Style *style, Command c, im_button_state state);
uint32_t hold_delay(const View *v);
void hold_step(View *v);
void hold_undo(View *v);
uint32_t second_click(const View *v);
bool page_waits(const View *v);
bool lock_shortcut(View *v, const im_event *e);
/* The command of a key that plays. For CELL the chosen square is `target`. */
Command play_key(View *v, const im_event *e);
Command key_release(View *v, Command c);
/* To the next letter, with its kerning. A clock and the counts have digits of one width. */
im_fixed text_step(const im_font *font, const char *p, im_fixed size, bool tabular);
im_fixed text_width(View *v, const char *s, Face face, int size);
/* A size of the design in 16.16 DIPs, larger with Windows' text size. */
im_fixed grown(const View *v, int size);
/* Lay out or, with a surface, draw words that go on to a new line. The box is in device pixels, and so is the
   height that comes back, or -1. */
im_fixed text_lines(const View *v, im_surface *s, const char *text, const TextStyle *style, im_rect b,
                    uint32_t ink);
/* Write a number of at least `width` digits, or minutes and seconds, and return the end. */
char *clock_number(char *s, uint64_t n, int width);
char *clock_time(char *s, uint64_t ms);
extern const char *const level_names[];
/* 35 percent of a colour, for a digit with none left. */
uint32_t faded(uint32_t argb);
uint32_t button_ink(const Style *style, im_button_state state, uint32_t otherwise);
void plain_button(im_surface *s, const Style *style, im_rect b, im_button_state state);

void message_clear(View *v);
void message_say(View *v, const char *text);
void message_check(View *v);
void message_result(View *v);
void message_hint(View *v, HintStatus status);
void message_move(View *v);
bool message_shown(const View *v);
bool message_has(const View *v, Command c);
im_fixed message_layout(View *v, im_fixed top, im_fixed left, im_fixed right);
bool message_draw(View *v, im_surface *s, const Style *style);
void message_button(im_surface *s, const Style *style, const Element *e, im_rect b, im_button_state state);
void key_contact(View *v, const im_event *e, bool down);

/* The bytes of the letter at `p`, and a length or box in device pixels. */
size_t utf8_length(const char *p);
im_fixed scaled(im_fixed x, im_fixed scale);
im_fixed rounded(im_fixed n);
im_fixed text_foot(const im_font *font, im_fixed size, im_fixed top, im_fixed bottom);
im_rect device_box(im_rect r, im_fixed scale);
/* For text: only its height is in whole pixels, so that a letter stands where the design has it. */
im_rect text_box(im_rect r, im_fixed scale);
/* For a symbol: as wide as high at every scale, so that it is not stretched by a pixel. */
im_rect symbol_box(im_rect r, im_fixed scale);
bool element_text(const View *v, im_surface *s, const Element *e, im_fixed size, uint32_t ink);

/* False when the menu cannot be opened, which leaves the page as it was. */
bool menu_open(View *v, Command owner, bool touch, bool keyboard);
void menu_close(View *v);
void menu_leave(View *v, bool keyboard);
void menu_refresh(View *v);
bool menu_shown(const View *v);
void menu_reveal(View *v, size_t row);
void menu_focus(View *v, size_t row);
bool menu_event(View *v, const im_event *e, Command *out);
uint32_t menu_frame(const View *v);
int menu_elements(const View *v, Element *out);
/* Put what is open where it belongs in the window as it is now. */
bool menu_step(View *v);
bool menu_draw(View *v, im_surface *s, const Style *style);
void flyout_draw(im_surface *s, const Style *style, im_rect box);
/* Every event of the window. False leaves it to Windows. The command is for the program. */
bool window_event(View *v, const im_event *e, Command *out);
bool calendar_open(View *v);
void calendar_close(View *v);
void calendar_refresh(View *v);
void calendar_place(View *v);
bool calendar_focus(View *v, uint32_t ordinal_day);
Command calendar_pointer(View *v, const im_event *e, const im_input_event *in);
Command calendar_keys(View *v, const im_input_event *in);
bool calendar_draw(View *v, im_surface *s, const Style *style);
/* Ask, or change what is asked. The answer is QUESTION_YES, which leaves it open, or QUESTION_CLOSED. */
bool question_show(View *v, const Ask *ask);
void question_warn(View *v, const char *warning);
void question_close(View *v);
uint32_t question_frame(const View *v);
bool question_shown(const View *v);
bool question_place(View *v);
bool question_event(View *v, const im_event *e, Command *out);
int question_elements(const View *v, Element *out);
bool question_draw(View *v, im_surface *s, const Style *style);
/* Lay out or, with a surface, draw wrapped text that can begin with `strong` bytes of Bold. The box is in
   device pixels, and so is the height that is returned, or -1. */
im_fixed dialog_text(const View *v, im_surface *s, const char *text, size_t strong, Face face,
                     const TextStyle *style, im_rect b, uint32_t ink);

/* What the program keeps goes to the page, at the start and after each change. */
void settings_apply(View *v, const Save *save);
extern const char *const theme_names[];
/* The cards of the open dialog: place them, name their parts, draw them and give them each event first. */
void settings_open(View *v, const Save *save);
im_fixed settings_place(View *v, im_fixed width);
im_rect settings_button(const View *v);
int settings_elements(const View *v, Element *out);
bool settings_draw(View *v, im_surface *s, const Style *style);
uint32_t settings_frame(const View *v);
int settings_look(const View *v); /* another number when a pointer has changed how they look */
bool settings_event(View *v, const im_input_event *in, Command *out);
void settings_cancel(View *v);
void settings_reveal(View *v);
void settings_choose(View *v, int which); /* it has the focus, and is scrolled to */
/* A pen that touches with its end or with its button held down is not one that writes. */
static inline bool pen_writes(uint32_t valid, uint32_t flags) {
    return !(valid & IM_POINTER_HAS_PEN_FLAGS) || !(flags & (IM_PEN_FLAG_BARREL | IM_PEN_FLAG_ERASER));
}
