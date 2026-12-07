#include "app.hpp"
#include "components/components.hpp"
#include "pages/disk_test/mount_prompt.hpp"

#include <chrono>
#include <thread>
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <initializer_list>
#include <string>
#include <unistd.h>
#include <vector>

namespace {

constexpr int kPartialRows = 80;
std::vector<lv_color32_t> framebuffer;
int display_width = 0;

void flush_display(lv_display_t *display, const lv_area_t *area, std::uint8_t *pixels)
{
    const int width   = area->x2 - area->x1 + 1;
    const auto format = lv_display_get_color_format(display);
    const auto stride = lv_draw_buf_width_to_stride(width, format);
    assert(format == LV_COLOR_FORMAT_RGB565 || format == LV_COLOR_FORMAT_XRGB8888 ||
           format == LV_COLOR_FORMAT_ARGB8888);

    for (int y = area->y1; y <= area->y2; ++y) {
        const auto *source = pixels + static_cast<std::size_t>(y - area->y1) * stride;
        const auto destination_offset =
            static_cast<std::size_t>(y) * static_cast<std::size_t>(display_width) + static_cast<std::size_t>(area->x1);
        auto *destination = framebuffer.data() + destination_offset;
        if (format == LV_COLOR_FORMAT_RGB565) {
            for (int x = 0; x < width; ++x) {
                std::uint16_t packed;
                std::memcpy(&packed, source + x * 2, sizeof(packed));
                destination[x].red   = (((packed >> 11) & 31U) * 255U + 15U) / 31U;
                destination[x].green = (((packed >> 5) & 63U) * 255U + 31U) / 63U;
                destination[x].blue  = ((packed & 31U) * 255U + 15U) / 31U;
                destination[x].alpha = 255;
            }
        } else {
            std::memcpy(destination, source, width * sizeof(*destination));
        }
    }
    lv_display_flush_ready(display);
}

bool write_ppm(const char *path, int width, int height)
{
    std::ofstream file(path, std::ios::binary);
    if (!file) return false;

    file << "P6\n" << width << ' ' << height << "\n255\n";
    for (const auto &pixel : framebuffer) {
        file.put(static_cast<char>(pixel.red));
        file.put(static_cast<char>(pixel.green));
        file.put(static_cast<char>(pixel.blue));
    }
    return file.good();
}

void check_focus_cycle(lv_display_t *display, std::initializer_list<lv_obj_t *> controls, lv_obj_t *preview,
                       const std::filesystem::path &output)
{
    auto *group = lv_group_create();
    for (auto *control : controls) lv_group_add_obj(group, control);

    lv_indev_data_t tab{};
    tab.key = LV_KEY_NEXT;
    auto *keypad = lv_indev_create();
    lv_indev_set_type(keypad, LV_INDEV_TYPE_KEYPAD);
    lv_indev_set_mode(keypad, LV_INDEV_MODE_EVENT);
    lv_indev_set_group(keypad, group);
    lv_indev_set_user_data(keypad, &tab);
    lv_indev_set_read_cb(keypad, [](lv_indev_t *device, lv_indev_data_t *data) {
        *data = *static_cast<lv_indev_data_t *>(lv_indev_get_user_data(device));
    });

    const int height = lv_display_get_vertical_resolution(display);
    for (auto *control : controls) {
        assert(lv_group_get_focused(group) == control);
        if (lv_obj_has_class(control, &lv_textarea_class)) lv_group_set_editing(group, true);
        lv_obj_scroll_to_view_recursive(control, LV_ANIM_OFF);
        lv_refr_now(display);
        lv_area_t area;
        lv_obj_get_coords(control, &area);
        const int cx = (area.x1 + area.x2) / 2, cy = (area.y1 + area.y2) / 2;
        const auto check_pixel = [&](int x, int y) {
            assert(x >= 0 && x < display_width && y >= 0 && y < height);
            const auto &pixel = framebuffer[y * display_width + x];
            if (lv_color_to_u16(lv_color_make(pixel.red, pixel.green, pixel.blue)) !=
                lv_color_to_u16(lv_color_hex(components::color::focus))) {
                std::fprintf(stderr, "%s focus at (%d,%d) in [%d,%d..%d,%d]: #%02x%02x%02x\n", lv_obj_get_name(control),
                             x, y, area.x1, area.y1, area.x2, area.y2, pixel.red, pixel.green, pixel.blue);
                assert(false);
            }
        };
        for (int inset = 0; inset < 4; ++inset) {
            check_pixel(cx, area.y1 + inset);
            check_pixel(cx, area.y2 - inset);
            check_pixel(area.x1 + inset, cy);
            check_pixel(area.x2 - inset, cy);
        }
        if (control == preview) assert(write_ppm(output.c_str(), display_width, height));
        for (auto state : {LV_INDEV_STATE_PRESSED, LV_INDEV_STATE_RELEASED}) {
            tab.state = state;
            lv_indev_read(keypad);
        }
        assert(!lv_obj_has_state(control, LV_STATE_FOCUSED));
        assert(lv_obj_get_style_outline_width(control, LV_PART_MAIN) == 0 ||
               lv_obj_get_style_outline_opa(control, LV_PART_MAIN) == LV_OPA_TRANSP);
    }
    lv_indev_delete(keypad);
    lv_group_delete(group);
}

void check_mount_prompt(lv_display_t *display, lv_obj_t *root, int width, int height, std::filesystem::path output)
{
    using namespace disk_test;
    auto *parent = lv_obj_create(root);
    lv_obj_remove_style_all(parent);
    lv_obj_set_size(parent, width, height);
    bool answered = false, cancelled = false;
    MountPrompt dialog([&](std::string_view value) { answered = value == "fixture-response"; dialog.hide(); },
                       [&] { cancelled = true; dialog.hide(); });
    dialog.update(parent, MountInput::identity, "1. Example admin\nChoose identity to authenticate as (1-1): ");
    auto *panel = lv_obj_find_by_name(parent, "mount_authorization");
    auto *entry = lv_obj_find_by_name(parent, "mount_auth_entry");
    assert(panel && entry && !lv_textarea_get_password_mode(entry));
    lv_textarea_set_text(entry, "1");
    dialog.update(parent, MountInput::secret, "Authenticating as: Example admin\nPassword: ");
    assert(lv_textarea_get_password_mode(entry) && !*lv_textarea_get_text(entry));
    lv_textarea_set_text(entry, "fixture-response");
    lv_obj_update_layout(parent);
    auto *submit = lv_obj_find_by_name(parent, "mount_auth_submit");
    auto *cancel = lv_obj_find_by_name(parent, "mount_auth_cancel");
    for (auto *obj : {entry, submit, cancel}) {
        assert(obj);
        lv_area_t a;
        lv_obj_get_coords(obj, &a);
        assert(a.x1 >= 0 && a.y1 >= 0 && a.x2 < width && a.y2 < height);
    }
    check_focus_cycle(display, {cancel, entry, submit}, entry, output.replace_extension("mount-auth.ppm"));
    lv_obj_send_event(entry, LV_EVENT_READY, nullptr);
    assert(answered && !*lv_textarea_get_text(entry) && lv_obj_has_flag(panel, LV_OBJ_FLAG_HIDDEN));
    dialog.update(parent, MountInput::secret, "Password: ");
    lv_textarea_set_text(entry, "cancelled-fixture");
    lv_obj_send_event(cancel, LV_EVENT_CLICKED, nullptr);
    assert(cancelled && !*lv_textarea_get_text(entry) && lv_obj_has_flag(panel, LV_OBJ_FLAG_HIDDEN));
    lv_obj_delete(parent);
}

void check_open_target_list(lv_obj_t *target)
{
    auto drive = (std::filesystem::temp_directory_path() / "USB Drive XXXXXX").string();
    assert(::mkdtemp(drive.data()));
    lv_dropdown_open(target);
    setenv("LILYGO_DISK_TEST_DIR", drive.c_str(), 1);
    lv_tick_inc(1000);
    lv_timer_handler();
    assert(lv_dropdown_is_open(target));
    assert(lv_dropdown_get_option_index(target, drive.c_str()) >= 0);
    auto *list_label = lv_obj_get_child(lv_dropdown_get_list(target), 0);
    assert(std::strstr(lv_label_get_text(list_label), drive.c_str()));

    lv_dropdown_close(target);
    setenv("LILYGO_DISK_TEST_DIR", "/tmp", 1);
    lv_tick_inc(1000);
    lv_timer_handler();
    assert(lv_dropdown_get_option_index(target, drive.c_str()) == -1);
    assert(std::filesystem::remove(drive));
    lv_dropdown_set_selected(target, lv_dropdown_get_option_index(target, "/tmp"));
    lv_obj_send_event(target, LV_EVENT_VALUE_CHANGED, nullptr);
}

}  // namespace

