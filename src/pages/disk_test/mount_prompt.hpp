#pragma once

#include "usb_mount.hpp"
#include <functional>
#include <utility>
#include <lvgl.h>

namespace disk_test {
// Widgets belong to the parent view. User responses are passed synchronously.
class MountPrompt {
public:
    MountPrompt(std::function<void(std::string_view)> answer, std::function<void()> cancel)
        : answer_(std::move(answer)), cancel_(std::move(cancel))
    {
    }
    void update(lv_obj_t *parent, MountInput input, const std::string &prompt);
    void hide();

private:
    void create(lv_obj_t *parent);
    void submit();
    std::function<void(std::string_view)> answer_;
    std::function<void()> cancel_;
    MountInput input_ = MountInput::none;
    lv_obj_t *panel_{}, *message_{}, *entry_{}, *keyboard_{};
};
}  // namespace disk_test
