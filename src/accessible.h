/* The page as a screen reader has it: one list of what is there, kept as peers of the SDK, and what is said
   without being asked. */
#pragma once
#include "window.h"
#include <peer.h>

enum { PARTS = 220, WORDS = 16384, TOLD = HINT_TEXT + 512 };
/* What an element stands for. A key is never used again for something else. */
typedef uint64_t PartKey;
typedef struct {
    PartKey key;
    int parent; /* its place in the list, or -1 */
    im_peer_role role;
    const char *name, *value, *help, *shortcut;
    im_rect box;
    uint32_t states, patterns;
    bool on, open, selected, fixed; /* a toggle, a menu, a choice, and a value that cannot be set */
    int row, column;
} Part;
typedef struct {
    Part parts[PARTS];
    im_peer_id ids[PARTS];
    int count, focus; /* the part that has the page's focus, or -1 */
    char words[WORDS];
    size_t used;
    bool full; /* something had no room */
} Page;
typedef struct {
    Position board;
    uint8_t clues[81];
    int title, lock;
    unsigned said, opening;
    bool notes, paused, entering, question, unopened;
    const char *text, *warning;
    unsigned warned;
} Heard;
typedef struct Accessible {
    View *view;
    bool (*send)(const im_event *); /* an event as the window gets it */
    void (*run)(Command);           /* a command of the page */
    im_allocator allocator;
    im_peer_tree tree;
    bool made, busy;   /* the tree is there, and an update is under way */
    bool pressing;     /* the keys of one action are on their way */
    im_peer_id acting; /* the bridge tells of this one's change itself */
    im_peer_property telling;
    Page pages[2];
    int now;
    unsigned puzzle; /* the number of the one shown */
    Heard heard;
    bool listening; /* `heard` is of a page that was there */
    char told[TOLD];
} Accessible;

bool accessible_init(Accessible *a, View *view, im_allocator allocator);
/* Bring the peers to what the page is now. Without memory there are none until the next time. */
void accessible_update(Accessible *a);
/* The page's focus goes to an element. False when it cannot. */
bool accessible_focus(Accessible *a, im_peer_id id);
void accessible_release(Accessible *a);
/* Write the list of the page into the unused half and return it. */
const Page *accessible_page(Accessible *a);
/* One sentence for all that has happened since the last time, or "". */
const char *accessible_news(Accessible *a, bool moved);
