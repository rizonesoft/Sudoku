/* Reads the drawn frame back: the texts of a state, one line at a time, and the ink that each has left. */
#include "ink.h"
#include <impossible/text.h>

#define DIP(n) ((n) * IM_ONE)

static size_t copy(char *out, const char *from, size_t n) {
    for (size_t i = 0; i < n; i++)
        out[i] = from[i];
    out[n] = 0;
    return n;
}
static const im_font *font_of(const Line *l, size_t i) {
    return &view.fonts.face[i >= l->first && i < l->last ? l->strong : l->face];
}
/* The width up to letter `n`, in pixels of 16.16 at `scale`. */
static im_fixed width(const Line *l, size_t n, im_fixed scale) {
    im_fixed size = scaled(l->size, scale), w = 0;
    for (size_t i = 0; i < n && l->text[i]; i += utf8_length(l->text + i))
        w += l->plain ? advance(font_of(l, i), (uint8_t)l->text[i], size, false)
                      : text_step(font_of(l, i), l->text + i, size, l->tabular);
    return w;
}
/* Break the text of `l` at its spaces into lines of at most `room`. */
static int broken(Line *out, const Line *l, im_fixed room, im_fixed high, bool sentences) {
    int n = 0;
    size_t from = 0, all = im_length(l->text);
    while (from < all) {
        size_t end = from, next = from;
        while (next < all) {
            size_t word = next;
            while (word < all && l->text[word] == ' ')
                word++;
            while (word < all && l->text[word] != ' ')
                word++;
            Line whole = *l;
            whole.text[word] = 0;
            // The same letters without those before `from`
            copy(whole.text, l->text + from, word - from);
            whole.first = l->first > from ? l->first - from : 0;
            whole.last = l->last > from ? l->last - from : 0;
            if (end > from && width(&whole, word - from, view.scale) > scaled(room, view.scale))
                break;
            out[n] = whole;
            end = next = word;
            if (sentences && l->text[end - 1] == '.')
                break;
        }
        out[n].top = l->top + n * high;
        out[n].bottom = out[n].top + high;
        n++;
        from = end;
        while (from < all && l->text[from] == ' ')
            from++;
    }
    return n;
}
static bool apart(im_rect a, im_rect b) {
    return a.right <= b.left || b.right <= a.left || a.bottom <= b.top || b.bottom <= a.top;
}
/* What lies over the page, or nothing. */
static im_rect over(void) {
    static Element some[QUESTION_NODES];
    if (question_shown(&view))
        return (im_rect){0, title_height(&view), view.client_width, view.client_height};
    if (view.calendar.open)
        return view.calendar.box;
    return menu_shown(&view) && menu_elements(&view, some) ? some[0].box : (im_rect){0};
}
static bool in_view(im_rect box, bool pinned) {
    im_rect room = view.page.room;
    return pinned || !page_scrolls(&view) || (box.top >= room.top && box.bottom <= room.bottom);
}
/* In a dialog what is scrolled away is cut off. */
static bool dialog_view(im_rect b) {
    const im_dialog_layout *l = &view.question.dialog.layout;
    im_fixed title = title_height(&view);
    return !(view.question.ask.reading || view.question.ask.settings) ||
           (b.top >= title + l->content.top && b.bottom <= title + l->commands.top) ||
           b.bottom <= title + l->content.top || b.top >= title + l->commands.top;
}
int parts(Element *out) {
    im_rect top = over();
    int n = 0;
    for (int i = 0; i < view.count + view.key_count; i++) {
        const Element *e = element(&view, i);
        if (in_view(e->box, e->pinned) && (!top.right || apart(e->box, top)))
            out[n++] = *e;
    }
    if (menu_shown(&view)) {
        int k = menu_elements(&view, out + n);
        im_fixed title = view.menus.box.top;
        for (int i = n, end = n + k; i < end; i++)
            if (i == n || (out[i].box.top >= title && out[i].box.bottom <= view.menus.box.bottom))
                out[n++] = out[i];
    }
    if (question_shown(&view)) {
        int k = question_elements(&view, out + n);
        for (int i = n, end = n + k; i < end; i++)
            if (dialog_view(out[i].box))
                out[n++] = out[i];
    }
    return n;
}
static int dialog_lines(Line *out) {
    static Element e[QUESTION_NODES];
    const Question *q = &view.question;
    int count = question_elements(&view, e), n = 0;
    for (int i = 0; i < count; i++) {
        if (!e[i].size || !dialog_view(e[i].box))
            continue;
        im_fixed line = grown(&view, e[i].size == 20 ? 28 : e[i].size == 12 ? 16 : 20);
        Line l = {.face = e[i].face, .size = grown(&view, e[i].size), .x = e[i].box.left, .ink = e[i].ink};
        im_rect b = e[i].box;
        const char *name = e[i].name;
        if (q->ask.reading && e[i].wrapped && name == q->ask.reading->whole)
            continue;
        if (e[i].button) {
            copy(l.text, name, im_length(name));
            im_fixed w = (im_fixed)((int64_t)width(&l, sizeof l.text, view.scale) * IM_ONE / view.scale);
            l.x = (b.left + b.right - w) / 2;
            l.top = (b.top + b.bottom - line) / 2;
            l.bottom = l.top + line;
            out[n++] = l;
            continue;
        }
        l.top = b.top;
        size_t at = 0;
        if (e[i].face == BOLD) { // and the rest of its paragraph
            at = copy(l.text, name, im_length(name));
            l.last = at;
            l.strong = BOLD;
            l.face = REGULAR;
            l.text[at++] = ' ';
            const Reading *r = q->ask.reading;
            for (int k = 0; k < r->count; k++)
                if (r->lines[k].strong == name) {
                    name = r->lines[k].text;
                    break;
                }
            b.right = q->dialog.layout.content.right;
        }
        bool value = q->ask.reading && e[i].face == SEMIBOLD && e[i].size == 14;
        copy(l.text + at, name, im_length(name));
        if (value) { // against the right side, in one line unless it has two
            im_fixed w = (im_fixed)((int64_t)width(&l, sizeof l.text, view.scale) * IM_ONE / view.scale);
            l.x = b.right - w;
            l.bottom = l.top + line;
            if (w <= b.right - b.left + IM_ONE)
                out[n++] = l;
            continue;
        }
        n += broken(out + n, &l, b.right - b.left + IM_ONE, line, false);
    }
    return n;
}
int lines(Line *out) {
    if (question_shown(&view))
        return dialog_lines(out);
    static Element e[PARTS];
    int n = 0;
    im_rect top = over();
    for (int i = 0; i < view.count + view.key_count; i++) {
        const Element *a = element(&view, i);
        im_rect b = a->caption.right ? a->caption : a->box;
        if ((!a->size && !a->digit_size) || !in_view(b, a->pinned) || (top.right && !apart(b, top)))
            continue;
        Line l = {.face = a->face, .x = b.left, .ink = a->ink, .tabular = !a->owner, .plain = a->owner};
        l.size = a->digit_size ? a->digit_size : grown(&view, a->size);
        l.top = b.top;
        l.bottom = b.bottom;
        l.idle =
            (a->button && !command_enabled(&view, a->button)) || (a->owner && !key_enabled(&view, a->owner));
        for (int k = 0; k < view.count; k++) { // a text of its own on a button
            const Element *on = &view.nodes[k];
            if (on->button && b.left >= on->box.left && b.right <= on->box.right && b.top >= on->box.top &&
                b.bottom <= on->box.bottom)
                l.idle = l.idle || !command_enabled(&view, on->button);
        }
        im_fixed line = grown(&view, a->size == 14 ? 20 : 16);
        if (a->name == view.said || a->name == view.strong) {
            if (a->name == view.strong)
                continue; // it stands before the other
            l.tabular = false;
            size_t at = 0, before = im_length(view.strong);
            if (view.result) {
                at = copy(l.text, view.strong, before);
                if (view.said[0] != ' ')
                    l.text[at++] = ' ';
            }
            size_t end = at + copy(l.text + at, view.said,
                                   im_length(view.said) < 135 - at ? im_length(view.said) : 135 - at);
            l.strong = SEMIBOLD;
            l.last = view.result ? before : view.strong[0] ? end - 1 : 0;
            l.first = view.result || !view.strong[0] ? 0 : end - 2;
            n += broken(out + n, &l, b.right - b.left, line, false);
            continue;
        }
        copy(l.text, a->name, im_length(a->name));
        if (a->name == view.hidden) {
            l.tabular = true;
            int more = broken(out + n, &l, b.right - b.left, line, true);
            for (int k = 0; k < more; k++) {
                im_fixed w = width(&out[n + k], 136, IM_ONE);
                out[n + k].x = (b.left + b.right - w) / 2;
            }
            n += more;
            continue;
        }
        if (a->button == NEW_GAME && a->size)
            l.x += DIP(36);
        out[n++] = l;
    }
    int k = menu_elements(&view, e);
    for (int i = 0; i < k; i++) {
        if (!e[i].size || e[i].box.top < view.menus.box.top || e[i].box.bottom > view.menus.box.bottom)
            continue;
        Line l = {.face = e[i].face, .x = e[i].box.left, .ink = e[i].ink, .size = grown(&view, e[i].size)};
        l.top = e[i].box.top;
        l.bottom = e[i].box.bottom;
        l.idle = e[i].ink == DISABLED;
        copy(l.text, e[i].name, im_length(e[i].name));
        out[n++] = l;
    }
    return n;
}

