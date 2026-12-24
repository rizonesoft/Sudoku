#include "style.h"

static const struct {
    uint32_t dark, light;
} fixed[] = {[DIALOG_TOP] = {0x0dffffff, 0xffffffff}, [FLYOUT] = {0xf72b323c, 0xfaf9fbfd},
             [FRAME] = {0x804a545f, 0x4d1c3a5c},      [CYAN] = {0xff6be4fb, 0xff006a86},
             [ORANGE] = {0xffffa95c, 0xffb64d00},     [KEY] = {0x14ffffff, 0xe6ffffff},
             [KEY2] = {0x0bffffff, 0x8cffffff},       [HOT] = {0x1cffffff, 0x66ffffff},
             [LINE] = {0x17ffffff, 0x170b2540},       [SQUARE] = {0xff222d3a, 0xffffffff},
             [GRID_LINE] = {0x1fffffff, 0xffcfdce8},  [BLOCK] = {0xff8ba7c3, 0xff7c96b1},
             [PEER] = {0xff2c4453, 0xffdcebf8},       [MATCH] = {0xff3d697b, 0xffafd8f7},
             [PICK] = {0xff70def9, 0xff0f64bd},       [WARN] = {0xffff9b96, 0xffb3221c}};

static const enum im_brush_id resources[] = {
    IM_BRUSH_TextFillColorPrimary,           IM_BRUSH_TextFillColorSecondary,
    IM_BRUSH_TextFillColorTertiary,          IM_BRUSH_TextFillColorDisabled,
    IM_BRUSH_SubtleFillColorSecondary,       IM_BRUSH_SubtleFillColorTertiary,
    IM_BRUSH_ControlFillColorDefault,        IM_BRUSH_ControlFillColorSecondary,
    IM_BRUSH_ControlFillColorTertiary,       IM_BRUSH_ControlStrokeColorDefault,
    IM_BRUSH_ControlStrokeColorSecondary,    IM_BRUSH_ControlStrongStrokeColorDefault,
    IM_BRUSH_ControlAltFillColorSecondary,   IM_BRUSH_SolidBackgroundFillColorBase,
    IM_BRUSH_CardBackgroundFillColorDefault, IM_BRUSH_CardStrokeColorDefault,
    IM_BRUSH_DividerStrokeColorDefault,      IM_BRUSH_SurfaceStrokeColorFlyout,
    IM_BRUSH_SurfaceStrokeColorDefault,      IM_BRUSH_SmokeFillColorDefault};

const uint32_t menu_shadow = 0x4d000000, dialog_shadow = 0x55000000;
uint32_t opaque(uint32_t argb) { return argb | 0xff000000; }
uint32_t quieter(uint32_t argb) { return (argb & 0x00ffffff) | ((argb >> 24) * 4 / 5) << 24; }

static enum im_color_slot contrast(Role role) {
    switch (role) {
    case CLASH_TEXT:
    case SELECTED_TEXT:
    case SWITCH_KNOB:
        return IM_SLOT_COLOR_HIGHLIGHT_TEXT;
    case DISABLED:
        return IM_SLOT_COLOR_GRAY_TEXT;
    case KEY:
    case KEY2:
    case CONTROL:
    case CONTROL_SECONDARY:
    case CONTROL_TERTIARY:
    case ACTION_TOP:
    case ACTION_BOTTOM:
        return IM_SLOT_COLOR_BUTTON_FACE;
    case ACTION_TEXT:
        return IM_SLOT_COLOR_BUTTON_TEXT;
    case CLASH_FILL:
    case PICK:
    case HOT:
    case CYAN:
        return IM_SLOT_COLOR_HIGHLIGHT;
    case DIALOG_TOP:
    case FLYOUT:
    case SQUARE:
    case PEER:
    case MATCH:
    case SUBTLE_SECONDARY:
    case SUBTLE_TERTIARY:
    case ALT_FILL:
    case BASE:
    case CARD:
    case SMOKE:
    case LINE: // of the bar in the foot, so that what fills it stands out
        return IM_SLOT_COLOR_WINDOW;
    default:
        return IM_SLOT_COLOR_WINDOW_TEXT;
    }
}

void appearance(Style *s, const im_appearance *system, Preference preference) {
    s->palette = system->palette;
    s->transparency = system->transparency_enabled;
    if (s->palette.theme == IM_CONTRAST) {
        s->transparency = false;
        for (int i = 0; i < ROLE_COUNT; ++i)
            s->colour[i] = s->palette.slot[contrast(i)];
        for (int i = 0; i < 3; ++i)
            s->background[i] = (im_gradient_stop){0, s->colour[BASE]};
        return;
    }
    if (preference != FOLLOW_WINDOWS)
        s->palette.theme = preference == USE_DARK ? IM_DARK : IM_LIGHT;
    bool light = s->palette.theme == IM_LIGHT;
    for (int i = 0; i < PRIMARY; ++i)
        s->colour[i] = light ? fixed[i].light : fixed[i].dark;
    for (int i = PRIMARY; i <= SMOKE; ++i)
        s->colour[i] = im_brush_over(&s->palette, resources[i - PRIMARY], 0, IM_ONE, IM_ONE);
    if (!s->transparency) // nothing shows through where Windows is asked to show nothing through
        s->colour[FLYOUT] |= 0xff000000;
    s->colour[ACTION_TOP] = 0xffffb267;
    s->colour[ACTION_BOTTOM] = 0xffff9a3d;
    s->colour[ACTION_TEXT] = 0xff231504;
    s->colour[ACTION_LIGHT] = 0x40ffffff;
    s->colour[ACTION_SHADE] = 0x2e000000;
    s->colour[SELECTED_TEXT] = light ? 0xffffffff : 0xff0d2636;
    s->colour[SWITCH_KNOB] = light ? 0xffffffff : 0xff0b2733;
    s->colour[CLASH_FILL] = 0xffffb4b0;
    s->colour[CLASH_TEXT] = 0xff621110;
    s->colour[TINT_ORANGE] = 0x66ffa95c;
    s->colour[TINT_GREEN] = 0x5c7cdfac;
    s->colour[TINT_VIOLET] = 0x66c1abff;
    s->colour[KEY_EDGE] = light ? 0x0d0b2540 : s->colour[LINE];
    s->colour[KEY_SHADOW] = light ? 0x1f0b2540 : 0x22000000;
    s->colour[GRID_BASE] = light ? s->colour[GRID_LINE] : 0xff2d3948;
    s->background[0] = (im_gradient_stop){0, light ? 0xffeef4fa : 0xff1f2936};
    s->background[1] = (im_gradient_stop){(55 * IM_ONE + 50) / 100, light ? 0xffeaf0f7 : 0xff1b232f};
    s->background[2] = (im_gradient_stop){IM_ONE, light ? 0xffe6eef8 : 0xff1a2434};
}
