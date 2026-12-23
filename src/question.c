/* A question over the page, with one answer and Cancel. It is asked before something is lost, so the focus
   begins on Cancel. The SDK's content dialog owns the keys, the presses and the focus. The rectangles and the
   drawing are those of the design. */
#include "window.h"
#include <layer.h>
#include <paragraph.h>
#include <impossible/text.h>
#include <impossible/win_host.h>

#define DIP(x) ((x) * IM_ONE)
enum { WIDE = 360, PAD = 24, EDGE = 12, BAR = 3, GAP = 16, DOUBLE_MS = 500 };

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

/* Lay out or, with a surface, draw wrapped text. The height is in device pixels, or -1. */
im_fixed dialog_text(const View *v, im_surface *s, const char *text, size_t strong, Face face,
                     const TextStyle *style, im_rect b, uint32_t ink) {
    size_t n = im_length(text);
    im_para_run runs[2] = {{.byte_end = (uint32_t)n,
                            .font = &v->fonts.face[face],
                            .font_size = scaled(grown(v, style->size), v->scale),
                            .color = ink,
                            .kerning = true}};
    if (strong) {
        runs[1] = runs[0];
        runs[0].font = &v->fonts.face[BOLD];
        runs[0].byte_end = runs[1].byte_start = (uint32_t)strong;
    }
    im_para_style para = {.max_width = b.right - b.left,
                          .line_height = scaled(grown(v, style->line_height), v->scale),
                          .trim = IM_PARA_TRIM_NONE,
                          .wrap = IM_PARA_WRAP};
    im_paragraph p;
    if (!im_paragraph_build(&p, v->allocator, text, n, runs, strong ? 2 : 1, &para))
        return -1;
    im_fixed height = p.height;
    // A paragraph counts its lines from the letters' height. Here they stand as all other text does.
    im_fixed foot = text_foot(runs[0].font, runs[0].font_size, b.top, b.top + para.line_height);
    if (s && !im_paragraph_draw(s, v->allocator, &p, b.left, foot - p.lines[0].baseline))
        height = -1;
    im_paragraph_destroy(&p);
    return height;
}
im_fixed text_lines(const View *v, im_surface *s, const char *text, const TextStyle *style, im_rect b,
                    uint32_t ink) {
    return dialog_text(v, s, text, 0, style->face, style, b, ink);
}

static im_fixed line_width(const View *v, const char *text, Face face) {
    im_fixed w = 0;
    for (const char *p = text; *p; p += utf8_length(p))
        w += text_step(&v->fonts.face[face], p, grown(v, body.size), false);
    return w;
}
/* The end of the first of two values, when both are too wide for one line. */
static const char *split(const View *v, const char *value, im_fixed room) {
    if (line_width(v, value, SEMIBOLD) > room)
        for (const char *p = value; *p; p++)
            if (p[0] == ' ' && (uint8_t)p[1] == 0xc2 && (uint8_t)p[2] == 0xb7) // a middle dot
                return p;
    return NULL;
}
/* The widest value of the block that line `i` is in. A rule begins a new block. */
static im_fixed value_width(const View *v, const Reading *r, int i) {
    im_fixed widest = 0;
    while (i > 0 && !r->lines[i].rule)
        i--;
    do {
        im_fixed w = r->lines[i].value ? line_width(v, r->lines[i].value, SEMIBOLD) : 0;
        widest = w > widest ? w : widest;
    } while (++i < r->count && !r->lines[i].rule);
    return widest;
}
/* What is left of `width` for a name, or all of it when the value has to stand below. */
static im_fixed name_width(const View *v, const Reading *r, int i, im_fixed width, bool *below) {
    im_fixed left = r->lines[i].value ? width - DIP(GAP) - value_width(v, r, i) : width;
    *below = left < width * 2 / 5;
    return *below ? width : left;
}
static size_t join(char out[128], const ReadLine *l) {
    size_t n = 0, strong = 0;
    if (l->strong) {
        for (const char *p = l->strong; *p; p++)
            out[n++] = *p;
        strong = n;
        out[n++] = ' ';
    }
    for (const char *p = l->text; *p && n < 127; p++)
        out[n++] = *p;
    out[n] = 0;
    return strong;
}
/* Put each line under the one before it. Returns the height of them all, or -1. */
static im_fixed read_place(View *v, Reading *r, im_fixed width) {
    im_fixed y = 0;
    for (int i = 0; i < r->count; i++) {
        ReadLine *l = &r->lines[i];
        bool below;
        char text[128];
        size_t strong = join(text, l);
        im_rect room = {0, 0, scaled(name_width(v, r, i, width, &below), v->scale), 0};
        im_fixed h = dialog_text(v, NULL, text, strong, REGULAR, &body, room, 0);
        if (h < 0)
            return -1;
        l->top = y += DIP(l->above);
        l->height = (im_fixed)((int64_t)h * IM_ONE / v->scale);
        if (l->value && below)
            l->height += grown(v, body.line_height) * (split(v, l->value, width) ? 2 : 1);
        y += l->height;
    }
    return y + DIP(r->below);
}
/* The boxes of the lines, moved by what is scrolled. A paragraph has its strong words as a part of its own.
 */
