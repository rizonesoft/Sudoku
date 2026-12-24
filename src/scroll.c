/* The page between the row and the foot, when it is higher than the window has room for. `offset` is how far
   it is moved up, in whole device pixels, so that nothing changes its shape while it moves. */
#include "window.h"
#include <input.h>

#define DIP(n) ((n) * IM_ONE)
enum { NOTCH = 48, BAR = 12, APART = 8 };

/* A place in the window, from device pixels. */
im_fixed dip(const View *v, int pixels) { return (im_fixed)((int64_t)pixels * IM_ONE * IM_ONE / v->scale); }
bool page_scrolls(const View *v) { return v->page.limit > 0; }
/* Whether something covers the page or hides it. Then it stays where it is. */
static bool held(const View *v) {
    return menu_shown(v) || v->calendar.open || question_shown(v) || v->game->paused;
}
void page_stop(View *v) {
    im_scroll_inertia_stop(&v->page.run);
    v->page.moving = v->page.dragged = false;
}
static void move_to(View *v, int64_t to) {
    Scroll *p = &v->page;
    to = to < 0 ? 0 : to > p->limit ? p->limit : to;
    int64_t pixel = (to * v->scale + (int64_t)IM_ONE * IM_ONE / 2) >> 32;
    to = pixel * IM_ONE * IM_ONE / v->scale;
    p->offset = (im_fixed)(to > p->limit ? p->limit : to);
}
void page_limit(View *v, im_fixed limit) {
    if (page_waits(v) && limit < v->page.offset)
        limit = v->page.offset;
    int64_t pixel = limit > 0 ? ((int64_t)limit * v->scale + (1LL << 32) - 1) >> 32 : 0;
    v->page.limit = (im_fixed)(pixel * IM_ONE * IM_ONE / v->scale); // the end is a whole pixel too
    if (!pixel || held(v)) {
        page_stop(v);
        v->page.touched = false; // what covers it has the rest of the contact
    }
    move_to(v, v->page.offset);
}
/* Just as far as it takes. What is higher than the room shows its beginning. */
bool page_show(View *v, im_rect box) {
    im_rect room = v->page.room;
    im_fixed before = v->page.offset;
    int64_t to = before;
    if (box.bottom + DIP(APART) > room.bottom)
        to += (int64_t)box.bottom + DIP(APART) - room.bottom;
    if (box.top - DIP(APART) - (to - before) < room.top)
        to = (int64_t)before + box.top - DIP(APART) - room.top;
    page_stop(v);
    move_to(v, to);
    return v->page.offset != before;
}
static unsigned said_now(const View *v) { return message_shown(v) ? v->times_said + 1 : 0; }
static Command focus_now(const View *v) { return v->keyboard ? v->focus : NONE; }
/* Where the focus is, or the chosen square without one; nothing for what always stands in the window. */
static im_rect watched(View *v) {
    Command focus = focus_now(v);
    im_rect box = {0};
    for (int i = 0; focus && i < v->count + v->key_count; i++) {
        const Element *e = element(v, i);
        if (e->button == focus && !e->pinned)
            box = e->box;
    }
    return focus ? box : grid_cell(v->grid, v->game->board.selected);
}
void page_seen(View *v) {
    im_rect box = watched(v), room = v->page.room;
    v->page.seen = !box.bottom || (box.top >= room.top && box.bottom <= room.bottom);
    v->page.was = room;
    v->page.stood = box.top + v->page.offset;
}
static void seen(View *v) {
    Scroll *p = &v->page;
    p->known = true;
    p->played = false;
    p->paused = v->game->paused;
    p->said = said_now(v);
    p->focus = focus_now(v);
    p->square = v->game->board.selected;
}
/* The player moves the page. What still waited to be shown does not take it back from there. */
static void turn_to(View *v, int64_t to) {
    move_to(v, to);
    seen(v);
}
/* What has changed since the last time and wants to be seen: a message, the focus, the square. In another
   room, and elsewhere on the page, what was seen of the last two stays so, the square not against the player
   who is moving the page. A pause has one button, and that is always seen. Between two clicks on a digit its
   key stays where it is. */
