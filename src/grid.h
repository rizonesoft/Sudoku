#pragma once
#include "style.h"
#include <glyphs.h>

typedef struct {
    Role fill, ink;
    uint16_t notes, bold;
    uint8_t digit, tint;
    bool fixed, clash, hint, hover;
} Square;

typedef struct {
    im_allocator allocator;
    im_surface image;
    im_glyph_cache glyphs;
    Square cells[81];
    uint32_t colours[ROLE_COUNT];
    im_fixed scale;
    im_rect edges[9]; /* of the squares of the diagonal in the image */
    bool contrast;
    int repainted;
} Grid;

struct View;
im_rect grid_cell(im_rect bounds, int index);
im_rect grid_note(im_rect cell, int digit, Square c);
int grid_hit(const struct View *view, int x, int y);
int grid_clash(const struct View *view, int index);
im_rect grid_focus(const struct View *view, int index);
bool grid_draw(struct View *view, im_surface *dest, const Style *style, im_allocator alloc);
void grid_release(Grid *grid);
