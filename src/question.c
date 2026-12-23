/* A question over the page, with one answer and Cancel. It is asked before something is lost, so the focus
   begins on Cancel. The SDK's content dialog owns the keys, the presses and the focus. The rectangles and the
   drawing are those of the design. */
#include "window.h"
#include <layer.h>
#include <paragraph.h>
#include <impossible/text.h>
#include <impossible/win_host.h>

#define DIP(x) ((x) * IM_ONE)
enum { WIDE = 360, PAD = 24, EDGE = 12, BAR = 3 };

bool question_shown(const View *v) { return v->question.open; }

static im_dialog_response answer(im_content_dialog *d, im_dialog_event event, im_dialog_result result,
                                 uint64_t token, void *ctx) {
    (void)d;
    (void)token;
    Question *q = ctx;
    if (event == IM_DIALOG_CLICK && result == IM_DIALOG_RESULT_PRIMARY) {
        q->answered = true; // the program closes the question once it has done what was asked
        return IM_DIALOG_CANCEL;
    }
    if (event == IM_DIALOG_CLOSED)
        q->open = false;
    return IM_DIALOG_ALLOW;
}

im_fixed text_lines(const View *v, im_surface *s, const char *text, const TextStyle *style, im_rect b,
                    uint32_t ink) {
    size_t n = im_length(text);
    im_para_run run = {.byte_end = (uint32_t)n,
                       .font = &v->fonts.face[style->face],
                       .font_size = scaled(grown(v, style->size), v->scale),
                       .color = ink,
                       .kerning = true};
    im_para_style para = {.max_width = b.right - b.left,
                          .line_height = scaled(grown(v, style->line_height), v->scale),
                          .trim = IM_PARA_TRIM_NONE,
                          .wrap = IM_PARA_WRAP};
    im_paragraph p;
    if (!im_paragraph_build(&p, v->allocator, text, n, &run, 1, &para))
        return -1;
    im_fixed height = p.height;
    // A paragraph counts its lines from the letters' height. Here they stand as all other text does.
    im_fixed foot = text_foot(run.font, run.font_size, b.top, b.top + para.line_height);
    if (s && !im_paragraph_draw(s, v->allocator, &p, b.left, foot - p.lines[0].baseline))
        height = -1;
    im_paragraph_destroy(&p);
    return height;
}
static bool place(View *v) {
    Question *q = &v->question;
    im_dialog_layout *l = &q->dialog.layout;
    im_fixed width = DIP(WIDE), room = v->client_width - DIP(24), high = v->client_height - DIP(TITLE_HEIGHT);
    if (width > room)
        width = room;
    im_rect line = {0, 0, scaled(width - DIP(2 * PAD), v->scale), 0};
    im_fixed heights[3] = {0};
    const char *texts[] = {q->title, q->text, q->warning};
    for (int i = 0; i < 3; i++) {
        im_fixed h = !texts[i] ? 0 : text_lines(v, NULL, texts[i], i ? &body : &dialog_heading, line, 0);
        if (h < 0)
            return false;
        heights[i] = (im_fixed)((int64_t)h * IM_ONE / v->scale);
    }
    im_fixed button = grown(v, body.line_height) + DIP(12);
    im_fixed top = DIP(PAD + 12 + PAD) + heights[0] + (q->moving ? DIP(BAR + 10) : 0);
    for (int i = 1; i < 3; i++)
        top += texts[i] ? heights[i] + DIP(10) : 0;
    im_fixed below = DIP(1 + 2 * PAD) + button, over = top + below - (high - DIP(2 * EDGE));
    over = over < 0 ? 0 : over; // what does not fit is scrolled, over the buttons that stay
    top -= over;
    im_fixed height = top + below;
    im_dialog_measure measure = {.palette = v->palette,
                                 .scale = v->scale,
                                 .width = v->client_width,
                                 .height = high,
                                 .desired_width = width,
                                 .button_height = DIP(32)};
    if (!q->arranged || q->dialog.measured.scale != v->scale) {
        if (!im_content_dialog_arrange(&q->dialog, &measure))
            return false;
        q->arranged = true;
    }
    im_fixed x = (v->client_width - width) / 2, y = (high - height) / 2;
    if (y < 0)
        y = 0;
    l->bounds = (im_rect){x, y, x + width, y + height};
    im_fixed at = y + DIP(PAD);
    for (int i = 0; i < 3; i++) {
        q->texts[i] = (im_rect){x + DIP(PAD), at, x + width - DIP(PAD), at + heights[i]};
        at += !i ? heights[i] + DIP(12) : texts[i] ? heights[i] + DIP(10) : 0;
    }
    l->title = q->texts[0];
    l->content =
        (im_rect){x, y, x + width, y + top}; // the SDK scrolls where the wheel and a finger are in it
    l->limit = over;
    if (q->dialog.offset > over)
        q->dialog.offset = over;
    l->commands = (im_rect){x, y + top, x + width, y + height};
    im_fixed half = (width - DIP(2 * PAD + 8)) / 2, by = y + top + DIP(1 + PAD);
    l->buttons[IM_DIALOG_PRIMARY] = (im_rect){x + DIP(PAD), by, x + DIP(PAD) + half, by + button};
    l->buttons[IM_DIALOG_CLOSE] =
        (im_rect){x + width - DIP(PAD) - half, by, x + width - DIP(PAD), by + button};
    return true;
}