static int read_elements(const View *v, Element *out) {
    const Question *q = &v->question;
    const Reading *r = q->ask.reading;
    im_rect b = q->dialog.layout.content;
    im_fixed down = title_height(v) + b.top - q->dialog.offset, width = b.right - b.left;
    int n = 0;
    Element *whole = NULL;
    for (int i = 0; i < r->count; i++) {
        const ReadLine *l = &r->lines[i];
        bool below;
        im_fixed room = name_width(v, r, i, width, &below), one = grown(v, body.line_height);
        im_rect box = {b.left, down + l->top, b.left + room, down + l->top + l->height};
        Element e = {.ink = PRIMARY, .size = 14, .fill = ROLE_COUNT, .face = REGULAR, .wrapped = true};
        if (l->strong) {
            if (!whole) {
                whole = &out[n++];
                *whole = e;
                whole->name = r->whole;
                whole->box = box;
            }
            whole->box.bottom = box.bottom;
            box.right = b.left + line_width(v, l->strong, BOLD);
            box.bottom = box.top + one - IM_ONE;
            e.face = BOLD;
        } else
            whole = NULL;
        e.name = l->strong ? l->strong : l->text;
        e.box = box;
        if (l->value && below)
            e.box.bottom -= one * (split(v, l->value, width) ? 2 : 1);
        out[n++] = e;
        if (!l->value)
            continue;
        e.name = l->value;
        e.face = SEMIBOLD;
        e.box = (im_rect){below ? b.left : b.right - value_width(v, r, i), below ? e.box.bottom : box.top,
                          b.right, box.bottom};
        out[n++] = e;
    }
    return n;
}
/* One line of a value, against the right side of its box. */
static bool value_draw(const View *v, im_surface *s, const Style *style, const char *from, const char *end,
                       im_rect b) {
    char text[56];
    size_t n = 0;
    while (*from && from != end && n < sizeof text - 1)
        text[n++] = *from++;
    text[n] = 0;
    b.bottom = b.top + grown(v, body.line_height);
    b.left = b.right - line_width(v, text, SEMIBOLD);
    Element e = {.name = text, .box = b, .size = body.size, .face = SEMIBOLD, .ink = PRIMARY};
    return element_text(v, s, &e, grown(v, body.size), style->colour[PRIMARY]);
}
static bool lines_draw(View *v, im_surface *s, const Style *style) {
    const Question *q = &v->question;
    const Reading *r = q->ask.reading;
    const im_dialog_layout *l = &q->dialog.layout;
    im_fixed top = title_height(v) + l->content.top - q->dialog.offset, x = l->content.left;
    im_fixed width = l->content.right - x;
    bool ok = true;
    for (int i = 0; i < r->count && ok; i++) {
        const ReadLine *n = &r->lines[i];
        bool below;
        char text[128];
        size_t strong = join(text, n);
        im_fixed room = name_width(v, r, i, width, &below), y = top + n->top;
        im_rect b = text_box((im_rect){x, y, x + room, y + n->height}, s->scale);
        ok = dialog_text(v, s, text, strong, REGULAR, &body, b, style->colour[PRIMARY]) >= 0;
        if (n->rule) {
            im_rect rule = device_box((im_rect){x, y - DIP(15), x + width, y - DIP(14)}, s->scale);
            im_fill_argb(s, rule, (im_radii){0}, style->colour[DIVIDER]);
        }
        if (!ok || !n->value)
            continue;
        const char *second = below ? split(v, n->value, width) : NULL;
        if (below)
            y += n->height - grown(v, body.line_height) * (second ? 2 : 1);
        ok = value_draw(v, s, style, n->value, second, (im_rect){x, y, x + width, 0});
        if (ok && second)
            ok = value_draw(v, s, style, second + im_length(" · "), NULL,
                            (im_rect){x, y + grown(v, body.line_height), x + width, 0});
    }
    return ok;
}
/* What is under the title, scrolled between it and the buttons. */
static bool content_draw(View *v, im_surface *s, const Style *style) {
    const Question *q = &v->question;
    const im_dialog_layout *l = &q->dialog.layout;
    im_fixed x = l->content.right, high = l->commands.top - l->content.top;
    im_rect view = {l->bounds.left, title_height(v) + l->content.top, l->bounds.right,
                    title_height(v) + l->commands.top};
    if (!im_layer_push_clip_rect(s->layers, device_box(view, s->scale)))
        return false;
    bool ok = q->ask.reading ? lines_draw(v, s, style) : settings_draw(v, s, style);
    im_layer_pop_clip(s->layers);
    if (l->limit > DIP(PAD)) { // more than the empty space at the end is hidden: how far it is scrolled
        im_fixed thumb = (im_fixed)((int64_t)high * high / (high + l->limit));
        im_fixed at = view.top + (im_fixed)((int64_t)(high - thumb) * q->dialog.offset / l->limit);
        im_rect bar = device_box((im_rect){x + DIP(12), at, x + DIP(15), at + thumb}, s->scale);
        im_fixed round = 3 * s->scale / 2;
        im_fill_argb(s, bar, (im_radii){round, round, round, round}, style->colour[SECONDARY]);
    }
    return ok;
}
/* What is told under the title in lines of its own, which scroll while the title stays. */
static bool lines(const Question *q) { return q->ask.reading || q->ask.settings; }
/* The boxes of the question for the window as it is now. */
bool question_place(View *v) {
    Question *q = &v->question;
    if (!q->open)
        return true;
    im_dialog_layout *l = &q->dialog.layout;
    im_fixed width = DIP(WIDE), room = v->client_width - DIP(24), high = v->client_height - title_height(v);
    if (width > room)
        width = room;
    im_rect now_for = {v->scale, (im_fixed)v->text_scale, v->client_width, high};
    bool moved = memcmp(&q->laid_for, &now_for, sizeof now_for);
    q->laid_for = now_for;
    if (moved) { // no press outlives the layout that it began on
        q->dialog.captured = q->dialog.space_pressed = false;
        if (q->ask.settings)
            settings_cancel(v);
    }
    im_rect line = {0, 0, scaled(width - DIP(2 * PAD), v->scale), 0};
    im_fixed heights[3] = {0};
    const char *texts[] = {q->ask.title, q->ask.text, q->ask.warning};
    for (int i = 0; i < 3; i++) {
        im_fixed h = !texts[i] ? 0 : text_lines(v, NULL, texts[i], i ? &body : &dialog_heading, line, 0);
        if (h < 0)
            return false;
        heights[i] = (im_fixed)((int64_t)h * IM_ONE / v->scale);
    }
    // Of what is read only the lines scroll, and of a question all that is said, over the buttons that stay.
    im_fixed told = q->ask.reading    ? read_place(v, q->ask.reading, width - DIP(2 * PAD))
                    : q->ask.settings ? settings_place(v, width - DIP(2 * PAD))
                                      : 0;
    if (told < 0)
        return false;
    im_fixed button = grown(v, body.line_height) + DIP(12);
    im_fixed said = heights[0] + told + (q->ask.moving ? DIP(BAR + 10) : 0);
    for (int i = 1; i < 3; i++)
        said += texts[i] ? heights[i] + DIP(10) : 0;
    // Where the title and the buttons would leave less than a line of the text, the empty space gives way.
    im_fixed pad = DIP(PAD), after = DIP(12), top, below, over;
    for (;;) {
        im_fixed edge = pad / 2;
        top = 2 * pad + after + said;
        below = DIP(1) + 2 * pad + button;
        over = top + below - (high - 2 * edge);
        over = over < 0 ? 0 : told && over > told ? told : over;
        if (!told || !over || pad == DIP(8) ||
            told - over >= grown(v, body.line_height) + DIP(q->ask.reading ? q->ask.reading->below : 0))
            break;
        pad = DIP(8);
        after = DIP(4);
    }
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
    im_fixed x = (v->client_width - width) / 2, y = (high - height) / 2 / IM_ONE * IM_ONE;
    if (y < 0)
        y = 0;
    l->bounds = (im_rect){x, y, x + width, y + height};
    im_fixed at = y + pad;
    for (int i = 0; i < 3; i++) {
        q->texts[i] = (im_rect){x + DIP(PAD), at, x + width - DIP(PAD), at + heights[i]};
        at += !i ? heights[i] + after : texts[i] ? heights[i] + DIP(10) : 0;
    }
    l->title = q->texts[0];
    // The SDK scrolls where the wheel and a finger are in it.
    l->content = lines(q) ? (im_rect){l->title.left, at, l->title.right, y + top - pad}
                          : (im_rect){x, y, x + width, y + top};
    l->limit = over;
    l->commands = (im_rect){x, y + top, x + width, y + height};
    if (moved && q->ask.settings && q->dialog.focus == IM_DIALOG_CONTENT)
        settings_reveal(v);
    if (q->dialog.offset > over)
        q->dialog.offset = over;
    im_fixed half = q->ask.yes ? (width - DIP(2 * PAD + 8)) / 2 : width - DIP(2 * PAD);
    im_fixed by = y + top + DIP(1) + pad;
    if (q->ask.yes)
        l->buttons[IM_DIALOG_PRIMARY] = (im_rect){x + DIP(PAD), by, x + DIP(PAD) + half, by + button};
    l->buttons[IM_DIALOG_CLOSE] =
        (im_rect){x + width - DIP(PAD) - half, by, x + width - DIP(PAD), by + button};
    return true;
}

