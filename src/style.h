#pragma once
#include <font.h>
#include <dirty.h>
#include <gradient.h>

typedef enum { FOLLOW_WINDOWS, USE_LIGHT, USE_DARK } Preference;
typedef enum {
    DIALOG_TOP,
    FLYOUT,
    FRAME,
    CYAN,
    ORANGE,
    KEY,
    KEY2,
    HOT,
    LINE,
    SQUARE,
    GRID_LINE,
    BLOCK,
    PEER,
    MATCH,
    PICK,
    WARN,
    PRIMARY,
    SECONDARY,
    TERTIARY,
    DISABLED,
    SUBTLE_SECONDARY,
    SUBTLE_TERTIARY,
    CONTROL,
    CONTROL_SECONDARY,
    CONTROL_TERTIARY,
    STROKE,
    STROKE_SECONDARY,
    STRONG_STROKE,
    ALT_FILL,
    BASE,
    CARD,
    CARD_STROKE,
    DIVIDER,
    FLYOUT_STROKE,
    SURFACE_STROKE,
    SMOKE,
    ACTION_TOP,
    ACTION_BOTTOM,
    ACTION_TEXT,
    ACTION_LIGHT,
    ACTION_SHADE,
    SELECTED_TEXT,
    SWITCH_KNOB, /* on a switch that is on, and on today in the calendar */
    CLASH_FILL,
    CLASH_TEXT,
    TINT_ORANGE,
    TINT_GREEN,
    TINT_VIOLET,
    GRID_BASE,
    KEY_EDGE,
    KEY_SHADOW,
    ROLE_COUNT
} Role;

typedef struct {
    im_palette palette;
    uint32_t colour[ROLE_COUNT];
    im_gradient_stop background[3];
    bool transparency;
} Style;

void appearance(Style *style, const im_appearance *system, Preference preference);
/* A piece of a window of `width` x `height` pixels: the pixels from `box.left`, `box.top` on, a line of them
   `stride` long. */
typedef struct {
    uint32_t *pixels;
    int stride, width, height;
    im_irect box;
} Piece;
/* `n` pixels of its line `y` from `x` on, cut off at its edges. `n` is what is left, or 0 outside. */
uint32_t *piece_line(const Piece *piece, int x, int y, int *n);
/* The background of the window there, premultiplied ARGB for the SDK's backdrop buffer. */
void surface_draw(const Piece *piece, const Style *style, bool active, bool mica);
typedef enum { LIGHT_FACE, REGULAR, SEMIBOLD, BOLD, FACE_COUNT } Face;
typedef struct {
    im_font face[FACE_COUNT];
} Typeface;
typedef struct {
    Face face;
    int size, line_height;
} TextStyle;
extern const TextStyle body, small, heading, dialog_heading;
bool typeface_init(Typeface *fonts);
im_fixed advance(const im_font *font, uint32_t codepoint, im_fixed size, bool tabular);

extern const uint32_t menu_shadow, dialog_shadow;
uint32_t opaque(uint32_t argb);
uint32_t quieter(uint32_t argb); /* four fifths as strong */

/* The CSS shadow of a rounded box in device pixels: moved down by `drop` and blurred to `sigma`. */
void shadow_draw(im_surface *s, im_rect box, im_fixed radius, im_fixed drop, im_fixed sigma, uint32_t argb);

/* Draw pieces of the window, each in a premultiplied layer of its own, first by `under` and then with the
   SDK's controls by `draw`. `dest` gets all of them, or keeps its pixels when one fails. */
typedef bool Under(const Piece *piece, const Style *style, void *context);
typedef bool Draw(im_surface *dest, const Style *style, void *context);
bool surface_pieces(im_surface *dest, const Style *style, im_allocator alloc, const im_dirty_list *pieces,
                    Under *under, Draw *draw, void *context);
/* Whether a box in device pixels has a pixel that is drawn now. */
bool surface_shows(const im_surface *dest, im_rect box);