int main(int argc, char **argv)
{
    assert(argc == 4);
    const int width  = std::atoi(argv[1]);
    const int height = std::atoi(argv[2]);
    assert(width >= 320 && height >= 240);

    display_width = width;
    framebuffer.resize(static_cast<std::size_t>(width) * static_cast<std::size_t>(height));
    std::vector<lv_color32_t> draw_buffer(static_cast<std::size_t>(width) * kPartialRows);

    setenv("LILYGO_DISK_TEST_DIR", "/tmp", 1);
    lv_init();
    auto *display = lv_display_create(width, height);
    assert(display);
    lv_display_set_buffers(display, draw_buffer.data(), nullptr,
                           static_cast<std::uint32_t>(draw_buffer.size() * sizeof(lv_color32_t)),
                           LV_DISPLAY_RENDER_MODE_PARTIAL);
    lv_display_set_flush_cb(display, flush_display);
    lv_display_set_default(display);

    cm0_app_context_t context{};
    context.root           = lv_screen_active();
    const auto *descriptor = cm0_app_get_descriptor();
    descriptor->open(&context);
    lv_obj_update_layout(context.root);

    const auto find = [&](const char *name) {
        auto *obj = lv_obj_find_by_name(context.root, name);
        assert(obj);
        return obj;
    };
    auto *run      = find("run_test");
    auto *progress = find("run_progress");
    auto *write    = find("write_speed");
    auto *read     = find("read_speed");
    auto *size     = find("test_size");
    check_open_target_list(find("target_directory"));
    assert(std::string(lv_label_get_text(write)) == "—" && std::string(lv_label_get_text(read)) == "—");
    assert(lv_bar_get_value(progress) == 0);
    assert(lv_dropdown_get_selected(size) == 1);
    lv_dropdown_set_selected(size, 0);
    lv_obj_send_event(size, LV_EVENT_VALUE_CHANGED, nullptr);
    auto *unit = find("result_unit");
    for (int i = 0; i < 4; ++i) {
        const auto cell = "job_read_" + std::to_string(i);
        assert(std::string(lv_label_get_text(find(cell.c_str()))) == "—");
    }
    lv_obj_send_event(run, LV_EVENT_CLICKED, nullptr);
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(45);
    while (lv_obj_has_state(size, LV_STATE_DISABLED)) {
        assert(std::chrono::steady_clock::now() < deadline);
        std::this_thread::sleep_for(std::chrono::milliseconds(3));
        lv_tick_inc(100);
        lv_timer_handler();
    }
    assert(lv_bar_get_value(progress) == 100);
    for (int i = 0; i < 4; ++i) {
        for (const char *column : {"job_read_", "job_write_"}) {
            const auto name = column + std::to_string(i);
            assert(std::stod(lv_label_get_text(find(name.c_str()))) > 0);
        }
    }
    const std::string mbps = lv_label_get_text(find("job_read_3"));
    lv_obj_send_event(unit, LV_EVENT_CLICKED, nullptr);
    assert(std::string(lv_label_get_text(find("job_read_3"))) != mbps);
    lv_obj_send_event(unit, LV_EVENT_CLICKED, nullptr);
    assert(std::string(lv_label_get_text(find("job_read_3"))) == mbps);
    assert(std::stod(lv_label_get_text(write)) > 0 && std::stod(lv_label_get_text(read)) > 0);
    lv_obj_update_layout(context.root);
    lv_area_t bounds;
    lv_obj_get_coords(run, &bounds);
    assert(bounds.x1 >= 0 && bounds.y1 >= 0 && bounds.x2 < width && bounds.y2 < height);
    if (width == 480 && height == 320) {
        lv_obj_get_coords(find("job_3"), &bounds);
        assert(bounds.y1 >= 0 && bounds.y2 < height);
    }
    lv_refr_now(display);
    assert(write_ppm(argv[3], width, height));
    check_focus_cycle(display, {run, unit, find("job_0"), find("job_1"), find("job_2"), find("job_3"),
                                find("target_directory"), size}, find("job_1"),
                      std::filesystem::path(argv[3]).replace_extension("focus.ppm"));
    check_mount_prompt(display, context.root, width, height, argv[3]);
    const std::string last_read = lv_label_get_text(read);
    lv_display_set_resolution(display, height, width);
    lv_obj_update_layout(context.root);
    assert(std::string(lv_label_get_text(read)) == last_read);
    lv_obj_send_event(find("job_2"), LV_EVENT_CLICKED, nullptr);
    assert(lv_obj_has_state(size, LV_STATE_DISABLED));
    assert(std::string(lv_label_get_text(find("job_read_3"))) == mbps);
    descriptor->close();
    lv_display_delete(display);
    lilygo_ui_fonts_deinit();
    lv_deinit();
    return 0;
}