bool page_follow(View *v) {
    Scroll *p = &v->page;
    Command focus = focus_now(v);
    int square = v->game->board.selected;
    unsigned said = said_now(v);
    bool paused = v->game->paused, gone = (p->said && !said) || (p->paused && !paused);
    bool now = p->known && page_scrolls(v);
    im_rect box = {0};
    if (!paused && page_waits(v))
        return false;
    if (paused) {
        for (int i = 0; i < v->count; i++)
            if (v->nodes[i].button == RESUME)
                box = v->nodes[i].box;
    } else if (said && said != p->said)
        box = v->notice;
    else if (focus && (focus != p->focus || gone))
        box = watched(v);
    else if (square != p->square || gone || p->played)
        box = grid_cell(v->grid, square);
    else if (p->seen && focus == p->focus && (focus || !(p->moving || p->dragged || p->run.active))) {
        box = watched(v);
        if (p->was.top == p->room.top && p->was.bottom == p->room.bottom &&
            box.top + p->offset == p->stood) // nothing has moved it
            box = (im_rect){0};
    }
    seen(v);
    return now && box.bottom && page_show(v, box);
}

im_rect page_bar(const View *v) {
    im_rect room = v->page.room;
    int64_t high = room.bottom - room.top, thumb = high * high / (high + v->page.limit);
    thumb = thumb < DIP(24) ? DIP(24) : thumb;
    im_fixed at = room.top + (im_fixed)((high - thumb) * v->page.offset / v->page.limit);
    return (im_rect){room.right - DIP(6), at, room.right - DIP(3), at + (im_fixed)thumb};
}
static void move_bar(View *v, im_fixed y) {
    im_rect room = v->page.room, bar = page_bar(v);
    int64_t way = room.bottom - room.top - (bar.bottom - bar.top);
    if (way > 0)
        turn_to(v, (int64_t)(y - v->page.grip - room.top) * v->page.limit / way);
}
/* It goes on after the finger until it stands still. */
void page_step(View *v) {
    Scroll *p = &v->page;
    im_fixed at = p->offset;
    if (!p->run.active)
        return;
    if (held(v) || v->reduced || !page_scrolls(v)) {
        page_stop(v);
        return;
    }
    im_scroll_inertia_step(&p->run, v->now_ms, &at);
    move_to(v, at);
    if (at <= 0 || at >= p->limit) // the page has no more to show, and does not bounce
        im_scroll_inertia_stop(&p->run);
}
/* True when the event has moved the page or belongs to a contact that does, and nothing else may have it. */
bool page_event(View *v, const im_event *e) {
    Scroll *p = &v->page;
    im_pointer_kind device = e->pointer_kind;
    if (device == IM_POINTER_KIND_MOUSE && e->kind >= IM_TOUCH_DOWN && e->kind <= IM_TOUCH_CANCEL)
        device = IM_POINTER_KIND_TOUCH;
    bool down = e->kind == IM_POINTER_DOWN || e->kind == IM_TOUCH_DOWN;
    bool move = e->kind == IM_POINTER_MOVE || e->kind == IM_TOUCH_MOVE;
    bool up = e->kind == IM_POINTER_UP || e->kind == IM_TOUCH_UP;
    bool lost = e->kind == IM_POINTER_CANCEL || e->kind == IM_TOUCH_CANCEL;
    bool ends = e->kind == IM_WINDOW_FOCUS_LOST || (e->kind == IM_WINDOW_ACTIVE_CHANGED && !e->active) ||
                e->kind == IM_DPI_CHANGED || e->kind == IM_WINDOW_MINIMIZED_CHANGED ||
                e->kind == IM_SESSION_LOCK_CHANGED;
    if (e->kind == IM_KEY_DOWN) // where the key leads to is where the page stays
        im_scroll_inertia_stop(&p->run);
    if ((up || lost) && e->pointer_id == p->contact)
        p->touched = false;
    bool mine = (p->moving || p->dragged) && e->pointer_id == p->contact;
    if (ends) { // the finger may still be down, and what it does from now on is nothing
        im_scroll_inertia_stop(&p->run);
        im_gesture_init(&p->touch, 0);
        p->dragged = p->touched = false;
        return false;
    }
    if (mine && (up || lost)) {
        im_gesture_event out = {0};
        if (p->moving && up && !held(v)) {
            im_input_event in = {.kind = IM_INPUT_POINTER_UP,
                                 .device = device == IM_POINTER_KIND_PEN ? IM_DEVICE_PEN : IM_DEVICE_TOUCH,
                                 .pointer_id = e->pointer_id,
                                 .timestamp_ms = e->timestamp_ms ? e->timestamp_ms : v->now_ms,
                                 .dev_x = DIP(e->x),
                                 .dev_y = DIP(e->y)};
            im_gesture_process(&p->touch, &in, v->scale, &out);
        }
        page_stop(v);
        im_gesture_init(&p->touch, 0);
        if (out.kind == IM_GESTURE_DRAG_END && out.velocity_y && !v->reduced && page_scrolls(v))
            im_scroll_inertia_start(&p->run, p->offset, -out.velocity_y, 0, p->limit, v->now_ms);
        return true;
    }
    if (!page_scrolls(v) || held(v))
        return mine && move;
    im_rect room = v->page.room;
    im_fixed x = dip(v, e->x), y = dip(v, e->y);
    bool inside = y >= room.top && y < room.bottom;
    if (e->kind == IM_POINTER_WHEEL) {
        if (!e->dy || (e->mods & IM_MOD_CTRL))
            return false;
        im_fixed before = p->offset;
        p->rest -= (int64_t)e->dy * DIP(NOTCH); // a touch pad sends parts of a notch, and none is lost
        im_scroll_inertia_stop(&p->run);
        turn_to(v, before + p->rest / 120);
        p->rest = p->offset == 0 || p->offset == p->limit ? 0 : p->rest - (p->offset - before) * 120;
        if (p->offset != before)
            cancel_press(v);
        return true;
    }
    if (e->kind == IM_KEY_DOWN && !(e->mods & (IM_MOD_CTRL | IM_MOD_ALT | IM_MOD_SHIFT)) && e->key >= 0x21 &&
        e->key <= 0x24 && !(e->physical_shift && e->keypad_digit)) { // Shift and a digit locks it
        int64_t page = room.bottom - room.top - DIP(NOTCH);
        page_stop(v);
        turn_to(v, e->key == 0x21   ? p->offset - page
                   : e->key == 0x22 ? p->offset + page
                   : e->key == 0x23 ? p->limit
                                    : 0);
        cancel_press(v);
        return true;
    }
    if (device == IM_POINTER_KIND_MOUSE) {
        if (down && e->mouse_button == IM_MOUSE_BUTTON_PRIMARY && inside && !v->pressed &&
            x >= room.right - DIP(BAR)) {
            im_rect bar = page_bar(v);
            page_stop(v);
            p->dragged = true;
            p->contact = e->pointer_id;
            p->grip = y >= bar.top && y < bar.bottom ? y - bar.top : (bar.bottom - bar.top) / 2;
        }
        if (!p->dragged || e->pointer_id != p->contact || !(down || move))
            return false;
        track_square(v, e, device);
        move_bar(v, y);
        cancel_press(v);
        return true;
    }
    if (!down && !move)
        return false;
    if (p->touched && e->pointer_id != p->contact)
        return true; // a second finger does nothing meanwhile
    if (down) {
        page_stop(v);
        im_gesture_init(&p->touch, 0);
        p->touched = inside;
        p->rest = 0;
        p->contact = e->pointer_id;
        if (!inside)
            return false;
    }
    if (!p->touched)
        return mine;
    im_input_event in = {.kind = down ? IM_INPUT_POINTER_DOWN : IM_INPUT_POINTER_MOVE,
                         .device = device == IM_POINTER_KIND_PEN ? IM_DEVICE_PEN : IM_DEVICE_TOUCH,
                         .pointer_id = e->pointer_id,
                         .timestamp_ms = e->timestamp_ms ? e->timestamp_ms : v->now_ms,
                         .dev_x = DIP(e->x),
                         .dev_y = DIP(e->y)};
    im_gesture_event out = {0};
    im_gesture_process(&p->touch, &in, v->scale, &out);
    if (out.kind == IM_GESTURE_DRAG_START) {
        p->moving = true;
        hold_undo(v);
    }
    if (p->moving && (out.kind == IM_GESTURE_DRAG_START || out.kind == IM_GESTURE_DRAG_DELTA)) {
        im_fixed before = p->offset;
        p->rest -= out.dy;
        turn_to(v, before + p->rest);
        p->rest = p->offset == 0 || p->offset == p->limit ? 0 : p->rest - (p->offset - before);
        cancel_press(v);
        hover_end(v);
    }
    return p->moving;
}
