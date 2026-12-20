#pragma once
#include "game.h"
#include "grid.h"
#include <controls/tooltip.h>
#include <icon.h>
#include <impossible/window.h>

typedef enum { NONE, DIFFICULTY, PAUSE, NEW_GAME, MORE } Command;
typedef struct {
    const char *name;
    im_rect box;
    Command button;
    im_icon_id icon;
    int size, radius;
    Face face;
    Role ink, fill;
} Element;
typedef struct View {
    Game *game;
    Grid board;
    im_allocator allocator;
    bool peers, same, clashes, grid_keyboard, focus_lost;
    int hovered_cell, hint_cell;
    Typeface fonts;
    int title, lock, height;
    bool notes, message, entering, hide_timer;
    char place[32], left[24], clock[24];
    im_rect grid, tools, digits, notice;
    Element nodes[14];
    int count;
    Command focus, hover, pressed;
    bool keyboard, active;
    uint32_t hover_contact;
    im_pointer_kind hover_device;
    uint32_t contact;
    im_pointer_kind device;
    int key;
    im_fixed scale;
    int offset;
    uint32_t now_ms;
    im_tooltip_service tips;
    im_tooltip tip;
    Command tip_owner;
} View;
bool view_init(View *v, Game *game);
void layout(View *v);
Command handle(View *v, const im_event *event);
uint32_t next_frame(const View *v);
void cancel_press(View *v);
bool render(View *v, im_surface *dest, const Style *style, bool active, bool mica);
