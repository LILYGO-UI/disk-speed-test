#include "components.hpp"
#include <cm0/typography.h>
#include <initializer_list>

namespace components {
void font(lv_obj_t *obj, int pixels, lv_style_selector_t selector)
{
    if (auto *face = lilygo_ui_font_get(pixels)) lv_obj_set_style_text_font(obj, face, selector);
}

void focus_ring(lv_obj_t *obj)
{
    constexpr int width = 4;
    for (const auto state : {LV_STATE_FOCUSED, LV_STATE_FOCUS_KEY, LV_STATE_EDITED}) {
        lv_obj_set_style_outline_width(obj, width, state);
        // Keep all four sides inside the bounds of tightly packed rows.
        lv_obj_set_style_outline_pad(obj, -width, state);
        lv_obj_set_style_outline_color(obj, lv_color_hex(color::focus), state);
        lv_obj_set_style_outline_opa(obj, LV_OPA_COVER, state);
        lv_obj_set_style_border_post(obj, false, state);
    }
    lv_obj_set_style_outline_opa(obj, LV_OPA_TRANSP, LV_STATE_DISABLED);
}

void fill(lv_obj_t *obj, std::uint32_t rgb, int radius)
{
    lv_obj_set_style_bg_color(obj, lv_color_hex(rgb), 0);
    lv_obj_set_style_bg_opa(obj, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(obj, radius, 0);
}

lv_obj_t *box(lv_obj_t *parent)
{
    auto *obj = lv_obj_create(parent);
    lv_obj_remove_style_all(obj);
    lv_obj_set_size(obj, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_remove_flag(obj, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_remove_flag(obj, LV_OBJ_FLAG_CLICKABLE);
    return obj;
}

lv_obj_t *panel(lv_obj_t *parent)
{
    auto *obj = box(parent);
    fill(obj, color::panel, 12);
    lv_obj_set_style_border_width(obj, 1, 0);
    lv_obj_set_style_border_color(obj, lv_color_hex(color::edge), 0);
    lv_obj_set_style_pad_all(obj, 16, 0);
    lv_obj_set_style_pad_row(obj, 8, 0);
    lv_obj_set_flex_flow(obj, LV_FLEX_FLOW_COLUMN);
    return obj;
}

lv_obj_t *label(lv_obj_t *parent, const char *text, int pixels, std::uint32_t rgb)
{
    auto *obj = lv_label_create(parent);
    lv_label_set_text(obj, text);
    font(obj, pixels);
    lv_obj_set_style_text_color(obj, lv_color_hex(rgb), 0);
    return obj;
}

void rule(lv_obj_t *parent)
{
    auto *line = box(parent);
    lv_obj_set_height(line, 1);
    fill(line, color::edge);
}
}  // namespace components
