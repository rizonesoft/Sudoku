#include "accessible.h"
#include "flow.h"
#include "place.h"
#include <impossible/appearance.h>
#include <impossible/text.h>
#include <impossible/thread.h>
#include <impossible/uia.h>

enum { OPENING_MS = 300 }; // so long nobody waits for a window
static SaveFile file;
static View view;
static Accessible reader;
static bool failed, icon_ready;
static uint64_t now(void) { return im_clock_monotonic_ns() / 1000000; }
static Flow flow = {.view = &view, .file = &file, .now = now, .own.read = clipboard_text};
/* Publish while the session still owns its window. */
static bool publish(void) {
    if (flow_unopened(&flow) || flow.over)
        return true;
    game_tick(view.game, now());
    SaveResult result = save_publish(&file);
    return result == SAVE_WRITTEN || result == SAVE_QUARANTINED;
}
static void display_failure(im_window *win) {
    failed = true;
    if (flow_unopened(&flow) || !file.dirty || publish())
        im_window_close(win);
}
/* What the window shows: the last picture that was drawn without a fault. */
static Picture drawn;
static int faults; /* pictures in a row that could not be drawn */
static bool retrying;
static uint64_t retry_at;
enum { MOST_FAULTS = 5 };
/* Windows is asked to have those parts drawn that look different now. The SDK has all of the window drawn
   after an event that asks for nothing, so then it is asked for one pixel. When Windows takes less than it
   was asked for, all of it is drawn, and without that the next frame asks again. */
static bool leaving; // the window closes; one that waits for its save first goes on asking
static void ask_for_changes_mode(im_window *win, bool sentinel) {
    if (leaving || retrying)
        return;
    static Picture is;
    im_dirty_list list;
    im_caption_metrics native;
    title_reserve(&view, im_window_caption_metrics(win, &native) ? &native : NULL);
    layout(&view);
    bool all = !menu_step(&view);
    picture_take(&view, &is, win->last_width, win->last_height);
    im_dirty_init(&list, win->last_width, win->last_height);
    picture_changes(&drawn, &is, &list);
    if (!list.count && sentinel)
        im_dirty_add(&list, (im_irect){0, 0, 1, 1});
    for (uint32_t i = 0; i < list.count && !all; i++) {
        im_irect r = list.rects[i];
        all = !im_window_invalidate(win, r.left, r.top, r.right, r.bottom);
    }
    if (all && !im_window_invalidate(win, 0, 0, win->last_width, win->last_height)) {
        drawn.whole = 0;
        if (!im_window_request_frame(win, 50))
            display_failure(win);
    }
}
static void ask_for_changes(im_window *win) { ask_for_changes_mode(win, false); }
/* A closing that would lose changes is asked about in the window. */
static bool request_close(im_window *win) {
    leaving = flow_close(&flow);
    if (leaving)
        return true;
    ask_for_changes(win);
    return false;
}

/* The window grows and shrinks with a message while it has the page's own size, `fitted` high. One that is
   maximised, snapped or sized by hand stays as it is, and so does one the screen has no room for. */
static int fitted, too_tall;
static bool at_page_size, own_size; // now, and when it was last neither maximised nor minimised
static bool maximised;              // now, or before it was minimised

/* The window that is saved for, once it is where it belongs. */
static im_window *housed;
static void keep_place(Preferences *prefs) {
    im_window_placement place;
    if (housed && im_window_get_placement(housed, &place)) {
        place.state = maximised ? IM_WINDOW_MAXIMIZED : IM_WINDOW_NORMAL;
        place_keep(prefs, &place, own_size);
    }
}
static bool known_settings(Preferences *out) {
    if (!flow_unopened(&flow)) {
        *out = file.current.prefs;
        return true;
    }
    return opening_early(&flow.opening, out);
}
/* Put the open window where the file has it, once the title has its height. */
static void house(im_window *win) {
    Preferences prefs;
    im_window_placement place, now_at;
    if (housed || !known_settings(&prefs))
        return;
    if (place_kept(&prefs, 450, view.height, &place) && im_window_get_placement(win, &now_at)) {
        maximised = place.state == IM_WINDOW_MAXIMIZED;
        if (place_own_size(&prefs)) { // its size stays, and only the place changes
            now_at.left = place.left;
            now_at.top = place.top;
            place = now_at;
        }
        own_size = place_own_size(&prefs);
        place.state = IM_WINDOW_NORMAL;
        im_window_set_placement(win, &place); // one that Windows refuses stays where it opened
        if (maximised)
            im_window_set_state(win, IM_WINDOW_MAXIMIZED);
    }
    housed = win;
}

