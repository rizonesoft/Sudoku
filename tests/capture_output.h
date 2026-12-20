#pragma once
#include <impossible/file.h>
#include <impossible/text.h>

/* Publish both files in one rename. A competing destination is never touched. */
static bool capture_output(const char *folder, const char *scene, bool dark, const void *png, size_t size,
                           const im_text *json) {
    im_text name = {0};
    im_add(&name, scene);
    im_add(&name, dark ? "-dark.png" : "-light.png");
    im_publish_entry entries[] = {
        {name.data, png, size},
        {"layout.json", json->data, json->length},
    };
    bool ok = !name.failed && !json->failed && im_publish_dir(folder, entries, 2) == IM_OK;
    im_text_free(&name);
    return ok;
}
