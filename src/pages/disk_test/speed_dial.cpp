#include "speed_dial.hpp"

#include "components/components.hpp"
#include <cm0/typography.h>
#include <algorithm>
#include <cmath>
#include <cstring>

namespace disk_test {
using namespace components;

void SpeedDial::create(lv_obj_t *parent, bool writing)
{
    const auto accent = writing ? color::write : color::read;
    face_             = box(parent);
    lv_obj_set_name_static(face_, writing ? "write_dial" : "read_dial");
    fill(face_, color::face, LV_RADIUS_CIRCLE);
    lv_obj_set_style_border_width(face_, 2, 0);
    lv_obj_set_style_border_color(face_, lv_color_hex(color::bezel), 0);
    lv_obj_set_style_outline_width(face_, 2, 0);
    lv_obj_set_style_outline_pad(face_, 1, 0);
    lv_obj_set_style_outline_color(face_, lv_color_hex(color::background), 0);
    track_ = lv_arc_create(face_);
    lv_obj_remove_style_all(track_);
    lv_obj_remove_flag(track_, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_remove_flag(track_, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_remove_flag(track_, LV_OBJ_FLAG_CLICK_FOCUSABLE);
    lv_arc_set_rotation(track_, 165);
    lv_arc_set_bg_angles(track_, 0, 210);
    lv_obj_set_style_arc_width(track_, 3, LV_PART_MAIN);
    lv_obj_set_style_arc_width(track_, 3, LV_PART_INDICATOR);
    lv_obj_set_style_arc_color(track_, lv_color_hex(color::edge), LV_PART_MAIN);
    lv_obj_set_style_arc_color(track_, lv_color_hex(accent), LV_PART_INDICATOR);
    lv_arc_set_range(track_, 0, range_);
    lv_arc_set_value(track_, 0);
    lv_obj_center(track_);

    scale_ = lv_scale_create(face_);
    lv_obj_remove_style_all(scale_);
    lv_obj_remove_flag(scale_, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_remove_flag(scale_, LV_OBJ_FLAG_SCROLLABLE);
    lv_scale_set_mode(scale_, LV_SCALE_MODE_ROUND_INNER);
    lv_scale_set_range(scale_, 0, range_);
    lv_scale_set_rotation(scale_, 165);
    lv_scale_set_angle_range(scale_, 210);
    lv_scale_set_total_tick_count(scale_, 41);
    lv_scale_set_major_tick_every(scale_, 10);
    lv_scale_set_label_show(scale_, true);
    lv_obj_set_style_arc_width(scale_, 0, LV_PART_MAIN);
    lv_obj_set_style_line_color(scale_, lv_color_hex(color::muted), LV_PART_ITEMS);
    lv_obj_set_style_line_width(scale_, 1, LV_PART_ITEMS);
    lv_obj_set_style_length(scale_, 5, LV_PART_ITEMS);
    lv_obj_set_style_line_color(scale_, lv_color_hex(color::text), LV_PART_INDICATOR);
    lv_obj_set_style_line_width(scale_, 2, LV_PART_INDICATOR);
    lv_obj_set_style_length(scale_, 10, LV_PART_INDICATOR);
    lv_obj_set_style_text_color(scale_, lv_color_hex(color::ticks), LV_PART_INDICATOR);
    font(scale_, 12, LV_PART_INDICATOR);
    lv_obj_center(scale_);

    needle_ = lv_line_create(scale_);
    lv_obj_set_style_line_width(needle_, 3, 0);
    lv_obj_set_style_line_rounded(needle_, true, 0);
    lv_obj_set_style_line_color(needle_, lv_color_hex(accent), 0);
    hub_ = box(scale_);
    fill(hub_, color::face, LV_RADIUS_CIRCLE);
    lv_obj_set_size(hub_, 13, 13);
    lv_obj_set_style_border_width(hub_, 3, 0);
    lv_obj_set_style_border_color(hub_, lv_color_hex(accent), 0);
    lv_obj_center(hub_);
    value_ = label(face_, "—", 28, color::text);
    lv_obj_set_name_static(value_, writing ? "write_speed" : "read_speed");
    legend_ = box(face_);
    lv_obj_set_size(legend_, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(legend_, LV_FLEX_FLOW_ROW);
    lv_obj_set_style_pad_column(legend_, 6, 0);
    auto *channel = label(legend_, writing ? "WRITE" : "READ", 12, accent);
    lv_obj_set_style_text_letter_space(channel, 1, 0);
    label(legend_, "MB/s", 12, color::muted);
    resize(200);
}

void SpeedDial::resize(int diameter)
{
    lv_obj_set_size(face_, diameter, diameter);
    lv_obj_set_size(track_, diameter - 12, diameter - 12);
    lv_obj_set_size(scale_, diameter - 24, diameter - 24);
    const bool small = diameter < 180;
    lv_scale_set_label_show(scale_, !small);
    font(value_, small ? 22 : (diameter >= 225 ? 36 : 28));
    lv_obj_align(value_, LV_ALIGN_CENTER, 0, diameter / 5);
    lv_obj_align(legend_, LV_ALIGN_CENTER, 0, diameter / 5 + (small ? 17 : 24));
    lv_scale_set_line_needle_value(scale_, needle_, -4, value_rounded_);
}

void SpeedDial::set(double mbps, int range, const char *text)
{
    range_         = range;
    value_rounded_ = std::clamp(static_cast<int>(std::lround(mbps)), 0, range);
    lv_scale_set_range(scale_, 0, range);
    lv_arc_set_range(track_, 0, range);
    lv_arc_set_value(track_, value_rounded_);
    lv_scale_set_line_needle_value(scale_, needle_, -4, value_rounded_);
    if (std::strcmp(lv_label_get_text(value_), text) != 0) lv_label_set_text(value_, text);
}
}  // namespace disk_test
