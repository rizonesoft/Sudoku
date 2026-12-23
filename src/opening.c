#include "opening.h"

static void early(void *context, const Preferences *p) {
    Opening *o = context;
    im_mutex_lock(&o->lock);
    o->early = *p;
    o->known = true;
    im_mutex_unlock(&o->lock);
}
static bool moves(void *context) {
    Opening *o = context;
    im_mutex_lock(&o->lock);
    bool may = o->moving = !o->stopped;
    im_mutex_unlock(&o->lock);
    return may;
}
static void work(void *context) {
    Opening *o = context;
    SaveResult result = o->read(o->file, o->seed);
    im_mutex_lock(&o->lock);
    o->result = result;
    o->finished = true;
    im_cond_broadcast(&o->told);
    im_mutex_unlock(&o->lock);
}
void opening_begin(Opening *o, SaveFile *file, uint32_t seed) {
    o->file = file;
    o->seed = seed;
    o->finished = o->moving = false;
    if (!o->read)
        o->read = save_startup;
    if (!o->start)
        o->start = im_thread_start;
    file->early = early;
    file->moves = moves;
    file->context = o;
    im_thread *thread = NULL;
    if (o->start(&thread, work, o) == IM_STATUS_OK)
        im_thread_detach(&thread);
    else
        work(o);
}
bool opening_done(Opening *o, uint32_t wait_ms, SaveResult *result) {
    int64_t start = im_clock_monotonic_ns();
    im_mutex_lock(&o->lock);
    while (!o->finished) {
        int64_t gone = (im_clock_monotonic_ns() - start) / 1000000;
        if (gone >= wait_ms)
            break;
        im_cond_wait_ms(&o->told, &o->lock, wait_ms - (uint32_t)gone);
    }
    bool finished = o->finished;
    *result = o->result;
    im_mutex_unlock(&o->lock);
    return finished;
}
bool opening_stop(Opening *o) {
    im_mutex_lock(&o->lock);
    bool stopped = o->stopped = !o->moving;
    im_mutex_unlock(&o->lock);
    return stopped;
}
bool opening_early(Opening *o, Preferences *out) {
    im_mutex_lock(&o->lock);
    bool known = o->known;
    if (known)
        *out = o->early;
    im_mutex_unlock(&o->lock);
    return known;
}
