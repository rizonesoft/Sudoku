/* The one place under the keys that says what matters now: a hint, a check, a refusal or the result. */
#include "window.h"
#include <impossible/text.h>

#define DIP(x) ((x) * IM_ONE)

static char *put(char *s, const char *text) {
    while (*text)
        *s++ = *text++;
    *s = 0;
    return s;
}
static const char no_date[] = "Windows gave no date. Place the last number again.";
static const char no_credit[] = "This result could not be saved.";

void message_clear(View *v) {
    v->said[0] = v->strong[0] = 0;
    v->result = false;
    v->hint = (Hint){.target = -1};
    v->hint_cell = -1;
}
void message_say(View *v, const char *text) {
    size_t n = 0;
    while (text[n] && n < sizeof v->said - 1)
        n++;
    memcpy(v->said, text, n);
    v->said[n] = 0;
    v->strong[0] = 0;
    v->times_said++;
}
/* None, one or several wrong entries. */
void message_check(View *v) {
    unsigned wrong = v->check.wrong;
    if (!wrong) {
        message_say(v, "Everything is right so far.");
        return;
    }
    char text[80], *s = text;
    if (wrong == 1)
        s = put(s, "One number is");
    else
        s = put(clock_number(s, wrong, 1), " numbers are");
    s = clock_number(put(s, " wrong. The first is at row "), v->check.first / 9 + 1, 1);
    s = clock_number(put(s, ", column "), v->check.first % 9 + 1, 1);
    put(s, ".");
    message_say(v, text);
}
void message_result(View *v) {
    if (!v->game->board.solved)
        return;
    message_clear(v);
    put(clock_time(put(v->strong, "Solved in "), v->game->elapsed), ".");
    v->result = true;
    v->times_said++;
    v->said[0] = ' ';
    v->said[1] = 0;
    if (v->level < 0 || v->best_ms == NO_BEST)
        return;
    char *s = v->said;
    bool best = v->game->elapsed <= v->best_ms;
    s = put(s, best ? "That is your best " : "Your best ");
    s = put(put(s, level_names[v->level]), " time");
    if (!best)
        s = clock_time(put(s, " is "), v->best_ms);
    put(s, ".");
}
/* What the engine answered to a hint, a step of it or its application. */
void message_hint(View *v, HintStatus status) {
    switch (status) {
    case HINT_WHERE:
    case HINT_WHY:
    case HINT_PLACE:
    case HINT_REMOVE:
        v->hint_cell = v->hint.target;
        message_say(v, v->hint.text);
        if (status == HINT_PLACE) { // the digit is what the step is about
            size_t n = im_length(v->said);
            v->strong[0] = v->said[n - 2];
            v->strong[1] = 0;
        }
        break;
    case HINT_LIMIT:
    case HINT_STALLED:
        message_clear(v);
        message_say(v, "No next step was found.");
        break;
    case HINT_NO_DATE: // the day's last number, which the same button can place again
        message_say(v, no_date);
        break;
    case HINT_REFUSED:
        message_say(v, no_credit);
        break;
    case HINT_INVALID:
    case HINT_CONTRADICTION:
        message_clear(v);
        message_say(v, "This hint could not be shown.");
        break;
    default:
        message_clear(v);
    }
}
void message_move(View *v) {
    if (v->move == FINISHED)
        message_result(v);
    else if (v->move == FULL_WRONG)
        message_check(v);
    else if (v->move == NO_DATE)
        message_say(v, no_date);
    else if (v->move == BAD_MOVE)
        message_say(v, no_credit);
    else if (game_message(v->move))
        message_say(v, game_message(v->move));
}
bool message_has(const View *v, Command c) {
    bool hint = v->hint_cell >= 0 && hint_button(v->hint.stage);
    if (!message_shown(v))
        return false;
    if (v->entering || c > SAY_NEW)
        return v->entering && (c == OWN_CANCEL || c == OWN_START || c == OWN_PASTE);
    return c == SAY_CLOSE ? !v->result : c == SAY_NEXT ? hint : v->result;
}
/* A pause hides what a message tells of the puzzle too. It is there again when the game goes on. */
bool message_shown(const View *v) { return v->said[0] && !v->game->paused; }

/* The place of each letter. The strong part stands first in a result and is the digit in a hint. With a
   surface it draws. Returns the number of lines, or 0 when a letter could not be drawn. */
static int flow(View *v, im_surface *s, uint32_t ink) {
    const im_font *font[] = {&v->fonts.face[REGULAR], &v->fonts.face[SEMIBOLD]};
    im_fixed scale = s ? s->scale : IM_ONE, size = scaled(grown(v, body.size), scale),
             line = scaled(grown(v, body.line_height), scale);
    im_fixed left = scaled(v->notice.left + DIP(14), scale), top = scaled(v->notice.top + DIP(12), scale);
    im_fixed room = scaled(v->notice.right - v->notice.left - DIP(28), scale), x = 0;
    size_t digit = v->strong[0] && !v->result ? im_length(v->said) - 2 : (size_t)-1;
    int lines = 1;
    for (int part = v->result ? 0 : 1; part < 2; part++) {
        const char *text = part ? v->said : v->strong;
        for (size_t i = 0; text[i];) {
            // A word with the spaces before it. A line begins without them.
            size_t start = i, end = i;
            while (text[end] == ' ')
                end++;
            size_t word = end;
            while (text[end] && text[end] != ' ')
                end++;
            im_fixed wide = 0, gap = 0;
            for (size_t k = start; k < end; k++) {
                im_fixed dx = text_step(font[!part || k == digit], text + k, size, false);
                *(k < word ? &gap : &wide) += dx;
            }
            if (x && x + gap + wide > room) {
                x = 0;
                lines++;
                start = word;
            }
            for (size_t k = start; k < end; k++) {
                const im_font *f = font[!part || k == digit];
                im_fixed dx = text_step(f, text + k, size, false);
                if (x && x + dx > room) { // a word wider than the line goes on in the next
                    x = 0;
                    lines++;
                }
                im_fixed y = text_foot(font[0], size, top + (lines - 1) * line, top + lines * line);
                if (s && text[k] != ' ' &&
                    !im_font_draw_glyph(s, v->allocator, f, im_font_glyph_index(f, text[k]), left + x, y,
                                        size, ink))
                    return 0;
                x += dx;
            }
            i = end;
        }
        if (!part && x)
            x += text_step(font[0], " ", size, false);
    }
    return lines;
}
bool message_draw(View *v, im_surface *s, const Style *style) {
    return !message_shown(v) || flow(v, s, style->colour[PRIMARY]) > 0;
}

