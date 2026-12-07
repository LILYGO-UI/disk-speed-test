#pragma once

#include "components/lv_subject.hpp"
#include "disk_test_model.hpp"
#include "storage_targets.hpp"
#include "usb_mount.hpp"

namespace disk_test {

inline constexpr std::array<unsigned, 3> file_sizes{16, 64, 256};
enum class ResultUnit { mbps, iops };

class ViewModel {
public:
    using Discover = std::vector<StorageTarget> (*)();
    explicit ViewModel(int scratch_fd = -1, Discover discover = storage_targets)
        : model_(scratch_fd), discover_(discover)
    {
    }
    const Result &result() const noexcept
    {
        return result_;
    }
    const std::vector<StorageTarget> &targets() const noexcept
    {
        return targets_;
    }
    std::size_t target_index() const noexcept
    {
        return target_index_;
    }
    std::size_t size_index() const noexcept
    {
        return size_index_;
    }
    ResultUnit unit() const noexcept
    {
        return unit_;
    }
    lv_subject_t *changes() noexcept
    {
        return changed_.get();
    }

    const StorageTarget &target() const noexcept
    {
        return targets_[target_index_];
    }
    bool mounting() const noexcept
    {
        return mount_.pending();
    }
    MountInput mount_input() const
    {
        return mount_.input();
    }
    const std::string &mount_prompt() const
    {
        return mount_.prompt();
    }
    void answer_mount(std::string_view answer);
    void cancel_mount();
    std::string storage_hint() const;
    void toggle();
    void run_one(std::size_t row);
    void poll();
    void select(std::size_t target, std::size_t size);
    void toggle_unit();
    [[nodiscard]] int dial_range() const noexcept;
    [[nodiscard]] double dial_speed(bool writing) const noexcept;
    [[nodiscard]] const char *status() const noexcept;
    [[nodiscard]] const char *cache_mode() const noexcept;
    [[nodiscard]] std::string rate(double mbps) const;
    [[nodiscard]] std::string cell(std::size_t row, bool writing) const;

private:
    void refresh();
    bool refresh_targets();  // Whether the previously selected path is still available.
    DiskTestModel model_;
    IntSubject changed_{0};
    Result result_;
    Discover discover_;
    UsbMount mount_;
    std::string mount_message_;
    std::vector<StorageTarget> targets_ = discover_();
    std::uint32_t last_target_scan_     = lv_tick_get();
    std::size_t target_index_           = 0;
    std::size_t size_index_             = 1;
    ResultUnit unit_                    = ResultUnit::mbps;
};
}  // namespace disk_test
