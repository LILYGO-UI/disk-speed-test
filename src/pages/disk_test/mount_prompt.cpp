#include "mount_prompt.hpp"
#include "components/components.hpp"
#include <cm0/input.h>
#include <cm0/typography.h>
#if __has_include(<cm0/control.h>)
#include <cm0/control.h>
#endif

namespace disk_test {
using namespace components;
namespace {
lv_obj_t *button(lv_obj_t *parent, const char *caption, const char *name, lv_event_cb_t event, void *data)
{
    auto *object = lv_button_create(parent);
    lv_obj_set_name_static(object, name);
    lv_obj_set_size(object, LV_SIZE_CONTENT, 38);
    fill(object, color::inset, 6);
    focus_ring(object);
    lv_obj_center(label(object, caption, 14, color::text));
    lv_obj_add_event_cb(object, event, LV_EVENT_CLICKED, data);
    return object;
}
}  // namespace

void MountPrompt::create(lv_obj_t *parent)
{
    panel_ = box(parent);
    lv_obj_set_name_static(panel_, "mount_authorization");
    lv_obj_add_flag(panel_, LV_OBJ_FLAG_FLOATING);
    lv_obj_add_flag(panel_, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_size(panel_, LV_PCT(100), LV_PCT(100));
    lv_obj_align(panel_, LV_ALIGN_TOP_LEFT, 0, 0);
    fill(panel_, color::background);
    lv_obj_set_flex_flow(panel_, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_all(panel_, 10, 0);
    lv_obj_set_style_pad_bottom(panel_, 26, 0);
    lv_obj_set_style_pad_row(panel_, 6, 0);
    cm0_input_set_focus_scope(panel_);
#if __has_include(<cm0/control.h>)
    lilygo_ui_control_protect(panel_);
#endif
    auto *bar = box(panel_);
    lv_obj_set_flex_flow(bar, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(bar, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_flex_grow(label(bar, "Authorize USB mount", 22, color::text), 1);
    button(
        bar, "Cancel", "mount_auth_cancel",
        [](lv_event_t *e) { static_cast<MountPrompt *>(lv_event_get_user_data(e))->cancel_(); }, this);

    auto *body = box(panel_);
    lv_obj_set_height(body, 0);
    lv_obj_set_flex_grow(body, 1);
    lv_obj_add_flag(body, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_scroll_dir(body, LV_DIR_VER);
    message_ = label(body, "", 14, color::text);
    lv_obj_set_width(message_, LV_PCT(100));
    lv_label_set_long_mode(message_, LV_LABEL_LONG_WRAP);
    auto *row = box(panel_);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_style_pad_column(row, 6, 0);
    entry_ = lv_textarea_create(row);
    lv_obj_set_name_static(entry_, "mount_auth_entry");
    lv_textarea_set_one_line(entry_, true);
    lv_textarea_set_max_length(entry_, 512);
    lv_textarea_set_password_show_time(entry_, 0);
    lv_obj_set_size(entry_, 0, 38);
    lv_obj_set_flex_grow(entry_, 1);
    font(entry_, 16);
    focus_ring(entry_);
    auto submit = [](lv_event_t *e) { static_cast<MountPrompt *>(lv_event_get_user_data(e))->submit(); };
    lv_obj_add_event_cb(entry_, submit, LV_EVENT_READY, this);
    button(row, "Continue", "mount_auth_submit", submit, this);
    keyboard_ = lv_keyboard_create(panel_);
    lv_obj_set_size(keyboard_, LV_PCT(100), LV_PCT(40));
    lv_obj_set_style_max_height(keyboard_, 220, 0);
    font(keyboard_, 16, LV_PART_ITEMS);
    lv_keyboard_set_textarea(keyboard_, entry_);
    lv_obj_add_event_cb(keyboard_, submit, LV_EVENT_READY, this);
    lv_obj_add_event_cb(
        keyboard_, [](lv_event_t *e) { static_cast<MountPrompt *>(lv_event_get_user_data(e))->cancel_(); },
        LV_EVENT_CANCEL, this);
}

void MountPrompt::hide()
{
    if (input_ == MountInput::none) return;
    input_ = MountInput::none;
    lv_textarea_set_text(entry_, "");
    lv_label_set_text(message_, "");
    lv_obj_add_flag(panel_, LV_OBJ_FLAG_HIDDEN);
}

void MountPrompt::update(lv_obj_t *parent, MountInput input, const std::string &prompt)
{
    if (input == MountInput::none) {
        hide();
        return;
    }
    if (!panel_) create(parent);
    if (input != input_) {
        input_ = input;
        lv_textarea_set_text(entry_, "");
        const bool secret = input == MountInput::secret;
        lv_textarea_set_password_mode(entry_, secret);
        lv_textarea_set_accepted_chars_static(entry_, secret ? nullptr : "0123456789");
        lv_textarea_set_placeholder_text(entry_, secret ? "Authentication response" : "Account number");
        lv_keyboard_set_mode(keyboard_, secret ? LV_KEYBOARD_MODE_TEXT_LOWER : LV_KEYBOARD_MODE_NUMBER);
        lv_obj_remove_flag(panel_, LV_OBJ_FLAG_HIDDEN);
        if (lv_obj_get_group(entry_)) lv_group_focus_obj(entry_);
    }
    lv_label_set_text(message_, prompt.c_str());
}

void MountPrompt::submit()
{
    if (input_ == MountInput::none) return;
    answer_(lv_textarea_get_text(entry_));
    lv_textarea_set_text(entry_, "");
}
}  // namespace disk_test