/* How high the page is in a window of its own size, whatever size the window has now. */
static int own_height(void) {
    static View page;
    page = view;
    page.own_size = true;
    layout(&page);
    return page.height;
}

/* What the time has done since the last frame. */
static bool step_on(im_window *win, int width, int height, im_fixed scale) {
    if (!flow_tick(&flow))
        return false;
    uint64_t time = now();
    game_tick(view.game, time);
    view.now_ms = (uint32_t)time;
    im_caption_metrics native;
    title_reserve(&view, im_window_caption_metrics(win, &native) ? &native : NULL);
    return view_step(&view, width, height, scale, im_window_is_active(win));
}
/* After a frame, also one that had nothing to draw: when the next one is due, and what waits for a rest. */
static void rest(im_window *win) {
    uint32_t delay = next_frame(&view), again = flow_delay(&flow);
    if (again && (!delay || again < delay))
        delay = again;
    if (view.height != fitted && view.height != too_tall && at_page_size && (!delay || delay > 16))
        delay = 16; // a message came or went by itself
    if (delay && !im_window_request_frame(win, delay)) {
        display_failure(win);
        return;
    }
    accessible_update(&reader);
    flow_idle(&flow);
}
static bool rect_covered(im_irect r, const im_dirty_list *list) {
    if (r.left < 0)
        r.left = 0;
    if (r.top < 0)
        r.top = 0;
    if (r.right > list->width)
        r.right = list->width;
    if (r.bottom > list->height)
        r.bottom = list->height;
    if (r.right <= r.left || r.bottom <= r.top)
        return true;
    for (uint32_t j = 0; j < list->count; j++) {
        im_irect d = list->rects[j];
        if (r.left >= d.left && r.top >= d.top && r.right <= d.right && r.bottom <= d.bottom)
            return true;
    }
    return false;
}
/* The window keeps its last picture, or is empty when that had another size, and all of it is tried again. A
   program that cannot draw for a second and a half has nothing more to show, and ends as with any failure. */
static void draw_again(im_window *win, im_canvas *canvas, uint32_t bare) {
    if (drawn.width != canvas->width || drawn.height != canvas->height)
        for (size_t i = 0; i < (size_t)canvas->width * canvas->height; i++)
            canvas->pixels[i] = bare;
    drawn = (Picture){.width = canvas->width, .height = canvas->height};
    uint64_t t = now();
    if (retrying && t < retry_at)
        return;
    retrying = true;
    faults++;
    uint32_t delay = 25u << faults;
    retry_at = t + delay;
    if (faults > MOST_FAULTS || !im_window_request_frame(win, delay))
        display_failure(win);
}

