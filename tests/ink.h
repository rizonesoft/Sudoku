#pragma once
#include "states.h"

/* One line of text as the design places it, in DIPs of the window at 100 percent. */
typedef struct {
    char text[136];
    size_t first, last; /* the letters in `strong` */
    Face face, strong;
    im_fixed size, x, top, bottom;
    bool tabular, plain; /* digits of one width, and no kerning on a key */
    Role ink;
    bool idle; /* cannot be used now */
} Line;
enum { LINES = 900 };
/* The lines that are not under a menu or a dialog, and wholly in view. Returns how many. */
int lines(Line *out);
/* The digits and the notes of the grid, each as a line of one letter. */
int grid_lines(Line *out);
/* What the frame has where the line belongs. `off` is how far the two are apart at most, of 255, when the
   line is drawn once more, alone and at this size. */
typedef struct {
    uint32_t back, ink; /* the colours in the frame */
    int off, down;      /* whole pixels that the letters stand lower than their middle says */
} Ink;
bool ink(const im_surface *frame, const Line *line, Ink *out);
/* The parts that are not under a menu or a dialog, to be asked for one after the other. */
int parts(Element *out);
enum { PARTS = 256 };
