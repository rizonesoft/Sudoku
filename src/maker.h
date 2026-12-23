#pragma once
#include "daily.h"
#include <impossible/thread.h>
#include <stdbool.h>

/* One thread makes puzzles: first what is asked for, and otherwise two of each level to have in stock.
   It owns no file and nothing of the window, so the program can end while it works. The caller has one
   request at a time and looks for its answer. Zero-initialise, and never move it once it has started. */
typedef struct {
    im_mutex lock;
    im_cond wake;
    Stock stock;
    int first; // the level played last
    Daily wish, made;
    MakeStatus status;
    unsigned asked, answered;
    bool started, stop, stopped;
    MakeStatus (*fill)(Stock *stock, int level); // stock_idle, or what a test puts here
    im_status (*start)(im_thread **thread, void (*work)(void *), void *context);  // im_thread_start
    MakeStatus (*day)(Date selected, Date opened, uint32_t attempts, Daily *out); // daily_make
} Maker;

/* False when Windows gives no thread. It can be tried again. */
bool maker_start(Maker *m, uint32_t seed, int first);
/* A puzzle of the stock, at once, or false. */
bool maker_take(Maker *m, int level, Daily *out);
/* A day's puzzle when selected is set, or else one of the level. Takes the place of an earlier request. */
void maker_ask(Maker *m, Daily wish);
/* MAKE_EMPTY until the request has its answer. */
MakeStatus maker_answer(Maker *m, Daily *out);
/* The answer of the request is not wanted any more. */
void maker_forget(Maker *m);
void maker_prefer(Maker *m, int level);
