#pragma once

#include "disk_test_view_model.hpp"
#include "speed_dial.hpp"
#include "mount_prompt.hpp"

namespace disk_test {
class View {
public:
    explicit View(ViewModel &vm)
        : vm_(vm),
          mount_prompt_([&vm](std::string_view answer) { vm.answer_mount(answer); }, [&vm] { vm.cancel_mount(); })
    {
    }
    ~View();
    void create(lv_obj_t *parent, const char *title);

private:
    void build_header(const char *title);
    void build_instrument();
    void build_settings();
    void build_matrix();
    void layout();
    void render();

    ViewModel &vm_;
    MountPrompt mount_prompt_;
    lv_obj_t *surface_{}, *body_{}, *header_{}, *status_{}, *lamp_{}, *instrument_{}, *range_{}, *deck_{}, *control_{},
        *action_icon_{}, *action_text_{}, *progress_{}, *message_{}, *lower_{}, *settings_{}, *matrix_{}, *target_{},
        *size_{}, *storage_hint_{}, *unit_label_{}, *cache_label_{};
    std::array<std::array<lv_obj_t *, 2>, workloads.size()> cells_{};
    std::array<lv_obj_t *, workloads.size()> row_buttons_{};
    std::vector<StorageTarget> listed_targets_;
    SpeedDial write_, read_;
    lv_timer_t *timer_{};
};
}  // namespace disk_test