static void paint(im_window *win, im_canvas *canvas) {
    if (!icon_ready) {
        uint32_t *pixels = window_icon();
        icon_ready = pixels && im_window_set_icon_rgba(win, pixels, ICON_SIZE, ICON_SIZE);
        im_free(pixels);
        if (!icon_ready) {
            display_failure(win);
            return;
        }
    }
    im_appearance system;
    im_appearance_read_window(win, &system);
    Style style;
    Preferences prefs = {0};
    known_settings(&prefs);
    appearance(&style, &system, prefs.theme);
    im_surface surface = {.pixels = canvas->pixels,
                          .width = canvas->width,
                          .height = canvas->height,
                          .stride = canvas->width,
                          .scale = (im_fixed)(canvas->scale * IM_ONE)};
    view.reduced = system.reduced_animation;
    int dpi = surface.scale * 96 / IM_ONE; // of this frame: the view still has that of the last one
    at_page_size = canvas->width == (450 * dpi + 48) / 96 && canvas->height == (fitted * dpi + 48) / 96;
    if (!at_page_size && canvas->width == (450 * dpi + 48) / 96) {
        // Sized by hand while it had another message, it can have come back to the page's own size.
        int own = own_height();
        at_page_size = canvas->height == (own * dpi + 48) / 96;
        if (at_page_size)
            fitted = own;
    }
    im_window_state_kind state = im_window_get_state(win);
    if (housed && state != IM_WINDOW_MINIMIZED)
        maximised = state == IM_WINDOW_MAXIMIZED;
    if (state == IM_WINDOW_NORMAL)
        own_size = at_page_size;
    view.own_size = at_page_size && view.height != too_tall;
    view.text_scale = system.text_scale_percent;
    im_tooltip_set_text_scale(&view.tip, im_scale_text_size(IM_ONE, system.text_scale_percent));
    im_tooltip_set_reduced_motion(&view.tip, system.reduced_animation);
    bool active = im_window_is_active(win), mica = win->backdrop_active;
    if (!step_on(win, canvas->width, canvas->height, surface.scale)) {
        draw_again(win, canvas, style.colour[BASE]);
        return;
    }
    view_style(&view, &style, active, mica);
    static Picture is;
    picture_take(&view, &is, canvas->width, canvas->height);
    im_dirty_list list, miss;
    im_dirty_init(&list, canvas->width, canvas->height);
    if (canvas->full_redraw)
        im_dirty_add(&list, (im_irect){0, 0, canvas->width, canvas->height});
    else
        for (int i = 0; i < canvas->dirty_count; i++) {
            im_dirty_rect r = canvas->dirty_rects[i];
            im_dirty_add(&list, (im_irect){r.left, r.top, r.right, r.bottom});
        }
    if (list.count && !render_pieces(&view, &surface, &style, active, mica, &list)) {
        draw_again(win, canvas, style.colour[BASE]);
        return;
    }
    faults = 0;
    retrying = false;
    // Commit only what the SDK's supplied dirty regions covered; request follow-up invalidations for the rest.
    im_dirty_init(&miss, canvas->width, canvas->height);
    im_irect full = {0, 0, canvas->width, canvas->height};
    if (drawn.whole != is.whole) {
        if (rect_covered(full, &list))
            drawn = is;
        else {
            drawn.whole = 0;
            im_dirty_add(&miss, full);
        }
    } else {
        for (int i = drawn.count; i < is.count; i++)
            drawn.parts[i] = (Patch){0};
        int n = is.count > drawn.count ? is.count : drawn.count;
        for (int i = 0; i < n; i++) {
            Patch a = i < drawn.count ? drawn.parts[i] : (Patch){0};
            Patch b = i < is.count ? is.parts[i] : (Patch){0};
            if (a.look == b.look && !memcmp(&a.box, &b.box, sizeof a.box))
                continue;
            if (rect_covered(a.box, &list) && rect_covered(b.box, &list))
                drawn.parts[i] = b;
            else {
                im_dirty_add(&miss, a.box);
                im_dirty_add(&miss, b.box);
            }
        }
        int keep = is.count;
        for (int i = is.count; i < drawn.count; i++)
            if (drawn.parts[i].look)
                keep = i + 1;
        drawn.count = keep;
    }
    bool all_miss = false;
    for (uint32_t i = 0; i < miss.count && !all_miss; i++) {
        im_irect r = miss.rects[i];
        all_miss = !im_window_invalidate(win, r.left, r.top, r.right, r.bottom);
    }
    if (all_miss && !im_window_invalidate(win, 0, 0, canvas->width, canvas->height)) {
        drawn.whole = 0;
        if (!im_window_request_frame(win, 50))
            display_failure(win);
        return;
    }
    rest(win);
}
static void follow(im_window *win);
static im_caption_hit caption_hit(const im_window *win, int x, int y, unsigned dpi);
static bool frame_theme(im_window *win);
/* Windows paints no minimised window, and what could not be saved is tried again when it is painted. So while
   it is minimised that is done here, and the timer comes back for the next try. */
static void save_unseen(im_window *win) {
    if (im_window_get_state(win) != IM_WINDOW_MINIMIZED)
        return;
    flow_news(&flow);
    uint32_t again = flow_delay(&flow);
    if (again && !im_window_request_frame(win, again))
        display_failure(win);
}
static void tick(im_window *win) {
    if (!housed) {
        house(win);
        if (housed && !frame_theme(win)) {
            display_failure(win);
            return;
        }
    }
    if (retrying) {
        uint64_t t = now();
        if (t < retry_at) {
            if (!im_window_request_frame(win, (uint32_t)(retry_at - t)))
                display_failure(win);
            return;
        }
        retrying = false;
    }
    if (drawn.whole && !step_on(win, win->last_width, win->last_height, view.scale))
        drawn.whole = 0; // the frame tries it again
    follow(win);
    ask_for_changes(win);
    save_unseen(win);
}
static bool today(Date *day) {
    im_local_date local;
    if (im_clock_local_date(&local) != IM_STATUS_OK)
        return false;
    *day = (Date){local.year, local.month, local.day};
    return true;
}
static Date credit_date(void) {
    Date day;
    bool due = file.current.origin == DAILY_PUZZLE && !file.current.credited;
    return due && today(&day) ? day : (Date){0};
}

