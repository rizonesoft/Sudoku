#include "style.h"

static const uint8_t light[] = {
#embed "../assets/fonts/SeleniumUI-Light.ttf"
};
static const uint8_t regular[] = {
#embed "../assets/fonts/SeleniumUI-Regular.ttf"
};
static const uint8_t semibold[] = {
#embed "../assets/fonts/SeleniumUI-Semibold.ttf"
};
static const uint8_t bold[] = {
#embed "../assets/fonts/SeleniumUI-Bold.ttf"
};

const TextStyle small = {REGULAR, 12, 16}, body = {REGULAR, 14, 20}, heading = {SEMIBOLD, 18, 24},
                dialog_heading = {SEMIBOLD, 20, 28};

bool typeface_init(Typeface *fonts) {
    return im_font_init(&fonts->face[LIGHT_FACE], light, sizeof light) &&
           im_font_init(&fonts->face[REGULAR], regular, sizeof regular) &&
           im_font_init(&fonts->face[SEMIBOLD], semibold, sizeof semibold) &&
           im_font_init(&fonts->face[BOLD], bold, sizeof bold);
}

im_fixed advance(const im_font *font, uint32_t codepoint, im_fixed size, bool tabular) {
    uint32_t first = codepoint, last = codepoint;
    if (tabular && codepoint >= '0' && codepoint <= '9') {
        first = '0';
        last = '9';
    }
    unsigned widest = 0;
    for (uint32_t c = first;; ++c) {
        im_glyph_metrics m;
        uint16_t glyph = im_font_glyph_index(font, c);
        if (!glyph || !im_font_glyph_metrics(font, glyph, &m))
            return 0;
        if (m.advance_width > widest)
            widest = m.advance_width;
        if (c == last)
            break;
    }
    return im_font_scale_units(font, widest, size);
}
