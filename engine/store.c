#include "store.h"
#include "own.h"
#include "game_internal.h"
#include "techniques.h"

static int stats_valid(const Statistics *s) {
    if (s->clean > s->solved)
        return 0;
    if (!s->solved)
        return !s->total_ms && !s->best_ms;
    return s->best_ms <= s->total_ms / s->solved && (s->solved != 1 || s->total_ms == s->best_ms);
}

int store_average(const Statistics *s, uint64_t *ms) {
    if (!s || !ms || !s->solved || !stats_valid(s))
        return 0;
    *ms = s->total_ms / s->solved;
    return 1;
}

static int no_date(Date d) { return !d.year && !d.month && !d.day; }

/* Recover the authoritative answer from the clues, never from a saved answer. */
static int identity(const Save *s, OwnResult *own) {
    if (s->level >= LEVELS || s->origin > DAILY_PUZZLE)
        return 0;
    if (own_check(s->game.clues, DEFAULT_WORK, own) != OWN_READY || own->level != s->level)
        return 0;
    Puzzle p;
    if (s->origin == DAILY_PUZZLE) {
        Daily d;
        if (daily_make(s->selected, s->opened, DEFAULT_WORK.attempts, &d) != MAKE_OK ||
            d.puzzle.seed != s->seed || d.puzzle.level != s->level)
            return 0;
        p = d.puzzle;
    } else if (!no_date(s->selected) || !no_date(s->opened))
        return 0;
    if (s->origin == OWN_PUZZLE)
        return !s->seed;
    if (s->origin == GENERATED && make(s->seed, s->level, DEFAULT_WORK, &p) != MAKE_OK)
        return 0;
    for (int i = 0; i < 81; i++)
        if (p.grid[i] != s->game.clues[i])
            return 0;
    return 1;
}

void store_reset_stats(Save *s) {
    if (!s)
        return;
    for (int i = 0; i < LEVELS; i++)
        s->stats[i] = (Statistics){0};
    s->streak = (Streak){0};
}

int store_restart(Save *s, int confirmed) {
    if (!s || confirmed != 1)
        return 0;
    uint8_t auto_check = s->game.auto_check;
    if (game_init(&s->game, s->game.clues) != SOLVE_UNIQUE)
        return 0;
    s->game.auto_check = auto_check;
    while (s->game.board.selected < 80 && s->game.clues[s->game.board.selected])
        s->game.board.selected++;
    s->credited = 0;
    return 1;
}

static int same_date(Date a, Date b) {
    return a.year == b.year && a.month == b.month && a.day == b.day;
}
static int proved(const Save *s, const Proof *p) {
    if (!p || !p->known || s->origin != p->origin || s->level != p->level || s->seed != p->seed ||
        !same_date(s->opened, p->opened) || !same_date(s->selected, p->selected))
        return 0;
    for (int i = 0; i < 81; i++)
        if (s->game.clues[i] != p->clues[i])
            return 0;
    return 1;
}
static void remember(const Save *s, const uint8_t answer[81], Proof *p) {
    *p = (Proof){s->selected, s->opened, s->seed, s->origin, s->level, 1, {0}, {0}};
    for (int i = 0; i < 81; i++) {
        p->clues[i] = s->game.clues[i];
        p->answer[i] = answer[i];
    }
}
/* The answer of this puzzle, from its proof or by making it again. */
static int solution(const Save *s, const Proof *p, uint8_t answer[81]) {
    OwnResult own;
    int known = proved(s, p);
    if (!known && !identity(s, &own))
        return 0;
    for (int i = 0; i < 81; i++)
        answer[i] = known ? p->answer[i] : own.solution[i];
    return 1;
}

int store_begin(Save *s, Origin origin, const Daily *made, Proof *proof) {
    if (!s || !made || !proof || (unsigned)made->puzzle.level >= LEVELS || (unsigned)origin > DAILY_PUZZLE)
        return 0;
    unsigned auto_check = s->game.auto_check;
    uint8_t clues[81];
    for (int i = 0; i < 81; i++)
        clues[i] = made->puzzle.grid[i];
    if (game_init(&s->game, clues) != SOLVE_UNIQUE)
        return 0;
    s->game.auto_check = auto_check;
    while (s->game.board.selected < 80 && clues[s->game.board.selected])
        s->game.board.selected++;
    s->origin = origin;
    s->level = made->puzzle.level;
    s->seed = made->puzzle.seed;
    s->selected = made->selected;
    s->opened = made->opened;
    s->credited = 0;
    remember(s, s->game.answer, proof);
    return 1;
}

