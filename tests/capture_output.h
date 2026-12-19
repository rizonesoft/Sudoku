#pragma once
#include <impossible/file.h>
#include <impossible/text.h>

/* Publish both files in one rename. A competing destination is never touched. */
static bool capture_output(const char *folder, bool dark, const void *png, size_t size, const im_text *json) {
    im_publish_entry entries[] = {
        {dark ? "playing-dark.png" : "playing-light.png", png, size},
        {"layout.json", json->data, json->length},
    };
    return !json->failed && im_publish_dir(folder, entries, 2) == IM_OK;
}
