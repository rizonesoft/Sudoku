#pragma once
#include "hint.h"
#include "grid.h"
#include <button.h>
#include <controls/title_bar.h>
#include <controls/tooltip.h>
#include <icon.h>
#include <gesture.h>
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
    PICK_STATISTICS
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
    bool wrapped; /* text that message_draw writes */
} Element;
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
    bool notes, entering, hide_timer, result;
    int level;                            /* below 0 for a puzzle of one's own */
    uint64_t best_ms;                     /* of that level, NO_BEST before the first */
    char said[HINT_TEXT + 1], strong[40]; /* the message, and its strong part */
    char place[32], left[24], clock[24];
    im_rect grid, tools, digits, notice;
    Element nodes[19], keys[39];
    int key_count;
    char digits_text[9][2], remaining[9][7];
    bool hide_counts, double_click, held, covered;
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
    im_tooltip_service tips;
    im_tooltip tip;
    Command tip_owner;
} View;
enum { ICON_SIZE = 64, TITLE_HEIGHT = 32 };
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
void cancel_press(View *v);
bool render(View *v, im_surface *dest, const Style *style, bool active, bool mica);
void key_layout(View *v);
bool key_available(const View *v, Command c);
bool key_enabled(const View *v, Command c);
Element *element(View *v, int index);
/* One more part of the page. */
Element *node(View *v, const char *name, im_rect rect, Role ink);
void key_background(View *v, im_surface *s, const Style *style, Element *e, im_rect b);
uint32_t hold_delay(const View *v);
void hold_step(View *v);
bool lock_shortcut(View *v, const im_event *e);
/* The command of a key that plays. For CELL the chosen square is `target`. */
Command play_key(View *v, const im_event *e);
Command key_release(View *v, Command c);
/* To the next letter, with its kerning. A clock and the counts have digits of one width. */
im_fixed text_step(const im_font *font, const char *p, im_fixed size, bool tabular);
im_fixed text_width(View *v, const char *s, Face face, int size);
/* Write a number of at least `width` digits, or minutes and seconds, and return the end. */
char *clock_number(char *s, uint64_t n, int width);
char *clock_time(char *s, uint64_t ms);
extern const char *const level_names[];
/* 35 percent of a colour, for a digit with none left. */
uint32_t faded(uint32_t argb);
void plain_button(im_surface *s, const Style *style, im_rect b, im_button_state state);

void message_clear(View *v);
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
im_fixed text_foot(const im_font *font, im_fixed size, im_fixed top, im_fixed bottom);