bool question_show(View *v, const Ask *ask) {
    Question *q = &v->question;
    question_close(v); // a press or a key that began on the last face ends with it
    cancel_press(v);
    v->hover = NONE;
    v->hovered_cell = -1;
    q->title = ask->title;
    q->text = ask->text;
    q->warning = ask->warning;
    q->yes = ask->yes;
    q->moving = ask->moving;
    q->answered = q->arranged = q->touched = false;
    q->since = v->now_ms;
    q->keyboard = v->keyboard;
    im_content_dialog_init(&q->dialog);
    im_dialog_options options = {.title = q->title,
                                 .content = q->text ? q->text : q->warning,
                                 .accessible_name = q->title,
                                 .buttons = {{.label = q->yes}, {0}, {.label = "Cancel"}},
                                 .reduced_motion = true,
                                 // Nothing is lost by a key that was meant for something else. What was
                                 // agreed to and failed may be tried again at once.
                                 .default_button = q->yes && q->warning ? IM_DIALOG_DEFAULT_PRIMARY
                                                                        : IM_DIALOG_DEFAULT_CLOSE,
                                 .notify = answer,
                                 .ctx = q};
    if (im_content_dialog_show(&q->dialog, &q->window, &options) != IM_DIALOG_OK)
        return false;
    q->open = true;
    return true;
}
void question_warn(View *v, const char *warning) {
    v->question.warning = warning;
    v->question.dialog.offset = INT32_MAX; // its line is the last: the next drawing scrolls down to it
}
/* The bar has to move, and with reduced motion the program still looks for what is made. */
uint32_t question_frame(const View *v) {
    return !v->question.open || !v->question.moving ? 0 : v->reduced ? 100 : 16;
}
/* The focus was never taken from where it was. Its ring is there for the keyboard only. */
static void closed(View *v) {
    v->keyboard = v->question.keyboard;
    v->grid_keyboard = v->keyboard && !v->focus;
}
void question_close(View *v) {
    if (!v->question.open)
        return;
    im_content_dialog_hide(&v->question.dialog);
    closed(v);
}
/* End, Home, Up and Down. The SDK has the wheel, the finger and the Page keys. */
static void scroll(Question *q, int key) {
    im_fixed to = q->dialog.offset + (key == 0x26 ? -DIP(40) : key == 0x28 ? DIP(40) : 0);
    im_fixed limit = q->dialog.layout.limit;
    to = key == 0x23 ? limit : key == 0x24 || to < 0 ? 0 : to;
    q->dialog.offset = to > limit ? limit : to;
}
/* An open question takes every key and press. */
bool question_event(View *v, const im_event *e, Command *out) {
    Question *q = &v->question;
    *out = NONE;
    if (!q->open)
        return false;
    im_input_event in;
    if (!im_win_event_to_menu_input(e, &in))
        return e->kind == IM_POINTER_DOWN || e->kind == IM_POINTER_UP;
    bool key = in.kind == IM_INPUT_KEY_DOWN || in.kind == IM_INPUT_KEY_UP || in.kind == IM_INPUT_TEXT;
    if (key && (e->mods & IM_MOD_ALT))
        return false;
    if (in.kind == IM_INPUT_KEY_DOWN)
        q->keyboard = true;
    if (in.kind == IM_INPUT_POINTER_DOWN) {
        if (e->is_double_click && !q->touched) // the first click was for what opened the question
            return true;
        q->touched = true;
        q->keyboard = false;
    }
    in.dev_y -= scaled(DIP(TITLE_HEIGHT), v->scale);
    if (in.kind == IM_INPUT_KEY_DOWN && in.key >= 0x23 && in.key <= 0x28)
        scroll(q, in.key);
    // A key that is held since before the question, or since a start that failed, answers nothing.
    if (!(in.kind == IM_INPUT_KEY_DOWN && (in.key == 13 || in.key == 32) && e->key_repeat))
        im_content_dialog_input(&q->dialog, &in, false);
    if (q->answered) {
        q->answered = false;
        *out = QUESTION_YES;
    }
    if (!q->open) {
        *out = QUESTION_CLOSED;
        closed(v);
    }
    return key || in.kind <= IM_INPUT_POINTER_WHEEL || in.kind == IM_INPUT_POINTER_LEAVE ||
           in.kind == IM_INPUT_SECONDARY_DOWN || in.kind == IM_INPUT_SECONDARY_UP;
}