int grid_lines(Line *out) {
    im_fixed wide = view.grid.right - view.grid.left;
    int n = 0;
    if (view.game->paused || menu_shown(&view) || question_shown(&view))
        return 0;
    for (int i = 0; i < 81; i++) {
        Square c = view.board.cells[i];
        im_rect b = grid_cell(view.grid, i);
        if (c.clash || c.hint || c.tint || !in_view(b, false))
            continue; // a line, a ring or a mark is drawn beside the ink of these
        for (int d = 1; d <= 9; d++) {
            if (c.digit ? c.digit != d : !(c.notes & 1u << d))
                continue;
            im_rect r = c.digit ? b : grid_note(b, d, c);
            Line l = {.text = {(char)('0' + d)}, .plain = true, .ink = c.ink};
            l.face = c.digit            ? (!view.board.contrast ? SEMIBOLD
                                           : c.fixed            ? BOLD
                                                                : REGULAR)
                     : c.bold & 1u << d ? BOLD
                                        : REGULAR;
            l.size = (im_fixed)((int64_t)wide * (c.digit ? 62 : 29) / 1000);
            im_fixed mid = (r.top + r.bottom) / 2;
            l.x = (r.left + r.right - advance(&view.fonts.face[l.face], (uint32_t)('0' + d), l.size, false)) /
                  2;
            l.top = mid - l.size / 2;
            l.bottom = mid + l.size / 2;
            out[n++] = l;
        }
    }
    return n;
}

