#include "disk_test_view.hpp"

#include "components/components.hpp"
#include <cm0/typography.h>
#include <algorithm>
#include <string>

namespace disk_test {
using namespace components;
namespace {
void row(lv_obj_t *obj, int gap)
{
    lv_obj_set_flex_flow(obj, LV_FLEX_FLOW_ROW);
    lv_obj_set_style_pad_column(obj, gap, 0);
    lv_obj_set_flex_align(obj, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
}

void grow(lv_obj_t *obj)
{
    lv_obj_set_width(obj, 0);
    lv_obj_set_flex_grow(obj, 1);
}

void border(lv_obj_t *obj, std::uint32_t color, int width)
{
    lv_obj_set_style_border_width(obj, width, 0);
    lv_obj_set_style_border_color(obj, lv_color_hex(color), 0);
}

lv_obj_t *heading(lv_obj_t *parent, const char *title, const char *detail)
{
    auto *line = box(parent);
    row(line, 8);
    grow(label(line, title, 18, color::text));
    return label(line, detail, 14, color::muted);
}

lv_obj_t *selector(lv_obj_t *parent, const char *caption, const char *name, const std::string &options)
{
    auto *line = box(parent);
    row(line, 12);
    auto *key = label(line, caption, 14, color::muted);
    lv_obj_set_width(key, 88);
    auto *dropdown = lv_dropdown_create(line);
    lv_obj_remove_style_all(dropdown);
    lv_obj_set_name_static(dropdown, name);
    lv_dropdown_set_options(dropdown, options.c_str());
    lv_dropdown_set_symbol(dropdown, LV_SYMBOL_DOWN);
    grow(dropdown);
    lv_obj_set_height(dropdown, 42);
    font(dropdown, 14);
    fill(dropdown, color::inset, 5);
    border(dropdown, color::bezel, 1);
    focus_ring(dropdown);
    lv_obj_set_style_border_color(dropdown, lv_color_hex(color::control), LV_STATE_CHECKED);
    lv_obj_set_style_opa(dropdown, LV_OPA_50, LV_STATE_DISABLED);
    lv_obj_set_style_text_color(dropdown, lv_color_hex(color::muted), LV_PART_INDICATOR);
    font(dropdown, 14, LV_PART_INDICATOR);
    lv_obj_set_style_text_color(dropdown, lv_color_hex(color::text), 0);
    lv_obj_set_style_pad_hor(dropdown, 10, 0);
    lv_obj_set_style_pad_ver(dropdown, 8, 0);
    auto *list = lv_dropdown_get_list(dropdown);
    fill(list, color::panel, 6);
    border(list, color::bezel, 1);
    font(list, 14);
    lv_obj_set_style_text_color(list, lv_color_hex(color::text), 0);
    lv_obj_set_style_text_color(list, lv_color_hex(color::on_control), LV_PART_SELECTED | LV_STATE_CHECKED);
    lv_obj_set_style_bg_color(list, lv_color_hex(color::control), LV_PART_SELECTED | LV_STATE_CHECKED);
    return dropdown;
}

lv_obj_t *number_cell(lv_obj_t *parent, const char *value, std::uint32_t rgb)
{
    auto *cell = label(parent, value, 14, rgb);
    lv_obj_set_width(cell, LV_PCT(24));
    lv_obj_set_style_text_align(cell, LV_TEXT_ALIGN_RIGHT, 0);
    return cell;
}
}  // namespace

void View::create(lv_obj_t *parent, const char *title)
{
    surface_ = box(parent);
    lv_obj_set_name_static(surface_, "disk_surface");
    fill(surface_, color::background);
    lv_obj_set_size(surface_, LV_PCT(100), LV_PCT(100));
    lv_obj_set_flex_flow(surface_, LV_FLEX_FLOW_COLUMN);
    build_header(title);
    body_ = box(surface_);
    lv_obj_set_flex_grow(body_, 1);
    lv_obj_set_height(body_, 0);
    lv_obj_set_flex_flow(body_, LV_FLEX_FLOW_COLUMN);
    lv_obj_add_flag(body_, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_scroll_dir(body_, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(body_, LV_SCROLLBAR_MODE_AUTO);
    build_instrument();
    lower_ = box(body_);
    build_matrix();
    build_settings();

    lv_obj_add_event_cb(
        surface_, [](lv_event_t *e) { static_cast<View *>(lv_event_get_user_data(e))->layout(); },
        LV_EVENT_SIZE_CHANGED, this);
    lv_obj_update_layout(surface_);
    layout();
    lv_subject_add_observer_obj(
        vm_.changes(),
        [](lv_observer_t *obs, lv_subject_t *) { static_cast<View *>(lv_observer_get_user_data(obs))->render(); },
        surface_, this);
    timer_ = lv_timer_create([](lv_timer_t *timer) { static_cast<View *>(lv_timer_get_user_data(timer))->vm_.poll(); },
                             100, this);
}

View::~View()
{
    if (timer_) lv_timer_delete(timer_);
    mount_prompt_.hide();
    if (surface_) lv_obj_delete(surface_);
}

void View::build_header(const char *title)
{
    header_ = box(surface_);
    row(header_, 12);
    lv_obj_set_style_border_side(header_, LV_BORDER_SIDE_BOTTOM, 0);
    border(header_, color::edge, 1);
    // The three ascending bars match the launcher mark.
    auto *mark = box(header_);
    lv_obj_set_size(mark, 34, 34);
    fill(mark, color::control, 8);
    row(mark, 2);
    lv_obj_set_flex_align(mark, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_bottom(mark, 9, 0);
    for (const int height : {7, 12, 17}) {
        auto *bar = box(mark);
        lv_obj_set_size(bar, 4, height);
        fill(bar, color::on_control, 1);
    }
    auto *name = label(header_, title, 22, color::text);
    lv_obj_set_name_static(name, "disk_title");
    grow(name);
    lamp_ = box(header_);
    lv_obj_set_size(lamp_, 8, 8);
    status_ = label(header_, "", 14, color::ticks);
    lv_obj_set_name_static(status_, "disk_status");
}

void View::build_instrument()
{
    instrument_ = panel(body_);
    range_      = heading(instrument_, "Live throughput", "");
    deck_       = box(instrument_);
    write_.create(deck_, true);
    control_ = lv_button_create(deck_);
    lv_obj_set_name_static(control_, "run_test");
    lv_obj_remove_style_all(control_);
    lv_obj_add_flag(control_, LV_OBJ_FLAG_CLICKABLE);
    fill(control_, color::control, LV_RADIUS_CIRCLE);
    lv_obj_set_style_opa(control_, LV_OPA_50, LV_STATE_DISABLED);
    border(control_, color::write, 2);
    focus_ring(control_);
    lv_obj_set_style_bg_color(control_, lv_color_hex(color::control_pressed), LV_STATE_PRESSED);
    lv_obj_set_flex_align(control_, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_gap(control_, 6, 0);
    action_icon_ = label(control_, LV_SYMBOL_PLAY, 22, color::on_control);
    action_text_ = label(control_, "Run all", 14, color::on_control);
    lv_obj_add_event_cb(
        control_, [](lv_event_t *e) { static_cast<View *>(lv_event_get_user_data(e))->vm_.toggle(); }, LV_EVENT_CLICKED,
        this);
    read_.create(deck_, false);

    auto *strip = box(instrument_);
    row(strip, 12);
    message_ = label(strip, "", 14, color::muted);
    lv_obj_set_name_static(message_, "run_detail");
    grow(message_);
    progress_ = lv_bar_create(strip);
    lv_obj_set_name_static(progress_, "run_progress");
    lv_bar_set_range(progress_, 0, 100);
    lv_obj_set_size(progress_, LV_PCT(26), 4);
    lv_obj_set_style_bg_color(progress_, lv_color_hex(color::edge), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(progress_, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_bg_color(progress_, lv_color_hex(color::control), LV_PART_INDICATOR);
}

void View::build_settings()
{
    settings_    = panel(lower_);
    cache_label_ = heading(settings_, "Test settings", "");
    rule(settings_);
    target_       = selector(settings_, "Target folder", "target_directory", "");
    storage_hint_ = label(settings_, "", 14, color::muted);
    lv_obj_set_name_static(storage_hint_, "usb_status");
    lv_obj_set_width(storage_hint_, LV_PCT(100));
    std::string sizes;
    for (const auto size : file_sizes) {
        if (!sizes.empty()) sizes += '\n';
        sizes += std::to_string(size) + " MiB";
    }
    size_       = selector(settings_, "File size", "test_size", sizes);
    auto change = [](lv_event_t *e) {
        auto *view = static_cast<View *>(lv_event_get_user_data(e));
        view->vm_.select(lv_dropdown_get_selected(view->target_), lv_dropdown_get_selected(view->size_));
    };
    for (auto *dropdown : {target_, size_}) lv_obj_add_event_cb(dropdown, change, LV_EVENT_VALUE_CHANGED, this);
    auto *note =
        label(settings_, "Q is the queue depth per thread. T is the thread count. Write times include file sync.", 14,
              color::muted);
    lv_obj_set_width(note, LV_PCT(100));
}

void View::build_matrix()
{
    matrix_     = panel(lower_);
    auto *title = box(matrix_);
    row(title, 8);
    grow(label(title, "Benchmark results", 18, color::text));
    auto *unit = lv_button_create(title);
    lv_obj_remove_style_all(unit);
    lv_obj_set_name_static(unit, "result_unit");
    lv_obj_set_size(unit, 84, 30);
    fill(unit, color::inset, 6);
    border(unit, color::bezel, 1);
    focus_ring(unit);
    unit_label_ = label(unit, "", 14, color::text);
    lv_obj_center(unit_label_);
    lv_obj_add_event_cb(
        unit, [](lv_event_t *e) { static_cast<View *>(lv_event_get_user_data(e))->vm_.toggle_unit(); },
        LV_EVENT_CLICKED, this);
    auto *heads = box(matrix_);
    row(heads, 4);
    lv_obj_set_style_pad_hor(heads, 8, 0);
    grow(label(heads, "Workload", 14, color::muted));
    number_cell(heads, "Read", color::read);
    number_cell(heads, "Write", color::write);

    auto *rows = box(matrix_);
    lv_obj_set_flex_flow(rows, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(rows, 3, 0);
    for (std::size_t i = 0; i < workloads.size(); ++i) {
        auto *button    = lv_button_create(rows);
        row_buttons_[i] = button;
        lv_obj_remove_style_all(button);
        lv_obj_set_name(button, ("job_" + std::to_string(i)).c_str());
        lv_obj_set_width(button, LV_PCT(100));
        row(button, 4);
        fill(button, color::inset, 5);
        border(button, color::edge, 1);
        lv_obj_set_style_pad_hor(button, 7, 0);
        focus_ring(button);
        lv_obj_set_style_bg_color(button, lv_color_hex(color::edge), LV_STATE_PRESSED);
        lv_obj_set_style_border_color(button, lv_color_hex(color::muted), LV_STATE_CHECKED);
        grow(label(button, workloads[i].name, 14, color::text));
        cells_[i] = {number_cell(button, "—", color::read), number_cell(button, "—", color::write)};
        lv_obj_set_name(cells_[i][0], ("job_read_" + std::to_string(i)).c_str());
        lv_obj_set_name(cells_[i][1], ("job_write_" + std::to_string(i)).c_str());
        lv_obj_add_event_cb(
            button,
            [](lv_event_t *e) {
                auto *view = static_cast<View *>(lv_event_get_user_data(e));
                view->vm_.run_one(lv_obj_get_index(lv_event_get_current_target_obj(e)));
            },
            LV_EVENT_CLICKED, this);
    }
}

void View::layout()
{
    const int width  = lv_obj_get_content_width(surface_);
    const int height = lv_obj_get_content_height(surface_);
    if (width <= 0 || height <= 0) return;
    const bool wide       = width >= 740;
    const bool short_view = height < 620;
    const bool summary    = !wide && height < 430;
    const int margin      = width < 400 ? 10 : (wide ? 22 : 16);
    const int inset       = summary ? 6 : (width < 400 ? 10 : (short_view ? 12 : 18));
    lv_obj_set_height(header_, summary ? 42 : (short_view ? 52 : 66));
    lv_obj_set_style_pad_hor(header_, margin, 0);
    lv_obj_set_style_pad_hor(body_, margin, 0);
    lv_obj_set_style_pad_ver(body_, summary ? 6 : (short_view ? 9 : 16), 0);
    lv_obj_set_style_pad_row(body_, summary ? 6 : (short_view ? 9 : 16), 0);
    lv_obj_set_style_pad_all(instrument_, inset, 0);
    lv_obj_set_style_pad_row(instrument_, short_view ? 5 : 15, 0);

    lv_obj_set_flag(lv_obj_get_parent(range_), LV_OBJ_FLAG_HIDDEN, summary);
    lv_obj_set_flex_flow(instrument_, summary ? LV_FLEX_FLOW_ROW : LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(instrument_, LV_FLEX_ALIGN_START, summary ? LV_FLEX_ALIGN_CENTER : LV_FLEX_ALIGN_START,
                          LV_FLEX_ALIGN_START);
    lv_obj_set_style_pad_column(instrument_, summary ? 12 : 0, 0);
    lv_obj_set_width(deck_, summary ? 114 : LV_PCT(100));
    auto *strip = lv_obj_get_parent(progress_);
    lv_obj_set_width(strip, summary ? 0 : LV_PCT(100));
    lv_obj_set_flex_grow(strip, summary ? 1 : 0);
    lv_obj_set_flex_flow(strip, summary ? LV_FLEX_FLOW_COLUMN : LV_FLEX_FLOW_ROW);
    lv_obj_set_style_pad_row(strip, 4, 0);
    lv_obj_set_width(message_, summary ? LV_PCT(100) : 0);
    lv_obj_set_flex_grow(message_, summary ? 0 : 1);
    lv_obj_set_width(progress_, summary ? LV_PCT(100) : LV_PCT(26));

    static const int32_t wide_cols[]  = {LV_GRID_FR(1), LV_GRID_CONTENT, LV_GRID_FR(1), LV_GRID_TEMPLATE_LAST};
    static const int32_t tight_cols[] = {LV_GRID_FR(1), LV_GRID_FR(1), LV_GRID_TEMPLATE_LAST};
    static const int32_t single_col[] = {LV_GRID_FR(1), LV_GRID_TEMPLATE_LAST};
    static const int32_t one_row[]    = {LV_GRID_CONTENT, LV_GRID_TEMPLATE_LAST};
    static const int32_t two_rows[]   = {LV_GRID_CONTENT, LV_GRID_CONTENT, LV_GRID_TEMPLATE_LAST};
    lv_obj_set_grid_dsc_array(deck_, summary ? single_col : (wide ? wide_cols : tight_cols),
                              wide || summary ? one_row : two_rows);
    lv_obj_set_style_pad_row(deck_, summary ? 0 : 16, 0);
    lv_obj_set_style_pad_ver(deck_, 5, 0);
    const int available = width - 2 * (margin + inset + 1);
    const int diameter  = wide ? std::clamp(std::min((available - 140) / 2, height - 390), 148, 310)
                               : std::clamp((available - 16) / 2, 100, 290);
    for (auto *dial : {&write_, &read_}) {
        lv_obj_set_flag(dial->object(), LV_OBJ_FLAG_HIDDEN, summary);
        if (!summary) dial->resize(diameter);
    }
    if (!summary) {
        lv_obj_set_grid_cell(write_.object(), LV_GRID_ALIGN_CENTER, 0, 1, LV_GRID_ALIGN_CENTER, 0, 1);
        lv_obj_set_grid_cell(read_.object(), LV_GRID_ALIGN_CENTER, wide ? 2 : 1, 1, LV_GRID_ALIGN_CENTER, 0, 1);
    }
    lv_obj_set_grid_cell(control_, LV_GRID_ALIGN_CENTER, wide ? 1 : 0, wide || summary ? 1 : 2, LV_GRID_ALIGN_CENTER,
                         wide || summary ? 0 : 1, 1);
    lv_obj_set_size(control_, summary ? 102 : (wide ? 100 : 160), summary ? 36 : (wide ? 100 : 46));
    lv_obj_set_flex_flow(control_, wide ? LV_FLEX_FLOW_COLUMN : LV_FLEX_FLOW_ROW);

    for (auto *button : row_buttons_) lv_obj_set_height(button, summary ? 30 : (wide && short_view ? 32 : 42));
    lv_obj_set_flex_flow(lower_, wide ? LV_FLEX_FLOW_ROW : LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_gap(lower_, short_view ? 10 : 16, 0);
    for (auto *pane : {settings_, matrix_}) {
        lv_obj_set_width(pane, wide ? 0 : LV_PCT(100));
        lv_obj_set_flex_grow(pane, wide ? 1 : 0);
        lv_obj_set_style_pad_all(pane, inset, 0);
        lv_obj_set_style_pad_row(pane, short_view ? 4 : 14, 0);
    }
}

void View::render()
{
    const auto &sample = vm_.result();
    const bool busy    = active(sample.phase);
    lv_label_set_text(status_, vm_.status());
    fill(lamp_,
         sample.phase == Phase::idle || sample.phase == Phase::stopped
             ? color::muted
             : (sample.phase == Phase::reading || sample.phase == Phase::complete ? color::read : color::write),
         LV_RADIUS_CIRCLE);
    lv_label_set_text(action_icon_, busy || vm_.mounting() ? LV_SYMBOL_STOP : LV_SYMBOL_PLAY);
    const auto state        = vm_.target().state;
    const bool mount_action = state == TargetState::unmounted;
    lv_label_set_text(action_text_,
                      vm_.mounting() ? "Cancel" : (busy ? "Stop" : (mount_action ? "Mount USB" : "Run all")));
    lv_obj_set_state(control_, LV_STATE_DISABLED,
                     !busy && !vm_.mounting() && !mount_action && state != TargetState::ready);
    const auto hint = vm_.storage_hint();
    lv_label_set_text(storage_hint_, hint.c_str());
    lv_obj_set_flag(storage_hint_, LV_OBJ_FLAG_HIDDEN, hint.empty());
    lv_label_set_text(unit_label_, vm_.unit() == ResultUnit::mbps ? "MB/s  " LV_SYMBOL_LOOP : "IOPS  " LV_SYMBOL_LOOP);
    lv_label_set_text(cache_label_, vm_.cache_mode());
    if (listed_targets_ != vm_.targets()) {
        listed_targets_ = vm_.targets();
        std::string options;
        for (const auto &target : listed_targets_) {
            if (!options.empty()) options += '\n';
            options += target.label();
        }
        // The open list's label borrows the options until LVGL opens it again.
        const bool open = lv_dropdown_is_open(target_);
        if (open) lv_dropdown_close(target_);
        lv_dropdown_set_options(target_, options.c_str());
        if (open) lv_dropdown_open(target_);
    }
    for (auto *dropdown : {target_, size_}) lv_obj_set_state(dropdown, LV_STATE_DISABLED, busy || vm_.mounting());
    lv_dropdown_set_selected(target_, vm_.target_index());
    lv_dropdown_set_selected(size_, vm_.size_index());
    const int range = vm_.dial_range();
    lv_label_set_text_fmt(range_, "0 – %d MB/s", range);
    const auto write = vm_.dial_speed(true);
    const auto read  = vm_.dial_speed(false);
    write_.set(write, range, vm_.rate(write).c_str());
    read_.set(read, range, vm_.rate(read).c_str());
    lv_bar_set_value(progress_, sample.progress, LV_ANIM_OFF);
    lv_obj_set_style_text_color(message_, lv_color_hex(sample.phase == Phase::failed ? color::write : color::muted), 0);
    if (sample.phase == Phase::failed)
        lv_label_set_text(message_, sample.error.c_str());
    else if (state != TargetState::ready)
        lv_label_set_text(message_, vm_.mounting() ? "Mounting USB volume…"
                                                   : (mount_action ? "Mount the volume to run a test."
                                                                   : "Choose a writable target folder."));
    else if (sample.phase == Phase::idle)
        lv_label_set_text(message_, "Run all tests or select a row.");
    else if (sample.phase == Phase::preparing)
        lv_label_set_text_fmt(message_, "Preparing a %u MiB temporary file…", file_sizes[vm_.size_index()]);
    else
        lv_label_set_text_fmt(message_, "%s  ·  %d%%", workloads[sample.current].name, sample.progress);
    for (std::size_t i = 0; i < workloads.size(); ++i) {
        lv_obj_set_state(row_buttons_[i], LV_STATE_DISABLED, busy || vm_.mounting() || state != TargetState::ready);
        lv_obj_set_state(row_buttons_[i], LV_STATE_CHECKED, sample.phase != Phase::idle && sample.current == i);
        lv_label_set_text(cells_[i][0], vm_.cell(i, false).c_str());
        lv_label_set_text(cells_[i][1], vm_.cell(i, true).c_str());
    }
    mount_prompt_.update(surface_, vm_.mount_input(), vm_.mount_prompt());
}
}  // namespace disk_test