static void ask(void) {
    message_clear(&view);
    HintStatus stage = save_hint(&file, &view.hint);
    if (stage == HINT_WRONG) {
        view.check = game_check(view.game);
        message_check(&view);
    } else
        message_hint(&view, stage);
    if (view.hint_cell >= 0)
        view.game->board.selected = view.hint_cell;
}
/* The next of where, why and the digit or notes, and then the change itself. */
static void hint_step(void) {
    HintStatus stage = view.hint.stage;
    if (stage != HINT_PLACE && stage != HINT_REMOVE) {
        stage = hint_next(view.game, &view.hint);
        if (stage == HINT_STALE)
            ask();
        else
            message_hint(&view, stage);
        return;
    }
    HintStatus done = save_apply_hint(&file, &view.hint, now(), credit_date());
    if (done == HINT_STALE)
        ask();
    else {
        if (done == HINT_APPLIED && stage == HINT_PLACE)
            view.notes = false;
        message_hint(&view, done);
        view.best_ms = flow_best(&flow);
        message_result(&view);
    }
}

static void key_action(Command command) {
    if (command < TOOL_UNDO || !key_enabled(&view, command))
        return;
    Game *g = view.game;
    Position *p = &g->board;
    view.feedback = command;
    view.move = UNCHANGED;
    view.check = (Check){0};
    if (command == SAY_NEXT) {
        hint_step();
    } else if (command == TOOL_HINT) {
        ask();
    } else if (command == TOOL_NOTES) {
        view.notes = !view.notes; // what is said stays
    } else if (command < SAY_CLOSE) {
        if (command == TOOL_CHECK || command == CELL || command == LOCK_CELL)
            message_clear(&view);
        if (command == TOOL_CHECK) {
            view.check = game_check(g);
            message_check(&view);
        } else if (command == COLOUR_CELL) {
            view.move = save_edit(&file, COLOUR, 0, now(), credit_date());
        } else if (command == CELL || command == LOCK_CELL) {
            int i = view.target, before = p->selected;
            p->selected = i;
            if (command == LOCK_CELL && !g->clues[i] && !p->grid[i])
                view.move =
                    save_edit_at(&file, i, view.notes ? NOTE : PLACE, view.lock, now(), credit_date());
            if (view.move == BAD_MOVE || view.move == NO_DATE) // refused, so nothing has changed
                p->selected = before;
        } else if (command >= DIGIT_1) {
            view.move =
                save_edit(&file, view.notes ? NOTE : PLACE, command - DIGIT_1 + 1, now(), credit_date());
        } else {
            Action action = command == TOOL_ERASE ? ERASE : command == TOOL_UNDO ? UNDO : REDO;
            view.move = save_edit(&file, action, 0, now(), credit_date());
        }
        if (view.move != UNCHANGED)
            message_clear(&view);
        if (view.move == FULL_WRONG)
            view.check = game_check(g);
        view.best_ms = flow_best(&flow);
        message_move(&view);
    } else if (command == SAY_CLOSE)
        flow_command(&flow, command);
    flow_news(&flow); // before the window takes the height of a page without it
    layout(&view);
}

/* The title bar's buttons and the edge that Windows draws have the theme of the page. */
static bool frame_theme(im_window *win) {
    static const im_window_theme_mode frame[] = {[FOLLOW_WINDOWS] = IM_WINDOW_THEME_AUTO,
                                                 [USE_LIGHT] = IM_WINDOW_THEME_LIGHT,
                                                 [USE_DARK] = IM_WINDOW_THEME_DARK};
    Preferences prefs = {0};
    known_settings(&prefs);
    return im_window_set_theme_mode(win, frame[prefs.theme]);
}
/* What the menus, the row and the questions send. */
static void menu_action(im_window *win, Command command) {
    if (command == FILL_CELLS) {
        view.feedback = command;
        view.move = save_edit(&file, FILL, 0, now(), credit_date());
        if (view.move != UNCHANGED)
            message_clear(&view);
        message_move(&view);
        flow_news(&flow);
    } else if (command == MENU_FAILED || !flow_command(&flow, command) ||
               (command == SETTING && view.setting == SET_THEME && !frame_theme(win)))
        display_failure(win);
    if (command == SETTING && view.setting == SET_THEME)
        drawn.whole = 0; // other colours everywhere
    layout(&view);
    if (flow.over && !im_window_close(win))
        failed = true;
}