/* The parts of the question as the design names them. */
int question_elements(const View *v, Element *out) {
    const Question *q = &v->question;
    if (!q->open)
        return 0;
    const im_dialog_layout *l = &q->dialog.layout;
    im_fixed down = DIP(TITLE_HEIGHT);
#define AT(r)                                                                                                \
    {                                                                                                        \
        (r).left, (r).top + down, (r).right, (r).bottom + down                                               \
    }
    int n = 0;
    im_rect texts[3];
    for (int i = 0; i < 3; i++) {
        texts[i] = q->texts[i];
        texts[i].top -= q->dialog.offset;
        texts[i].bottom -= q->dialog.offset;
    }
    out[n++] = (Element){
        .name = "smoke", .ink = PRIMARY, .box = {0, down, v->client_width, v->client_height}, .fill = SMOKE};
    out[n++] = (Element){.name = "dlg", .ink = PRIMARY, .box = AT(l->bounds), .radius = 8, .fill = BASE};
    im_rect top = AT(l->bounds);
    top.bottom = l->commands.top + down;
    out[n++] = (Element){.name = "top", .ink = PRIMARY, .box = top, .fill = DIALOG_TOP};
    out[n++] = (Element){.name = q->title,
                         .ink = PRIMARY,
                         .box = AT(texts[0]),
                         .size = dialog_heading.size,
                         .face = dialog_heading.face,
                         .fill = ROLE_COUNT};
    if (q->text)
        out[n++] = (Element){.name = q->text,
                             .ink = PRIMARY,
                             .box = AT(texts[1]),
                             .size = body.size,
                             .fill = ROLE_COUNT,
                             .face = REGULAR};
    if (q->warning)
        out[n++] = (Element){.name = q->warning,
                             .ink = WARN,
                             .box = AT(texts[2]),
                             .size = body.size,
                             .fill = ROLE_COUNT,
                             .face = REGULAR};
    if (q->moving) {
        im_rect bar = AT(texts[2]); // under all that is said
        bar.top = q->warning ? bar.bottom + DIP(10) : bar.top;
        bar.bottom = bar.top + DIP(BAR);
        out[n++] = (Element){.name = "bar", .ink = SECONDARY, .box = bar, .radius = 2, .fill = LINE};
        // A third of the bar goes by in a second and a half.
        im_fixed wide = bar.right - bar.left, third = wide / 3;
        // It is in sight from the first frame on, and has gone once round when it is where it began.
        im_fixed way = wide + third, gone = (im_fixed)((int64_t)way * ((v->now_ms - q->since) % 1500) / 1500);
        im_fixed at = v->reduced || !way ? 0 : (third + gone) % way - third; // it may have no size yet
        bar.right = bar.left + at + third < bar.right ? bar.left + at + third : bar.right;
        bar.left += at > 0 ? at : 0;
        out[n++] = (Element){.name = "i", .ink = SECONDARY, .box = bar, .radius = 2, .fill = CYAN};
    }
    if (q->yes)
        out[n++] = (Element){.name = q->yes,
                             .box = AT(l->buttons[IM_DIALOG_PRIMARY]),
                             .size = 14,
                             .radius = 4,
                             .face = SEMIBOLD,
                             .ink = ACTION_TEXT,
                             .fill = ACTION_TOP,
                             .button = SAY_NEXT};
    out[n++] = (Element){.name = "Cancel",
                         .ink = PRIMARY,
                         .box = AT(l->buttons[IM_DIALOG_CLOSE]),
                         .size = 14,
                         .radius = 4,
                         .face = REGULAR,
                         .fill = CONTROL,
                         .button = SAY_CLOSE};
#undef AT
    return n;
}
bool question_draw(View *v, im_surface *s, const Style *style) {
    Question *q = &v->question;
    if (!q->open)
        return true;
    if (!place(v))
        return false;
    Element parts[QUESTION_NODES];
    int n = question_elements(v, parts);
    im_rect box = device_box(parts[1].box, s->scale);
    im_fixed r = 8 * s->scale, edge = rounded(s->scale) < IM_ONE ? IM_ONE : rounded(s->scale);
    im_radii all = {r, r, r, r}, upper = {r, r, 0, 0}, outer = {r + edge, r + edge, r + edge, r + edge};
    im_fill_argb(s, device_box(parts[0].box, s->scale), (im_radii){0}, style->colour[SMOKE]);
    if (style->palette.theme != IM_CONTRAST)
        shadow_draw(s, box, r, 32 * s->scale, 32 * s->scale, dialog_shadow);
    im_fill_argb(s, (im_rect){box.left - edge, box.top - edge, box.right + edge, box.bottom + edge}, outer,
                 style->colour[SURFACE_STROKE]);
    im_fill_argb(s, box, all, style->colour[BASE]);
    im_fill_argb(s, device_box(parts[2].box, s->scale), upper, style->colour[DIALOG_TOP]);
    im_rect line = device_box(parts[2].box, s->scale);
    line.top = line.bottom;
    line.bottom += edge;
    im_fill_argb(s, line, (im_radii){0}, style->colour[CARD_STROKE]);
    if (!im_layer_push_clip_rect(s->layers, device_box(parts[2].box, s->scale)))
        return false;
    int words = 3;
    bool drawn = true;
    for (; !parts[words].button && drawn; words++) {
        const Element *e = &parts[words];
        if (!e->size) { // the bar that moves
            im_fixed round = e->radius * s->scale;
            if (e->box.right > e->box.left)
                im_fill_argb(s, device_box(e->box, s->scale), (im_radii){round, round, round, round},
                             style->colour[e->fill]);
            continue;
        }
        drawn = text_lines(v, s, e->name, words == 3 ? &dialog_heading : &body, device_box(e->box, s->scale),
                           style->colour[e->ink]) >= 0;
    }
    im_layer_pop_clip(s->layers);
    if (!drawn)
        return false;
    const im_dialog_layout *l = &q->dialog.layout;
    if (l->limit) { // how far the words are scrolled
        im_fixed high = l->content.bottom - l->content.top - DIP(16);
        im_fixed thumb = (im_fixed)((int64_t)high * high / (high + l->limit));
        im_fixed at =
            parts[2].box.top + DIP(8) + (im_fixed)((int64_t)(high - thumb) * q->dialog.offset / l->limit);
        im_rect bar = device_box(
            (im_rect){l->content.right - DIP(9), at, l->content.right - DIP(6), at + thumb}, s->scale);
        im_fixed round = 3 * s->scale / 2;
        im_fill_argb(s, bar, (im_radii){round, round, round, round}, style->colour[SECONDARY]);
    }
    for (int i = words; i < n; i++) {
        const Element *e = &parts[i];
        im_rect b = device_box(e->box, s->scale);
        im_dialog_button which = e->button == SAY_NEXT ? IM_DIALOG_PRIMARY : IM_DIALOG_CLOSE;
        const im_content_dialog *d = &q->dialog;
        bool held = (d->captured && d->pressed == which && d->hover == which) ||
                    (d->space_pressed && d->focus == which);
        message_button(s, style, e, b, held ? IM_PRESSED : d->hover == which ? IM_HOVER : IM_REST);
        im_fixed w = 0;
        for (const char *p = e->name; *p; p += utf8_length(p))
            w += text_step(&v->fonts.face[e->face], p, grown(v, e->size), false);
        Element word = *e;
        word.box.left = (e->box.left + e->box.right - w) / 2;
        // Its line has the height of a line of text and is in the middle of the button.
        word.box.top = (e->box.top + e->box.bottom - grown(v, body.line_height)) / 2;
        word.box.bottom = word.box.top + grown(v, body.line_height);
        if (!element_text(v, s, &word, grown(v, e->size), style->colour[e->ink]))
            return false;
        if (q->keyboard && v->active && d->focus == which) {
            im_node focus = {.kind = IM_ELEM_BUTTON,
                             .absolute_rect = e->box,
                             .use_system_focus_visuals = true,
                             .focus_state = IM_FOCUS_KEYBOARD,
                             .focus_visual_margin = {-DIP(3), -DIP(3), -DIP(3), -DIP(3)},
                             .focus_visual_primary_thickness = {DIP(2), DIP(2), DIP(2), DIP(2)}};
            if (!im_input_draw_focus_visual(s, &focus))
                return false;
        }
    }
    return true;
}
