/* What a screen reader says by itself: each thing once, when it happens, in one sentence. The page now is
   held against the page of the last time, so nothing that changes it has to think of this. */
#include "accessible.h"
#include <impossible/text.h>

static void say(Accessible *a, const char *text) {
    size_t n = im_length(a->told), more = im_length(text);
    if (n + more < TOLD)
        memcpy(a->told + n, text, more + 1);
}
static void sentence(Accessible *a, const char *text) {
    if (a->told[0])
        say(a, " ");
    say(a, text);
}
static void number(Accessible *a, int n) {
    char text[16];
    clock_number(text, (uint64_t)n, 1);
    say(a, text);
}
static void place(Accessible *a, int i) {
    say(a, "row ");
    number(a, i / 9 + 1);
    say(a, ", column ");
    number(a, i % 9 + 1);
}

static bool differs(const Position *a, const Position *b, int i) {
    return a->grid[i] != b->grid[i] || a->notes[i] != b->notes[i] || a->colour[i] != b->colour[i];
}
/* What became of a square: its digit, its notes, its colour or nothing. */
static void square(Accessible *a, int i, bool here) {
    static const char *const colours[] = {"no colour", "orange", "green", "violet"};
    const Position *was = &a->heard.board, *is = &a->view->game->board;
    if (a->told[0])
        say(a, " ");
    if (!here) {
        say(a, "Row ");
        number(a, i / 9 + 1);
        say(a, ", column ");
        number(a, i % 9 + 1);
        say(a, ", ");
    }
    if (is->grid[i] && is->grid[i] != was->grid[i]) {
        number(a, is->grid[i]);
        int other = grid_clash(a->view, i);
        if (other >= 0) {
            say(a, ", clashes with ");
            place(a, other);
        }
    } else if (is->grid[i] == was->grid[i] && is->notes[i] == was->notes[i])
        say(a, colours[is->colour[i] & 3]);
    else if (is->notes[i]) {
        const char *between = "notes ";
        for (int d = 1; d <= 9; d++)
            if (is->notes[i] & (1u << d)) {
                say(a, between);
                number(a, d);
                between = ", ";
            }
    } else
        say(a, "empty");
    say(a, ".");
}
/* A focus that has just come to a square has its name read, so only another one is told of. */
static void squares(Accessible *a, bool moved) {
    const Position *was = &a->heard.board, *is = &a->view->game->board;
    int count = 0, first = 0, digits = 0, digit = 0;
    for (int i = 80; i >= 0; i--)
        if (differs(was, is, i)) {
            count++;
            first = i;
            if (is->grid[i] != was->grid[i]) {
                digits++;
                digit = i;
            }
        }
    if (!count)
        return;
    int chosen = is->selected;
    bool here = !a->view->focus && !moved;
    if (digits == 1) { // the notes that a digit takes from other squares are its result
        if (digit != chosen || !moved || grid_clash(a->view, digit) >= 0)
            square(a, digit, digit == chosen && here);
    } else if (count == 1) {
        if (first != chosen || !moved)
            square(a, first, first == chosen && here);
    } else if (!digits && !(was->solved != is->solved))
        sentence(a, "The notes have changed.");
    else {
        sentence(a, a->view->left);
        say(a, ".");
    }
}
const char *accessible_news(Accessible *a, bool moved) {
    View *v = a->view;
    Heard *h = &a->heard;
    const Question *q = &v->question;
    a->told[0] = 0;
    bool question = question_shown(v), unopened = v->title == LEVELS + 2;
    bool other = memcmp(h->clues, v->game->clues, sizeof h->clues) && !v->entering;
    if (question && (!h->question || !a->listening || h->opening != q->opening || h->text != q->ask.text ||
                     h->warning != q->ask.warning || h->warned != q->warned)) {
        // Its name is read when the focus comes to it, unless the focus was in one before.
        if (h->question && h->opening != q->opening)
            sentence(a, q->ask.title);
        if (q->ask.text && (!h->question || h->opening != q->opening || h->text != q->ask.text))
            sentence(a, q->ask.text);
        if (q->ask.warning)
            sentence(a, q->ask.warning);
    }
    if (a->listening && !unopened && !h->unopened) {
        if (other && !v->entering && !h->entering) {
            sentence(a, "New puzzle, ");
            say(a, level_names[v->title]);
            say(a, ".");
        } else if (!other && h->entering == v->entering)
            squares(a, moved);
        if (h->lock != v->lock && (int)v->focus != DIGIT_1 + (v->lock ? v->lock : h->lock) - 1) {
            if (a->told[0])
                say(a, " ");
            number(a, v->lock ? v->lock : h->lock);
            say(a, v->lock ? " locked. Choose squares to place it." : " no longer locked.");
        }
        if (h->notes != v->notes && v->focus != TOOL_NOTES)
            sentence(a, v->notes ? "Notes on." : "Notes off.");
        if (h->paused != v->game->paused)
            sentence(a, v->game->paused ? v->hidden : "The puzzle goes on.");
    }
    if (message_shown(v) && (!a->listening || h->said != v->times_said)) {
        if (v->result)
            sentence(a, v->strong);
        if (v->hint_cell >= 0 && v->hint.stage == HINT_WHERE && !moved) {
            sentence(a, "Row ");
            number(a, v->hint_cell / 9 + 1);
            say(a, ", column ");
            number(a, v->hint_cell % 9 + 1);
            say(a, ".");
        }
        if (!v->result || !im_equal(v->said, " "))
            sentence(a, v->said);
    }
    *h = (Heard){.board = v->game->board,
                 .title = v->title,
                 .lock = v->lock,
                 .said = v->times_said,
                 .notes = v->notes,
                 .paused = v->game->paused,
                 .entering = v->entering,
                 .question = question,
                 .unopened = unopened,
                 .opening = q->opening,
                 .text = q->ask.text,
                 .warning = q->ask.warning,
                 .warned = q->warned};
    memcpy(h->clues, v->game->clues, sizeof h->clues);
    a->listening = true;
    return a->told;
}
