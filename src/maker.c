#include "maker.h"

/* Make one puzzle for the stock without holding the lock. The window may take from it meanwhile. */
static MakeStatus refill(Maker *m, int level, Puzzle *out) {
    Stock own = m->stock;
    MakeStatus (*fill)(Stock *, int) = m->fill;
    im_mutex_unlock(&m->lock);
    MakeStatus status = fill(&own, level);
    im_mutex_lock(&m->lock);
    m->stock.next = own.next;
    if (status == MAKE_OK)
        *out = own.slots[level][own.count[level] - 1];
    return status;
}
static void keep(Stock *s, const Puzzle *p) {
    if (s->count[p->level] < 2)
        s->slots[p->level][s->count[p->level]++] = *p;
}
/* stock_take solves and grades the puzzle once more. These were just made here, and the window waits. */
static bool pull(Stock *s, int level, Puzzle *out) {
    if (!s->count[level])
        return false;
    *out = s->slots[level][0];
    s->slots[level][0] = s->slots[level][1];
    s->count[level]--;
    return true;
}
static int wanting(const Maker *m) {
    for (int i = 0; i < LEVELS; i++) {
        int level = (m->first + i) % LEVELS;
        if (m->stock.count[level] < 2)
            return level;
    }
    return -1;
}
static void answer(Maker *m) {
    unsigned number = m->asked;
    Daily wish = m->wish, made = wish;
    int level = wish.puzzle.level;
    MakeStatus status;
    if (wish.selected.day) {
        MakeStatus (*day)(Date, Date, uint32_t, Daily *) = m->day;
        im_mutex_unlock(&m->lock);
        status = day(wish.selected, wish.opened, DEFAULT_WORK.attempts, &made);
        im_mutex_lock(&m->lock);
    } else
        status = pull(&m->stock, level, &made.puzzle) ? MAKE_OK : refill(m, level, &made.puzzle);
    if (number == m->asked) {
        m->made = made;
        m->status = status;
        m->answered = number;
    } else if (status == MAKE_OK && !wish.selected.day)
        keep(&m->stock, &made.puzzle);
}
static void work(void *context) {
    Maker *m = context;
    im_mutex_lock(&m->lock);
    while (!m->stop) {
        int level = wanting(m);
        if (m->asked != m->answered)
            answer(m);
        else if (level < 0)
            im_cond_wait(&m->wake, &m->lock);
        else {
            Puzzle p;
            if (refill(m, level, &p) == MAKE_OK)
                keep(&m->stock, &p);
            else if (m->asked == m->answered && !m->stop) // the next seed, without haste
                im_cond_wait_ms(&m->wake, &m->lock, 200);
        }
    }
    m->stopped = true;
    im_cond_broadcast(&m->wake);
    im_mutex_unlock(&m->lock);
}

bool maker_start(Maker *m, uint32_t seed, int first) {
    if (m->started)
        return true;
    stock_init(&m->stock, seed);
    m->first = first;
    if (!m->fill)
        m->fill = stock_idle;
    if (!m->day)
        m->day = daily_make;
    if (!m->start)
        m->start = im_thread_start;
    im_thread *thread = NULL;
    if (m->start(&thread, work, m) != IM_STATUS_OK)
        return false;
    im_thread_detach(&thread);
    return m->started = true;
}
bool maker_take(Maker *m, int level, Daily *out) {
    *out = (Daily){0};
    im_mutex_lock(&m->lock);
    bool taken = m->started && pull(&m->stock, level, &out->puzzle);
    im_cond_signal(&m->wake);
    im_mutex_unlock(&m->lock);
    return taken;
}
void maker_ask(Maker *m, Daily wish) {
    im_mutex_lock(&m->lock);
    m->wish = wish;
    m->asked++;
    im_cond_signal(&m->wake);
    im_mutex_unlock(&m->lock);
}
MakeStatus maker_answer(Maker *m, Daily *out) {
    im_mutex_lock(&m->lock);
    MakeStatus status = m->asked == m->answered ? m->status : MAKE_EMPTY;
    if (status == MAKE_OK)
        *out = m->made;
    im_mutex_unlock(&m->lock);
    return status;
}
void maker_forget(Maker *m) {
    im_mutex_lock(&m->lock);
    m->asked++;
    m->answered = m->asked;
    m->status = MAKE_EMPTY;
    im_mutex_unlock(&m->lock);
}
void maker_prefer(Maker *m, int level) {
    im_mutex_lock(&m->lock);
    m->first = level;
    im_mutex_unlock(&m->lock);
}
