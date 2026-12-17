#include <impossible/base.h>
#include "engine.h"
#include "style.h"

int im_main(void) {
    static Typeface fonts;
    if (!typeface_init(&fonts))
        return 1;
    return engine_version();
}