Credit store_credit(Save *s, const Proof *proof, Date today) {
    if (!s || s->level >= LEVELS || s->credited > 1 || s->game.hint_used > 1)
        return CREDIT_INVALID;
    if (!s->game.board.solved || s->credited)
        return NO_CREDIT;
    uint8_t answer[81];
    if (!solution(s, proof, answer))
        return CREDIT_INVALID;
    for (int i = 0; i < 81; i++)
        if (s->game.board.grid[i] != answer[i])
            return CREDIT_INVALID;
    Statistics *stats = &s->stats[s->level];
    uint64_t ms = s->game.elapsed;
    if (!stats_valid(stats) || stats->solved == UINT64_MAX || ms > UINT64_MAX - stats->total_ms)
        return CREDIT_INVALID;
    if (s->origin == DAILY_PUZZLE) {
        Daily d = {s->selected, s->opened, {s->seed, s->level, {0}}};
        Credit day = daily_credit(&d, today, &s->streak);
        if (day < NO_CREDIT)
            return day;
    }
    if (!stats->solved || ms < stats->best_ms)
        stats->best_ms = ms;
    stats->solved++;
    stats->clean += !s->game.hint_used;
    stats->total_ms += ms;
    s->credited = 1;
    return CREDITED;
}

static int valid_position(const Game *g, const Position *p, const uint8_t answer[81]) {
    if (p->selected >= 81)
        return 0;
    int solved = 1;
    for (int i = 0; i < 81; i++) {
        if (p->grid[i] > 9 || p->colour[i] > 3 || (p->notes[i] & ~1022u) || (p->excluded[i] & ~1022u) ||
            (p->notes[i] && p->grid[i]) || (g->clues[i] && p->grid[i] != g->clues[i]) ||
            (p->excluded[i] && (!g->hint_used || g->clues[i] || (p->excluded[i] & (1u << answer[i])))))
            return 0;
        if (p->grid[i] != answer[i])
            solved = 0;
    }
    return p->solved == solved;
}

static int extensions(const Save *s) {
    if (s->extra_size > SAVE_EXTENSIONS)
        return 0;
    for (uint32_t at = 0; at < s->extra_size;) {
        if (s->extra_size - at < 4)
            return 0;
        unsigned size = s->extra[at + 2] + 256u * s->extra[at + 3];
        at += 4;
        if (size > s->extra_size - at)
            return 0;
        at += size;
    }
    return 1;
}

static int transition(const Game *g, const Position *a, const Position *b, const uint8_t answer[81]) {
    int added = 0;
    for (int i = 0; i < 81; i++)
        if (b->excluded[i] & ~a->excluded[i])
            added = 1;
    if (!added)
        return game_transition(g, a, b);
    Logic logic;
    Step p;
    if (logic_init(&logic, a->grid) != READY)
        return 0;
    for (int i = 0; i < 81; i++) {
        if (a->grid[i] && a->grid[i] != answer[i])
            return 0;
        logic.mask[i] &= ~a->excluded[i];
    }
    if (logic_next(&logic, &p, CHAIN_BUDGET) != DEDUCTION || p.kind <= HIDDEN_SINGLE)
        return 0;
    for (int i = 0; i < 81; i++) {
        unsigned mask = i == p.target ? p.action : 0;
        if (a->grid[i] != b->grid[i] || a->colour[i] != b->colour[i] ||
            (a->excluded[i] | mask) != b->excluded[i] || (a->notes[i] & ~mask) != b->notes[i])
            return 0;
    }
    return 1;
}

static int preferences(const Preferences *p) {
    return p->theme <= 2 && p->clashes <= 1 && p->same <= 1 && p->peers <= 1 && p->remaining <= 1 &&
           p->timer <= 1 && p->height <= 65535 && p->width <= 65535 && !p->height == !p->width;
}

static int valid(const Save *s, const Proof *proof, uint8_t answer[81]) {
    const Game *g = &s->game;
    if ((g->board.solved && !s->credited) || g->truncated > 1 || (g->truncated && !g->used) ||
        g->head >= HISTORY || g->cursor > g->used || g->used > HISTORY || g->hint_used > 1 ||
        g->auto_check > 1 || s->credited > 1 || !preferences(&s->prefs) || s->streak.last > 3652059 || s->streak.count > s->streak.last ||
        !!s->streak.count != !!s->streak.last || !extensions(s))
        return 0;
    for (int i = 0; i < LEVELS; i++)
        if (!stats_valid(&s->stats[i]))
            return 0;
    return solution(s, proof, answer) && valid_position(g, &g->board, answer);
}

