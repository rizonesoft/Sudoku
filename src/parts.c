/* What is on the window, part by part, so that a frame draws no more than what changed since the last one. */
#include "window.h"
#include <impossible/base.h>
#include <impossible/text.h>

#define DIP(n) ((n) * IM_ONE)

uint64_t look_more(uint64_t look, const void *bytes, size_t n) {
    const unsigned char *p = bytes;
    while (n--)
        look = (look ^ *p++) * 0x100000001b3u;
    return look;
}
#define MORE_OF(look, what) look = look_more(look, &(what), sizeof(what))

/* The device pixels that a box and `reach` DIPs around it touch. */
static im_irect around(const View *v, im_rect b, int reach) {
    if (b.right <= b.left || b.bottom <= b.top)
        return (im_irect){0};
    int64_t s = v->scale, one = (int64_t)IM_ONE * IM_ONE, more = reach ? reach * s * IM_ONE + one : 0;
#define DOWN(n) (int32_t)((n) >> 32)
#define UP(n) (int32_t)(((n) + one - 1) >> 32)
    return (im_irect){DOWN(b.left * s - more), DOWN(b.top * s - more), UP(b.right * s + more),
                      UP(b.bottom * s + more)};
#undef DOWN
#undef UP
}
static im_irect reach(const View *v, const Element *e) { return around(v, e->box, 5); }
im_rect element_reach(const View *v, const Element *e) {
    im_irect r = reach(v, e);
    return (im_rect){DIP(r.left), DIP(r.top), DIP(r.right), DIP(r.bottom)};
}
static im_irect pixels(im_rect r) { return (im_irect){r.left, r.top, r.right, r.bottom}; }
static void add(Picture *p, im_irect box, uint64_t look) {
    if (box.right <= box.left)
        look = 0; // it is not there, however it would look
    p->parts[p->count++] = (Patch){box, look};
}

/* What nearly all of the window depends on. */
static uint64_t whole(const View *v, int width, int height) {
    const Menus *m = &v->menus;
    int64_t state[] = {width,          height,          v->scale,      v->active,        v->text_scale,
                       v->native_left, v->native_right, v->vacant,     v->entering,      v->game->paused,
                       v->page.offset, v->page.limit,   menu_shown(v), v->calendar.open, v->question.open,
                       v->openings,    v->title};
    uint64_t look = look_more(v->ground, state, sizeof state);
    MORE_OF(look, v->page.room);
    MORE_OF(look, v->grid);
    MORE_OF(look, v->digits);
    if (menu_shown(v))
        MORE_OF(look, m->box);
    if (v->calendar.open)
        MORE_OF(look, v->calendar.box);
    if (v->question.open)
        MORE_OF(look, v->question.dialog.layout.bounds);
    return look ? look : 1;
}
static uint64_t words(uint64_t look, const char *s) {
    return s ? look_more(look, s, im_length(s) + 1) : look;
}
/* A dialog has pointers to its words, and these can be other ones in the same place. */
static uint64_t question_look(const View *v) {
    const Question *q = &v->question;
    uint64_t look = 1;
    MORE_OF(look, *q);
    look = words(words(words(look, q->ask.title), q->ask.text), q->ask.warning);
    if (q->ask.settings)
        MORE_OF(look, v->cards);
    if (question_frame(v)) // something in it moves
        MORE_OF(look, v->now_ms);
    return look;
}
void picture_take(View *v, Picture *out, int width, int height) {
    *out = (Picture){.whole = whole(v, width, height), .width = width, .height = height};
    for (int i = 0; i < 81; i++)
        add(out, pixels(grid_focus(v, i)), grid_look(v, i));
    add(out, pixels(grid_ring(v)), 1);
    uint64_t look = words(1, v->strong); // what it says besides is the name of its text, a part of its own
    MORE_OF(look, v->result);
    add(out, message_shown(v) ? around(v, v->notice, 1) : (im_irect){0}, look);
    im_fixed open = im_tooltip_open_progress(&v->tip, v->now_ms);
    look = v->tip.text ? look_more(1, v->tip.text, v->tip.text_len) : 1;
    MORE_OF(look, open);
    add(out, v->tip.is_open ? around(v, v->tip.placed_rect, 1) : (im_irect){0}, look);
    add(out, menu_shown(v) ? around(v, v->menus.box, 1) : (im_irect){0},
        look_more(1, &v->menus, sizeof v->menus));
    add(out, v->calendar.open ? around(v, v->calendar.box, 1) : (im_irect){0},
        look_more(1, &v->calendar, sizeof v->calendar));
    im_rect dialog = v->question.dialog.layout.bounds;
    dialog.top += title_height(v);
    dialog.bottom += title_height(v);
    add(out, v->question.open ? around(v, dialog, 1) : (im_irect){0}, question_look(v));
    Command last = NONE;
    for (int i = 0; i < v->count + v->key_count; i++) {
        look = element_look(v, i, &last);
        add(out, reach(v, element(v, i)), look);
    }
}
void picture_changes(const Picture *was, const Picture *is, im_dirty_list *out) {
    if (was->whole != is->whole) {
        im_dirty_add(out, (im_irect){0, 0, out->width, out->height});
        return;
    }
    for (int i = 0; i < is->count || i < was->count; i++) {
        Patch a = i < was->count ? was->parts[i] : (Patch){0}, b = i < is->count ? is->parts[i] : (Patch){0};
        if (a.look == b.look && !memcmp(&a.box, &b.box, sizeof a.box))
            continue;
        im_dirty_add(out, a.box);
        im_dirty_add(out, b.box);
    }
}
