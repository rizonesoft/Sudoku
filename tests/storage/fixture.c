#include "store_file.h"
#include "../capture_output.h"
#include <impossible/thread.h>
#include <impossible/file_test.h>
#include <impossible/text.h>

static SaveFile file;
static im_file_tx_stage observed;

static void report(SaveResult result) {
    im_file_test_stats stats = im_file_test_get_stats();
    bool first = save_take_notice(&file);
    uint64_t values[] = {result,
                         file.error,
                         file.ready,
                         file.dirty,
                         first,
                         save_take_notice(&file),
                         file.current.seed,
                         file.current.game.hint_used,
                         file.current.game.cursor,
                         file.current.prefs.x,
                         stats.write_calls,
                         stats.flush_calls,
                         stats.replace_calls,
                         stats.read_alloc_calls,
                         stats.collision_retries,
                         stats.abandoned_cleaned,
                         stats.disk_full_partial_bytes,
                         observed};
    im_text t = {0};
    for (unsigned i = 0; i < sizeof values / sizeof values[0]; i++) {
        if (i)
            im_add(&t, " ");
        im_add_number(&t, values[i], 1);
    }
    im_add(&t, "\n");
    if (!t.failed)
        im_print(t.data);
    im_text_free(&t);
}

/* The parent terminates this job while the SDK is still inside the callback. */
static void interrupt_at(im_file_tx_stage stage, const char *target, const char *part, void *context) {
    (void)target;
    (void)part;
    if (stage == *(im_file_tx_stage *)context) {
        observed = stage;
        report(SAVE_RETRY);
        im_thread_sleep_ms(30000);
    }
}

static bool resume(void) {
    char *data = NULL;
    size_t length;
    bool ok = im_read_input(16, &data, &length) == IM_OK;
    im_free(data);
    return ok;
}

int im_main(void) {
    int count = 0;
    char **args = im_args(&count);
    if (!args || count != 5)
        return 1;
    char *folder = NULL;
    im_result root = im_app_data_dir("Sudoku", &folder);
    if (root != IM_OK) {
        // A blocked folder is itself a test case. Verify its parent independently.
        if (im_app_data_dir("SudokuStorageProbe", &folder) != IM_OK)
            return 12;
        size_t size = im_length(folder);
        if (size < sizeof("StorageProbe") - 1)
            return 12;
        folder[size - (sizeof("StorageProbe") - 1)] = 0;
    }
    if (!im_equal(folder, args[4]))
        return 12;
    im_free(folder);
    const char *mode = args[1];
    unsigned seed = args[2][0] - '0';
    int fault = args[3][0] - '0';
    if (seed < 1 || seed > 9 || fault < 0 || fault > IM_FILE_FAULT_DISK_FULL)
        return 2;
    im_file_test_reset();
    if (im_equal(mode, "capture")) {
        im_text json = {0};
        im_add(&json, "layout");
        if (fault == IM_FILE_FAULT_REPLACE)
            im_file_test_fail_next(fault, 0);
        else
            im_file_test_fail_next_output(fault, seed - 1, 0);
        bool ok = capture_output("Sudoku/capture", "playing", true, "frame", 5, &json);
        im_text_free(&json);
        return ok ? 0 : 1;
    }
    if (im_equal(mode, "retry-open"))
        im_file_test_fail_next(fault, 0);
    if (im_equal(mode, "startup")) {
        report(save_startup(&file, seed));
        return 0;
    }
    SaveResult opened = save_open(&file, seed);
    report(opened);
    if (im_equal(mode, "open"))
        return 0;
    if (!file.ready) {
        report(save_publish(&file));
        if (im_equal(mode, "retry-open")) {
            if (!resume())
                return 3;
            report(save_open(&file, seed));
        }
        return 0;
    }
    if (im_equal(mode, "snapshot")) {
        static uint8_t data[SAVE_MAX];
        size_t length;
        if (store_encode(&file.current, data, sizeof data, &length) != STORE_OK ||
            im_write("snapshot", data, length, false, "reader") != IM_OK)
            return 13;
        return 0;
    }
    if (im_equal(mode, "edit-retry")) {
        Game *g = &file.current.game;
        unsigned i = 0;
        while (i < 81 && g->clues[i])
            i++;
        if (i == 81)
            return 14;
        im_file_test_fail_next(fault, 0);
        if (save_edit_at(&file, i, PLACE, g->answer[i], 10, (Date){0}) != CHANGED || !file.dirty)
            return 15;
        report(SAVE_RETRY);
        if (!resume())
            return 16;
        report(save_publish(&file));
        return 0;
    }
    if (im_equal(mode, "play")) {
        Game *g = &file.current.game;
        Hint h;
        if (save_hint(&file, &h) != HINT_WHERE || file.dirty)
            return 4;
        report(SAVE_WRITTEN);
        if (!resume())
            return 5;
        for (int i = 0; i < 81; i++)
            if (!g->clues[i]) {
                g->board.selected = i;
                if (save_edit(&file, PLACE, g->answer[i], 10, (Date){0}) != CHANGED || file.dirty)
                    return 6;
                break;
            }
        report(SAVE_WRITTEN);
        return 0;
    }
    if (im_equal(mode, "undo")) {
        if (save_edit(&file, UNDO, 0, 20, (Date){0}) != CHANGED)
            return 7;
        report(SAVE_WRITTEN);
        return 0;
    }
    if (im_equal(mode, "theme"))
        file.current.prefs.theme = seed;
    file.current.prefs.x = seed;
    file.current.prefs.y = -((int)seed);
    file.current.stats[0] = (Statistics){seed, seed, seed, seed * seed};
    file.current.game.elapsed = seed * 123;
    if (im_equal(mode, "wait") && !resume())
        return 8;
    if (im_equal(mode, "crash") || im_equal(mode, "large")) {
        // Fill the history so the transaction writes a near-capacity save.
        for (unsigned n = 0; n < HISTORY; n++) {
            if (game_edit(&file.current.game, COLOUR, 0, n) != CHANGED)
                return 10;
        }
        report(SAVE_WRITTEN);
        if (!resume())
            return 11;
    }
    im_file_tx_stage boundary = (im_file_tx_stage)fault;
    if (im_equal(mode, "crash"))
        im_file_test_set_observer(interrupt_at, &boundary);
    else
        im_file_test_fail_next(fault, 0);
    SaveResult result = save_publish(&file);
    report(result);
    if (im_equal(mode, "crash"))
        im_thread_sleep_ms(5000);
    if (im_equal(mode, "retry")) {
        if (!resume())
            return 9;
        report(save_publish(&file));
    }
    return 0;
}