/* Our title bar is as high as Windows' text makes it, and Windows moves the window by all of it. */
static bool caption(im_window *win) {
    static int has; // set first, because Windows sends events before the call is back
    int high = title_height(&view) / IM_ONE;
    if (high == has)
        return true;
    has = high;
    return im_window_set_caption(win, high, caption_hit);
}
static void follow(im_window *win) {
    if (housed && !caption(win))
        display_failure(win);
    if (view.height == fitted && too_tall) {
        too_tall = 0; // the next message may come on another screen
        view.own_size = at_page_size;
    }
    if (view.height == fitted || view.height == too_tall || !at_page_size)
        return;
    int before = fitted;
    too_tall = 0;
    fitted = view.height; // Windows sends the new size before the call is back
    if (im_window_set_client_size(win, 450, fitted))
        return;
    fitted = before;
    if (win->last_error == IM_WINDOW_ERR_INVALID_SIZE)
        too_tall = view.height;
    else
        display_failure(win);
}

/* What the pointer is over in a menu, the calendar or a question, and how far that is scrolled. */
static int64_t shown_hover(void) {
    const im_content_dialog *d = &view.question.dialog;
    return menu_shown(&view) ? ((int64_t)view.menus.menu.offset << 16) + (int)view.menus.menu.hover
           : question_shown(&view)
               ? ((int64_t)d->offset << 16) + d->hover * 2 + d->captured + settings_look(&view) * 16
           : view.calendar.open ? view.calendar.hover
                                : -2;
}
static void perform(im_window *win, Command command) {
    // The buttons under the result are the button in the row and the entry of the menu.
    if (command == SAY_NEW)
        command = NEW_GAME;
    if (command == SAY_STATISTICS)
        command = PICK_STATISTICS;
    if (command >= PICK_LEVEL || command == PAUSE || command == NEW_GAME || (view.entering && command))
        menu_action(win, command);
    else if (command >= TOOL_UNDO)
        key_action(command);
}
static bool take(im_window *win, const im_event *e) {
    if (e->kind == IM_KEY_DOWN && (e->mods & IM_MOD_ALT) && e->key == 0x73) { // Alt+F4
        if (!e->key_repeat && request_close(win) && !im_window_close(win))
            failed = true;
        return true;
    }
    int old_cell = view.hovered_cell;
    im_fixed old_offset = view.page.offset;
    Command old_hover = view.hover, old_press = view.pressed;
    bool pending = view.tip.is_pending, open = view.tip.is_open;
    view.now_ms = (uint32_t)now();
    int64_t open_hover = shown_hover();
    Command command;
    flow_event(&flow, e);
    if (e->kind == IM_DPI_CHANGED)
        too_tall = 0;
    if (e->kind == IM_SESSION_END_QUERY)
        return false;
    if (!window_event(&view, e, &command))
        return false;
    if (e->kind == IM_POINTER_MOVE || e->kind == IM_TOUCH_MOVE)
        return old_offset != view.page.offset || open_hover != shown_hover() || old_press != view.pressed ||
               old_cell != view.hovered_cell || old_hover != view.hover || pending != view.tip.is_pending ||
               open != view.tip.is_open;
    // Where the window stands now there may be room for the message.
    if (e->kind == IM_WINDOW_MOVED || e->kind == IM_DISPLAYS_CHANGED) {
        too_tall = 0;
        int before_h = win->height, before_left = view.native_left, before_right = view.native_right;
        im_caption_metrics native;
        title_reserve(&view, im_window_caption_metrics(win, &native) ? &native : NULL);
        follow(win);
        return win->height != before_h || view.native_left != before_left || view.native_right != before_right;
    }
    if (e->kind == IM_DPI_CHANGED)
        too_tall = 0;
    perform(win, command);
    if (e->kind !=
        IM_DPI_CHANGED) // Windows is still moving it to the other scale, and the next frame follows
        follow(win);
    return true;
}

/* What an event has changed is told before the next picture: another program can ask until then. Where the
   pointer is belongs to the picture alone, until a finger or a pen scrolls with it. */