static int history_valid(const Game *g) {
    const Position *previous = 0;
    for (unsigned i = 0; i <= g->used; i++) {
        unsigned index = i - (i > g->cursor);
        const Position *p = i == g->cursor ? &g->board : &g->history[(g->head + index) % HISTORY];
        if (!valid_position(g, p, g->answer))
            return 0;
        if (!previous && !g->truncated) {
            for (int j = 0; j < 81; j++)
                if (p->excluded[j] || p->grid[j] != g->clues[j] || p->colour[j] || p->notes[j])
                    return 0;
        }
        if (previous && !transition(g, previous, p, g->answer))
            return 0;
        previous = p;
    }
    return 1;
}

/* V1 wire order is explicit little endian, with no ABI padding. The fixed
   envelope covers magic, major, minor, reserved, total length and CRC32.
   Compatible extensions follow the active history as 16-bit tag/length pairs. */
static uint32_t checksum(const uint8_t *data, size_t length) {
    uint32_t crc = UINT32_MAX;
    for (size_t i = 0; i < length; i++) {
        if (i >= 12 && i < 16)
            continue;
        crc ^= data[i];
        for (int k = 0; k < 8; k++)
            crc = (crc >> 1) ^ ((crc & 1) ? 0xedb88320u : 0);
    }
    return ~crc;
}

StoreStatus store_header(const uint8_t *data, size_t length) {
    if (!data)
        return STORE_INVALID;
    if (length < 4 || data[0] != 'S' || data[1] != 'D' || data[2] != 'K' || data[3] != 'U')
        return STORE_DAMAGED;
    if (length >= 5 && data[4] > 1)
        return STORE_FUTURE;
    if (length < SAVE_HEADER || data[4] != 1 || data[6] || data[7])
        return STORE_DAMAGED;
    return STORE_OK;
}

typedef struct {
    const uint8_t *in;
    uint8_t *out;
    size_t at, end;
    int failed;
} Stream;
static uint64_t field(Stream *s, unsigned width, uint64_t value) {
    if (s->failed || width > s->end - s->at) {
        s->failed = 1;
        return 0;
    }
    uint64_t got = 0;
    for (unsigned i = 0; i < width; i++) {
        if (s->in)
            got |= (uint64_t)s->in[s->at++] << (i * 8);
        else if (s->out)
            s->out[s->at++] = (uint8_t)(value >> (8 * i));
        else
            s->failed = 1;
    }
    return got;
}

/* One field list for both directions. Never read an uninitialised output. */
#define FIELD(n, x)                                                                                          \
    do {                                                                                                     \
        if (io->in)                                                                                          \
            dst->x = field(io, n, 0);                                                                        \
        else                                                                                                 \
            field(io, n, src->x);                                                                            \
    } while (0)

static void position(Stream *io, const Position *src, Position *dst) {
    FIELD(1, selected);
    FIELD(1, solved);
    for (int i = 0; i < 81; i++) {
        FIELD(1, grid[i]);
        FIELD(1, colour[i]);
        FIELD(2, notes[i]);
        FIELD(2, excluded[i]);
    }
}