static int channel(uint32_t c, int k) { return c >> 8 * k & 255; }
static int limit(int n) { return n < 0 ? 0 : n > 255 ? 255 : n; }
static uint32_t cover[1400 * 400];
bool ink(const im_surface *frame, const Line *l, Ink *out) {
    im_fixed scale = view.scale, x = scaled(l->x, scale), size = scaled(l->size, scale);
    int left = x / IM_ONE - 2, right = (x + width(l, sizeof l->text, scale)) / IM_ONE + 3;
    int top = rounded(scaled(l->top, scale)) / IM_ONE, bottom = rounded(scaled(l->bottom, scale)) / IM_ONE;
    left = left < 0 ? 0 : left;
    right = right > frame->width ? frame->width : right;
    top = top < 1 ? 1 : top;
    bottom = bottom > frame->height - 1 ? frame->height - 1 : bottom;
    int w = right - left, h = bottom - top;
    if (w <= 0 || h <= 0 || w > 1400 || h > 400)
        return false;
    out->off = 256;
    im_font_metrics m = im_font_get_metrics(&view.fonts.face[l->face]);
    // The design's own rule: whole pixels above and below the foot, and an odd one over the line.
    im_fixed up = rounded(im_font_scale_units(&view.fonts.face[l->face], m.ascent, size));
    im_fixed low = rounded(im_font_scale_units(&view.fonts.face[l->face], -m.descent, size));
    im_fixed from = scaled(l->top, scale), high = scaled(l->bottom, scale) - from;
    int right_foot = (rounded(from) + (high + up - low) / 2) / IM_ONE;
    int unit = (scale + IM_ONE - 1) / IM_ONE;
    for (int down = -unit; down <= unit; down++) {
        im_surface alone = {.pixels = cover, .width = w, .height = h, .stride = w, .scale = IM_ONE};
        for (int i = 0; i < w * h; i++)
            cover[i] = 0xff000000;
        im_fixed at = x - DIP(left), foot = DIP(right_foot + down - top);
        for (size_t i = 0; l->text[i]; i += utf8_length(l->text + i)) {
            uint32_t c;
            im_utf8_decode(l->text + i, im_length(l->text + i), &c);
            const im_font *f = font_of(l, i);
            im_fixed cell = advance(f, c, size, l->tabular), natural = advance(f, c, size, false);
            if (!im_font_draw_glyph(&alone, view.allocator, f, im_font_glyph_index(f, c),
                                    at + (cell - natural) / 2, foot, size, 0xffffffff))
                return false;
            at += l->plain ? natural : text_step(f, l->text + i, size, l->tabular);
        }
        // The ink where the letter covers a pixel wholly, or as nearly as any does.
        int most = 0, full[3] = {0}, n = 0;
        for (int i = 0; i < w * h; i++)
            most = channel(cover[i], 0) > most ? channel(cover[i], 0) : most;
        if (most < 128)
            return false; // no letters
        int back[3] = {0}, worst = 0;
        for (int pass = 0; pass < 2; pass++) {
            for (int k = 0; k < 3 && pass; k++)
                full[k] = n ? limit((full[k] + n / 2) / n) : 0;
            for (int j = 0; j < h; j++) {
                const uint32_t *seen = frame->pixels + (size_t)(top + j) * frame->stride + left;
                int row[3] = {0}, bare = 0;
                for (int i = 0; i < w; i++)
                    if (!channel(cover[j * w + i], 0)) {
                        bare++;
                        for (int k = 0; k < 3; k++)
                            row[k] += channel(seen[i], k);
                    }
                for (int k = 0; k < 3 && bare; k++)
                    row[k] = (row[k] + bare / 2) / bare;
                if (!bare)
                    continue;
                for (int i = 0; i < w && j == h / 2; i++)
                    if (!channel(cover[j * w + i],
                                 0)) { // not their mean: a neighbour can reach in at the end
                        for (int k = 0; k < 3; k++)
                            back[k] = channel(seen[i], k);
                        break;
                    }
                for (int i = 0; i < w; i++) {
                    int c = channel(cover[j * w + i], 0);
                    if (!pass && c >= most - 4) {
                        n++;
                        for (int k = 0; k < 3; k++)
                            full[k] += row[k] + (channel(seen[i], k) - row[k]) * 255 / c;
                    }
                    for (int k = 0; k < 3 && pass; k++) {
                        int d = channel(seen[i], k) - (row[k] * (255 - c) + full[k] * c) / 255;
                        worst = d > worst ? d : -d > worst ? -d : worst;
                    }
                }
            }
        }
        if (worst < out->off) {
            out->off = worst;
            out->down = down;
            out->back = 0xff000000u | back[2] << 16 | back[1] << 8 | back[0];
            out->ink = 0xff000000u | full[2] << 16 | full[1] << 8 | full[0];
        }
    }
    return true;
}