/* No button of these stands out, and the focus begins on the one that changes nothing. */
static bool plain(const Question *q) { return q->ask.careful || q->ask.reading || q->ask.settings; }

bool question_show(View *v, const Ask *ask) {
    Question *q = &v->question;
    if (!q->open || !im_equal(q->ask.title, ask->title))
        q->opening = ++v->openings;
    question_close(v); // a press or a key that began on the last face ends with it
    cancel_press(v);
    v->hover = NONE;
    v->hovered_cell = -1;
    q->ask = *ask;
    if (!q->ask.no)
        q->ask.no = "Cancel";
    q->warned += ask->warning != NULL;
    q->since = v->now_ms;
    q->answered = q->arranged = q->touched = false;
    q->keyboard = v->keyboard;
    im_content_dialog_init(&q->dialog);
    im_dialog_options options = {.title = q->ask.title,
                                 .content = q->ask.text      ? q->ask.text
                                            : q->ask.warning ? q->ask.warning
                                                             : q->ask.title,
                                 .accessible_name = q->ask.title,
                                 .buttons = {{.label = q->ask.yes}, {0}, {.label = q->ask.no}},
                                 .reduced_motion = true,
                                 .content_focusable = q->ask.settings,
                                 // Nothing is lost by a key that was meant for something else. What was
                                 // agreed to and failed may be tried again at once.
                                 .default_button = q->ask.yes && (q->ask.warning || q->ask.again) && !plain(q)
                                                       ? IM_DIALOG_DEFAULT_PRIMARY
                                                       : IM_DIALOG_DEFAULT_CLOSE,
                                 .notify = answer,
                                 .ctx = q};
    if (im_content_dialog_show(&q->dialog, &q->window, &options) != IM_DIALOG_OK)
        return false;
    q->dialog.focus = q->dialog.focus == IM_DIALOG_CONTENT ? IM_DIALOG_CLOSE : q->dialog.focus;
    q->open = true;
    return true;
}
void question_warn(View *v, const char *warning) {
    v->question.ask.warning = warning;
    v->question.warned++;
    v->question.dialog.offset = INT32_MAX; // its line is the last: the next drawing scrolls down to it
}
/* The bar has to move, and with reduced motion the program still looks for what is made. */
uint32_t question_frame(const View *v) {
    const Question *q = &v->question;
    if (!q->open)
        return 0;
    return q->ask.settings ? settings_frame(v) : !q->ask.moving ? 0 : v->reduced ? 100 : 16;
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
/* A second click or tap on the button whose press brought this question, right after the first. */
static bool again(const View *v, const im_input_event *in) {
    const Question *q = &v->question;
    im_rect b = q->tapped_box;
    int64_t x = (int64_t)in->dev_x * IM_ONE / v->scale, y = (int64_t)in->dev_y * IM_ONE / v->scale;
    return q->ask.careful && q->tapped && v->now_ms - q->tapped_ms < DOUBLE_MS && x >= b.left - DIP(8) &&
           x < b.right + DIP(8) && y >= b.top - DIP(8) && y < b.bottom + DIP(8);
}
/* An open question takes every key and press. */
bool question_event(View *v, const im_event *e, Command *out) {
    Question *q = &v->question;
    *out = NONE;
    if (!q->open)
        return false;
    if (e->kind == IM_DPI_CHANGED) // no press outlives the picture that it began on
        q->dialog.captured = q->dialog.space_pressed = false;
    if (q->ask.settings &&
        (e->kind == IM_DPI_CHANGED || e->kind == IM_WINDOW_MINIMIZED_CHANGED ||
         e->kind == IM_SESSION_LOCK_CHANGED || (e->kind == IM_WINDOW_ACTIVE_CHANGED && !e->active)))
        settings_cancel(v);
    im_input_event in;
    if (!im_win_event_to_menu_input(e, &in))
        return e->kind == IM_POINTER_DOWN || e->kind == IM_POINTER_UP;
    bool key = in.kind == IM_INPUT_KEY_DOWN || in.kind == IM_INPUT_KEY_UP || in.kind == IM_INPUT_TEXT;
    if (key && (e->mods & IM_MOD_ALT))
        return false;
    if (in.kind == IM_INPUT_KEY_DOWN)
        q->keyboard = true;
    in.dev_y -= scaled(title_height(v), v->scale);
    if (in.kind == IM_INPUT_POINTER_DOWN) {
        if (!q->touched && (e->is_double_click || again(v, &in))) // the first click was for what opened it
            return true;
        q->touched = true;
        q->keyboard = false;
    }
    bool taken = q->ask.settings && settings_event(v, &in, out);
    if (!taken && in.kind == IM_INPUT_KEY_DOWN && in.key >= 0x23 && in.key <= 0x28)
        scroll(q, in.key);
    // WORKAROUND: the dialog of the pinned SDK scrolls under a finger only, and a pen scrolls in Windows too.
    if (in.kind == IM_INPUT_POINTER_DOWN && in.device == IM_DEVICE_PEN && lines(q))
        in.device = IM_DEVICE_TOUCH;
    // A key that is held since before the question, or since a start that failed, answers nothing.
    if (!(in.kind == IM_INPUT_KEY_DOWN && (in.key == 13 || in.key == 27 || in.key == 32) && e->key_repeat))
        im_content_dialog_input(&q->dialog, &in, taken);
    if (q->answered) {
        q->answered = false;
        q->tapped = in.kind == IM_INPUT_POINTER_UP;
        q->tapped_ms = v->now_ms;
        q->tapped_box = q->dialog.layout.buttons[IM_DIALOG_PRIMARY];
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
    im_fixed down = title_height(v);
#define AT(r)                                                                                                \
    {                                                                                                        \
        (r).left, (r).top + down, (r).right, (r).bottom + down                                               \
    }
    int n = 0;
    im_rect texts[3];
    for (int i = 0; i < 3; i++) {
        im_fixed gone = lines(q) ? 0 : q->dialog.offset;
        texts[i] = q->texts[i];
        texts[i].top -= gone;
        texts[i].bottom -= gone;
    }
    out[n++] = (Element){
        .name = "smoke", .ink = PRIMARY, .box = {0, down, v->client_width, v->client_height}, .fill = SMOKE};
    out[n++] = (Element){.name = "dlg", .ink = PRIMARY, .box = AT(l->bounds), .radius = 8, .fill = BASE};
    im_rect top = AT(l->bounds);
    top.bottom = l->commands.top + down;
    out[n++] = (Element){.name = "top", .ink = PRIMARY, .box = top, .fill = DIALOG_TOP};
    out[n++] = (Element){.name = q->ask.title,
                         .ink = PRIMARY,
                         .box = AT(texts[0]),
                         .size = dialog_heading.size,
                         .face = dialog_heading.face,
                         .fill = ROLE_COUNT};
    if (q->ask.text)
        out[n++] = (Element){.name = q->ask.text,
                             .ink = PRIMARY,
                             .box = AT(texts[1]),
                             .size = body.size,
                             .fill = ROLE_COUNT,
                             .face = REGULAR};
    if (q->ask.warning)
        out[n++] = (Element){.name = q->ask.warning,
                             .ink = WARN,
                             .box = AT(texts[2]),
                             .size = body.size,
                             .fill = ROLE_COUNT,
                             .face = REGULAR};
    if (q->ask.moving) {
        im_rect bar = AT(texts[2]); // under all that is said
        bar.top = q->ask.warning ? bar.bottom + DIP(10) : bar.top;
        bar.bottom = bar.top + DIP(BAR);
        out[n++] = (Element){.name = "bar", .ink = PRIMARY, .box = bar, .radius = 2, .fill = LINE};
        // A third of the bar goes by in a second and a half.
        im_fixed wide = bar.right - bar.left, third = wide / 3;
        // It is in sight from the first frame on, and has gone once round when it is where it began.
        im_fixed way = wide + third, gone = (im_fixed)((int64_t)way * ((v->now_ms - q->since) % 1500) / 1500);
        im_fixed at = v->reduced || !way ? 0 : (third + gone) % way - third; // it may have no size yet
        bar.right = bar.left + at + third < bar.right ? bar.left + at + third : bar.right;
        bar.left += at > 0 ? at : 0;
        out[n++] = (Element){.name = "i", .ink = PRIMARY, .box = bar, .radius = 2, .fill = CYAN};
    }
    if (q->ask.reading)
        n += read_elements(v, out + n);
    if (q->ask.settings)
        n += settings_elements(v, out + n);
    if (q->ask.yes)
        out[n++] = (Element){.name = q->ask.yes,
                             .box = AT(l->buttons[IM_DIALOG_PRIMARY]),
                             .size = 14,
                             .radius = 4,
                             .face = plain(q) ? REGULAR : SEMIBOLD,
                             .ink = plain(q) ? PRIMARY : ACTION_TEXT,
                             .fill = plain(q) ? CONTROL : ACTION_TOP,
                             .button = SAY_NEXT};
    out[n++] = (Element){.name = q->ask.no,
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
    if (!question_place(v))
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
    for (; !parts[words].button && !parts[words].wrapped && drawn; words++) {
        const Element *e = &parts[words];
        if (!e->size) { // the bar that moves
            im_fixed round = e->radius * s->scale;
            if (e->box.right > e->box.left)
                im_fill_argb(s, device_box(e->box, s->scale), (im_radii){round, round, round, round},
                             style->colour[e->fill]);
            continue;
        }
        drawn = text_lines(v, s, e->name, words == 3 ? &dialog_heading : &body, text_box(e->box, s->scale),
                           style->colour[e->ink]) >= 0;
    }
    im_layer_pop_clip(s->layers);
    if (!drawn)
        return false;
    if (lines(q) && !content_draw(v, s, style))
        return false;
    const im_dialog_layout *l = &q->dialog.layout;
    if (l->limit && !lines(q)) { // how far the words are scrolled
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
        if (e->wrapped)
            continue; // content_draw has them
        im_dialog_button which = e->button == SAY_NEXT ? IM_DIALOG_PRIMARY : IM_DIALOG_CLOSE;
        const im_content_dialog *d = &q->dialog;
        bool held = (d->captured && d->pressed == which && d->hover == which) ||
                    (d->space_pressed && d->focus == which);
        im_button_state state = held ? IM_PRESSED : d->hover == which ? IM_HOVER : IM_REST;
        message_button(s, style, e, b, state);
        im_fixed w = 0;
        for (const char *p = e->name; *p; p += utf8_length(p))
            w += text_step(&v->fonts.face[e->face], p, grown(v, e->size), false);
        Element word = *e;
        word.box.left = (e->box.left + e->box.right - w) / 2;
        // Its line has the height of a line of text and is in the middle of the button.
        word.box.top = (e->box.top + e->box.bottom - grown(v, body.line_height)) / 2;
        word.box.bottom = word.box.top + grown(v, body.line_height);
        if (!element_text(v, s, &word, grown(v, e->size), button_ink(style, state, style->colour[e->ink])))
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