static void payload(Stream *io, const Save *src, Save *dst) {
    FIELD(1, origin);
    FIELD(1, level);
    FIELD(1, credited);
    FIELD(4, seed);
    FIELD(2, selected.year);
    FIELD(1, selected.month);
    FIELD(1, selected.day);
    FIELD(2, opened.year);
    FIELD(1, opened.month);
    FIELD(1, opened.day);
    FIELD(4, streak.last);
    FIELD(4, streak.count);
    FIELD(1, prefs.theme);
    FIELD(1, prefs.clashes);
    FIELD(1, prefs.same);
    FIELD(1, prefs.peers);
    FIELD(1, prefs.remaining);
    FIELD(1, prefs.timer);
    FIELD(4, prefs.x);
    FIELD(4, prefs.y);
    FIELD(4, prefs.width);
    FIELD(4, prefs.height);
    for (int i = 0; i < LEVELS; i++) {
        FIELD(8, stats[i].solved);
        FIELD(8, stats[i].clean);
        FIELD(8, stats[i].best_ms);
        FIELD(8, stats[i].total_ms);
    }
    FIELD(8, game.elapsed);
    FIELD(1, game.auto_check);
    FIELD(1, game.hint_used);
    for (int i = 0; i < 81; i++)
        FIELD(1, game.clues[i]);
    FIELD(2, game.cursor);
    /* A branch after wrap can retain fewer than HISTORY moves. Distinguish
       its oldest snapshot from the initial puzzle even after a reload. */
    if (io->in) {
        unsigned count = field(io, 2, 0);
        dst->game.truncated = count >> 15;
        dst->game.used = count & 0x7fff;
    } else
        field(io, 2, src->game.used | ((unsigned)src->game.truncated << 15));
    const Save *current = io->in ? dst : src;
    unsigned used = current->game.used;
    if (used > HISTORY || io->failed) {
        io->failed = 1;
        return;
    }
    position(io, io->in ? 0 : &src->game.board, io->in ? &dst->game.board : 0);
    for (unsigned i = 0; i < used; i++)
        position(io, io->in ? 0 : &src->game.history[(src->game.head + i) % HISTORY],
                 io->in ? &dst->game.history[i] : 0);
    if (io->in)
        dst->extra_size = io->end - io->at;
    if (current->extra_size > SAVE_EXTENSIONS) {
        io->failed = 1;
        return;
    }
    for (unsigned i = 0; i < current->extra_size; i++)
        FIELD(1, extra[i]);
}
#undef FIELD

StoreStatus store_encode(const Save *s, uint8_t *data, size_t capacity, size_t *length) {
    return store_encode_proved(s, 0, data, capacity, length);
}

StoreStatus store_encode_proved(const Save *s, const Proof *proof, uint8_t *data, size_t capacity,
                                size_t *length) {
    uint8_t answer[81];
    if (!s || !data || !length || !valid(s, proof, answer))
        return STORE_INVALID;
    for (int i = 0; i < 81; i++)
        if (s->game.answer[i] != answer[i])
            return STORE_INVALID;
    if (!history_valid(&s->game))
        return STORE_INVALID;
    if (capacity < SAVE_HEADER)
        return STORE_SHORT;
    Stream io = {0, data, SAVE_HEADER, capacity, 0};
    payload(&io, s, 0);
    if (io.failed)
        return STORE_SHORT;
    *length = io.at;
    io.at = 0;
    field(&io, 4, 0x554b4453u);
    field(&io, 4, 1u + 256u * s->minor);
    field(&io, 4, *length);
    field(&io, 4, checksum(data, *length));
    return STORE_OK;
}

StoreStatus store_parse(const uint8_t *data, size_t length, Save *scratch) {
    StoreStatus status = store_header(data, length);
    if (status != STORE_OK)
        return status;
    Stream io = {data, 0, 8, length, 0};
    if (length > SAVE_MAX || field(&io, 4, 0) != length || field(&io, 4, 0) != checksum(data, length))
        return STORE_DAMAGED;
    scratch->minor = data[5];
    scratch->game.head = 0;
    payload(&io, 0, scratch);
    return io.failed ? STORE_DAMAGED : STORE_OK;
}

int store_preferences(const uint8_t *data, size_t length, Save *scratch, Preferences *out) {
    if (!scratch || !out || store_parse(data, length, scratch) != STORE_OK || !preferences(&scratch->prefs))
        return 0;
    *out = scratch->prefs;
    return 1;
}

StoreStatus store_decode(const uint8_t *data, size_t length, Proof proofs[2], Save *out, Save *scratch) {
    if (!proofs || !out || !scratch || out == scratch)
        return STORE_INVALID;
    StoreStatus status = store_parse(data, length, scratch);
    if (status != STORE_OK)
        return status;
    uint8_t answer[81];
    const Proof *proof = &proofs[!proved(scratch, &proofs[0])];
    if (!valid(scratch, proof, answer))
        return STORE_DAMAGED;
    for (int i = 0; i < 81; i++)
        scratch->game.answer[i] = answer[i];
    if (!history_valid(&scratch->game))
        return STORE_DAMAGED;
    scratch->game.started = scratch->game.paused = 0;
    scratch->game.last = 0;
    if (!proved(scratch, proof))
        remember(scratch, answer, &proofs[1]);
    *out = *scratch;
    return STORE_OK;
}
