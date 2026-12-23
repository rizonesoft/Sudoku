/* The place of the window, between Windows and the file. */
#pragma once
#include "store.h"
#include <impossible/window.h>

/* Keep where the window is, or was before it was maximised or minimised. A window of the page's own size
   follows the messages, so that is kept in place of its numbers. */
void place_keep(Preferences *p, const im_window_placement *w, bool own_size);
/* Whether the kept size is the page's own. */
bool place_own_size(const Preferences *p);
/* The kept place, for a page of `width` by `height` at 96 DPI. False when there is none that can be used. */
bool place_kept(const Preferences *p, int width, int height, im_window_placement *out);