static bool event(im_window *win, const im_event *e) {
    im_fixed menu = view.menus.menu.offset, dialog = view.question.dialog.offset, page = view.page.offset;
    bool taken = take(win, e);
    bool scrolled =
        menu != view.menus.menu.offset || dialog != view.question.dialog.offset || page != view.page.offset;
    if (scrolled || (e->kind != IM_POINTER_MOVE && e->kind != IM_TOUCH_MOVE)) {
        layout(&view);
        accessible_update(&reader);
    }
    if (taken && e->kind != IM_THEME_CHANGED && e->kind != IM_DPI_CHANGED)
        ask_for_changes_mode(win, true);
    save_unseen(win);
    return taken;
}

/* What a screen reader does goes to the window that it reads. */
static im_window *read_window;
static bool read_event(const im_event *e) {
    bool taken = event(read_window, e);
    if (!taken || e->kind == IM_THEME_CHANGED || e->kind == IM_DPI_CHANGED)
        ask_for_changes(read_window);
    return taken;
}
static void read_command(Command command) {
    flow_tick(&flow);
    perform(read_window, command);
    ask_for_changes(read_window);
}
static bool read_focus(im_window *win, im_peer_tree *tree, uint64_t id, void *context) {
    (void)tree;
    bool moved = accessible_focus(context, id);
    ask_for_changes(win);
    return moved;
}
static im_caption_hit caption_hit(const im_window *win, int x, int y, unsigned dpi) {
    (void)win;
    im_title_part part = title_hit(&view, x, y, dpi);
    return part == IM_TITLE_ICON     ? IM_CAPTION_ICON
           : part == IM_TITLE_CLIENT ? IM_CAPTION_CLIENT
                                     : IM_CAPTION_DRAG;
}
/* Windows adds its own title when the window opens. Taking that space for ours makes the
   client taller by it, so the design's size is set again. A screen too small for it keeps
   the opened size. Any other refusal is a failure. */
static bool host_title(im_window *win, bool sized) {
    if (!caption(win))
        return false;
    fitted = view.height;
    if (sized)
        return true;
    if (im_window_set_client_size(win, 450, view.height)) {
        fitted = view.height;
        return true;
    }
    return win->last_error == IM_WINDOW_ERR_INVALID_SIZE;
}
/* When Windows can no longer show the window it closes without asking, so nobody can press Close
   again. Keep trying a save that another program holds, then give up and say so in the exit code. */
static void save_late(void) {
    uint64_t start = now();
    while (file.dirty && save_publish(&file) == SAVE_RETRY && now() - start < 10000)
        im_thread_sleep_ms(100);
}
int im_main(void) {
    int argc;
    char **argv = im_args(&argc);
    if (!argv)
        return 1;
    im_args_free(argv);
    if (argc != 1)
        return 2;
    if (!view_init(&view, &flow.empty))
        return 1;
    if (!accessible_init(&reader, &view, view.allocator))
        return 1;
    reader.send = read_event;
    reader.run = read_command;
    view.menus.today = today;
    file.place = keep_place;
    if (!flow_open(&flow, OPENING_MS))
        return 1;
    im_appearance system; // the first frame has the size that it stays in
    if (im_appearance_read(&system))
        view.text_scale = system.text_scale_percent;
    layout(&view);
    im_window win = {.title = L"Sudoku",
                     .width = 450,
                     .height = view.height,
                     .min_width = LEAST_SIZE,
                     .min_height = LEAST_SIZE,
                     .paint = paint,
                     .event = event,
                     .on_close = request_close,
                     .tick = tick,
                     .backdrop = IM_BACKDROP_MICA};
    Preferences prefs;
    im_window_placement place;
    bool kept = known_settings(&prefs) && place_kept(&prefs, 450, view.height, &place);
    if (kept) {
        place.state = IM_WINDOW_NORMAL; // it is maximised once the title is hosted
        im_window_set_placement(&win, &place);
    }
    bool ran = frame_theme(&win) && im_window_open(&win, true);
    if (ran && !host_title(&win, kept && !place_own_size(&prefs)))
        display_failure(&win);
    else if (ran)
        house(&win);
    if (ran) { // the program is played on without a bridge that Windows does not give
        read_window = &win;
        if (im_uia_attach(&win, &reader.tree))
            im_uia_set_focus_callback(&win, read_focus, &reader);
    }
    ran = ran && im_window_run_loop();
    im_uia_detach(&win);
    accessible_release(&reader);
    housed = NULL;
    bool opened = !flow_unopened(&flow);
    if (opened && !flow.over)
        save_late();
    view_release(&view);
    if (!ran || !win.painted || win.failed || failed)
        return 1;
    if (!opened)
        return flow.step == FLOW_OPENING ? 0 : 1;
    return file.dirty ? 1 : 0;
}
