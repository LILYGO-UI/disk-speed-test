#pragma once

#include <lvgl.h>
#include <cstdint>

namespace components {
namespace color {
constexpr std::uint32_t background = 0xf2f2f7, panel = 0xffffff, face = 0xf8f9fb, inset = 0xf4f6f8;
constexpr std::uint32_t edge = 0xd8dde3, bezel = 0x82909d, ticks = 0x535c64, text = 0x1a1a1a, muted = 0x646b72;
constexpr std::uint32_t write = 0xa63a21, read = 0x0a6b5c;
constexpr std::uint32_t control = 0xe16c46, control_pressed = 0xd3633c, on_control = text;
constexpr std::uint32_t focus = 0x14318f;
}  // namespace color
void font(lv_obj_t *obj, int pixels, lv_style_selector_t selector = 0);
void focus_ring(lv_obj_t *obj);
lv_obj_t *box(lv_obj_t *parent);
lv_obj_t *panel(lv_obj_t *parent);
lv_obj_t *label(lv_obj_t *parent, const char *text, int pixels, std::uint32_t color);
void rule(lv_obj_t *parent);
void fill(lv_obj_t *obj, std::uint32_t color, int radius = 0);
}  // namespace components