static im_fixed button_height(const View *v) {
    im_fixed line = grown(v, body.line_height);
    return line > DIP(32) ? line : DIP(32);
}
static im_fixed button_width(View *v, const char *name, bool action) {
    return text_width(v, name, action ? SEMIBOLD : REGULAR, body.size) + DIP(24);
}
static im_fixed button(View *v, const char *name, Command c, im_fixed right, im_fixed y, bool action) {
    Face face = action ? SEMIBOLD : REGULAR;
    im_fixed w = button_width(v, name, action), h = button_height(v);
    Element *e = node(v, name, (im_rect){right - w, y, right, y + h}, action ? ACTION_TEXT : PRIMARY);
    e->button = c;
    e->radius = 4;
    e->size = body.size;
    e->face = face;
    e->fill = action ? ACTION_TOP : CONTROL;
    e->caption = (im_rect){e->box.left + DIP(12), y, right, y + h};
    if (v->pressed == c && (v->key || v->hover == c))
        e->ink = SECONDARY;
    return e->box.left - DIP(8);
}
/* Lay the message out below `top` and return the height it takes, its margin included. */
im_fixed message_layout(View *v, im_fixed top, im_fixed left, im_fixed right) {
    v->notice = (im_rect){0};
    if (!message_shown(v))
        return 0;
    top += DIP(12);
    v->notice = (im_rect){left, top, right, top};
    im_fixed text = flow(v, NULL, 0) * grown(v, body.line_height), high = button_height(v);
    v->notice.bottom = top + text + DIP(12 + 8 + 12) + high;
    int card = v->count;
    Element *e = node(v, "msg", v->notice, PRIMARY);
    e->fill = CARD;
    e->radius = 4;
    e = node(v, v->said, (im_rect){left + DIP(14), top + DIP(12), right - DIP(14), top + DIP(12) + text},
             PRIMARY);
    e->size = body.size;
    e->wrapped = true;
    if (v->result) {
        im_fixed w = 0;
        for (const char *p = v->strong; *p; p++)
            w += text_step(&v->fonts.face[SEMIBOLD], p, grown(v, body.size), false);
        e = node(v, v->strong,
                (im_rect){left + DIP(14), top + DIP(12), left + DIP(14) + w, top + DIP(12) + grown(v, 19)},
                PRIMARY);
        e->size = body.size;
        e->face = SEMIBOLD;
        e->wrapped = true;
    }
    im_fixed y = top + DIP(12) + text + DIP(8), x = right - DIP(14);
    const char *yes = v->entering ? "Start" : v->result ? "New puzzle" : hint_button(v->hint.stage);
    const char *no = v->entering ? "Cancel" : v->result ? "Statistics" : "Close";
    Command go = v->entering ? OWN_START : v->result ? SAY_NEW : SAY_NEXT;
    Command leave = v->entering ? OWN_CANCEL : v->result ? SAY_STATISTICS : SAY_CLOSE;
    if (go != SAY_NEXT || message_has(v, SAY_NEXT)) {
        // Without room for both side by side the first has a line of its own under the other.
        bool two = button_width(v, yes, true) + DIP(8) + button_width(v, no, false) > x - left - DIP(14);
        im_fixed next = button(v, yes, go, x, y + (two ? high + DIP(8) : 0), true);
        if (two)
            v->notice.bottom += high + DIP(8);
        else
            x = next;
    }
    button(v, no, leave, x, y, false);
    v->nodes[card].box = v->notice;
    return v->notice.bottom - top + DIP(12);
}
void message_button(im_surface *s, const Style *style, const Element *e, im_rect b, im_button_state state) {
    im_radii radii = {e->radius * s->scale, e->radius * s->scale, e->radius * s->scale, e->radius * s->scale};
    if (e->fill != ACTION_TOP || style->palette.theme == IM_CONTRAST || state == IM_PRESSED) {
        plain_button(s, style, b, state);
        return;
    }
    im_gradient_stop stops[] = {{0, style->colour[ACTION_TOP]}, {IM_ONE, style->colour[ACTION_BOTTOM]}};
    if (state == IM_HOVER) // 6 percent brighter
        for (int i = 0; i < 2; i++) {
            uint32_t c = stops[i].argb, out = c >> 24 << 24;
            for (int shift = 0; shift < 24; shift += 8) {
                uint32_t n = (c >> shift & 255) * 106 / 100;
                out |= (n > 255 ? 255 : n) << shift;
            }
            stops[i].argb = out;
        }
    im_linear_gradient fill = {.end_y = IM_ONE, .stops = stops, .stop_count = 2};
    im_gradient_fill_rect_linear(s, b, radii, &fill);
    im_stroke_edges_argb(s, b, radii, 0, s->scale, 0, 0, style->colour[ACTION_LIGHT]);
    im_stroke_edges_argb(s, b, radii, 0, 0, 0, s->scale, style->colour[ACTION_SHADE]);
}
