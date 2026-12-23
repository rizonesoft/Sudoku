/* What src/own_view.c gets from the real clipboard, for tests/native_input.py on a computer that is nobody's.
 */
#include "own_view.h"
#include <impossible/text.h>

int im_main(void) {
    static char text[OWN_MAX_TEXT + 1];
    uint8_t cells[81];
    size_t length = 0;
    im_clipboard_error error = clipboard_text(text, &length);
    im_text line = {0};
    im_add(&line, im_clipboard_error_name(error));
    im_add(&line, " ");
    im_add_number(&line, length, 1);
    im_add(&line, " ");
    im_add_number(&line, error == IM_CLIPBOARD_OK ? own_parse(text, length, cells) : 0, 1);
    im_add(&line, "\n");
    bool printed = im_print(line.data);
    im_text_free(&line);
    return printed ? 0 : 1;
}
