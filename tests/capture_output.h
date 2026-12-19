#pragma once
#include <impossible/file.h>
#include <impossible/text.h>

/* Publish the layout last. Only remove a frame created by this call. */
static bool capture_output(const char *folder, bool dark, const void *png, size_t size, const im_text *json) {
    im_text frame = {0}, path = {0};
    im_add(&frame, folder);
    im_add(&frame, dark ? "\\playing-dark.png" : "\\playing-light.png");
    im_add(&path, folder);
    im_add(&path, "\\layout.json");
    bool ok = !frame.failed && !path.failed && !json->failed && !im_exists(path.data) &&
              im_write(frame.data, png, size, false, "frame") == IM_OK;
    if (ok && im_write(path.data, json->data, json->length, false, "layout") != IM_OK) {
        im_delete(frame.data);
        ok = false;
    }
    im_text_free(&frame);
    im_text_free(&path);
    return ok;
}
