#include "disk_test_view_model.hpp"

#include <algorithm>
#include <cstdio>

namespace disk_test {
void ViewModel::refresh()
{
    auto sample = model_.snapshot();
    if (sample.revision == result_.revision) return;
    result_ = std::move(sample);
    lv_subject_notify(changes());
}

void ViewModel::toggle()
{
    if (mounting()) {
        cancel_mount();
        return;
    }
    if (active(result_.phase)) {
        model_.stop();
    } else if (refresh_targets()) {
        if (target().state == TargetState::unmounted) {
            mount_message_ = mount_.start(target());
            lv_subject_notify(changes());
            return;
        }
        if (target().state != TargetState::ready) return;
        model_.start(target().path, file_sizes[size_index_], std::nullopt, target().mounted_dev);
    }
    refresh();
}

void ViewModel::run_one(std::size_t row)
{
    if (row >= workloads.size() || mounting() || active(result_.phase) || !refresh_targets() ||
        target().state != TargetState::ready)
        return;
    model_.start(target().path, file_sizes[size_index_], row, target().mounted_dev);
    refresh();
}

void ViewModel::poll()
{
    if (mounting()) {
        const auto before = mount_input();
        const auto prompt = mount_prompt();
        if (auto result = mount_.poll()) {
            const auto requested = target();
            refresh_targets();
            if (requested.same_volume(target()) && target().state == TargetState::unmounted)
                mount_message_ = result->empty() ? "Waiting for a visible USB mount point." : *result;
            lv_subject_notify(changes());
        } else if (before != mount_input() || prompt != mount_prompt()) {
            lv_subject_notify(changes());
        }
    } else if (active(result_.phase)) {
        refresh();
    } else if (lv_tick_elaps(last_target_scan_) >= 1000) {
        refresh_targets();
    }
}

void ViewModel::answer_mount(std::string_view answer)
{
    if (mount_.respond(answer)) lv_subject_notify(changes());
}

void ViewModel::cancel_mount()
{
    if (!mounting()) return;
    mount_.cancel();
    mount_message_ = "USB mount cancelled.";
    lv_subject_notify(changes());
}

bool ViewModel::refresh_targets()
{
    last_target_scan_ = lv_tick_get();
    auto discovered   = discover_();
    if (discovered == targets_) return true;

    const auto selected =
        std::find_if(discovered.begin(), discovered.end(), [&](const auto &t) { return t.same_volume(target()); });
    const bool unchanged = selected != discovered.end() && *selected == target();
    target_index_        = selected != discovered.end() ? static_cast<std::size_t>(selected - discovered.begin()) : 0;
    targets_             = std::move(discovered);
    if (unchanged) {
        lv_subject_notify(changes());
    } else {
        mount_message_.clear();
        model_.clear();
        refresh();
    }
    return unchanged;
}

std::string ViewModel::storage_hint() const
{
    if (mounting()) return "Mounting USB " + target().device + "…";
    if (!mount_message_.empty()) return mount_message_;
    std::string hint;
    for (const auto &volume : targets_) {
        if (volume.device.empty()) continue;
        if (!hint.empty()) hint += '\n';
        hint += volume.usb_status();
    }
    return hint;
}

void ViewModel::select(std::size_t target, std::size_t size)
{
    if (mounting() || active(result_.phase) || target >= targets_.size() || size >= file_sizes.size() ||
        (target_index_ == target && size_index_ == size))
        return;
    mount_message_.clear();
    target_index_ = target;
    size_index_   = size;
    model_.clear();
    refresh();
}

void ViewModel::toggle_unit()
{
    unit_ = unit_ == ResultUnit::mbps ? ResultUnit::iops : ResultUnit::mbps;
    lv_subject_notify(changes());
}

double ViewModel::dial_speed(bool writing) const noexcept
{
    if (result_.phase == (writing ? Phase::writing : Phase::reading)) return result_.live_mbps;
    const auto &row = result_.rows[result_.current];
    return (writing ? row.write : row.read).value_or(0.0);
}

int ViewModel::dial_range() const noexcept
{
    const double peak = std::max(dial_speed(true), dial_speed(false));
    for (int range : {100, 200, 500, 1000, 2000, 5000, 10000, 20000, 50000})
        if (peak <= range) return range;
    return 100000;
}

const char *ViewModel::status() const noexcept
{
    if (mounting()) return "Mounting";
    if (target().state == TargetState::unmounted) return "Not mounted";
    if (target().state != TargetState::ready) return "Unavailable";
    switch (result_.phase) {
        case Phase::idle:
            return "Ready";
        case Phase::preparing:
            return "Preparing";
        case Phase::writing:
            return "Writing";
        case Phase::reading:
            return "Reading";
        case Phase::stopping:
            return "Stopping";
        case Phase::stopped:
            return "Stopped";
        case Phase::complete:
            return "Complete";
        case Phase::failed:
            return "Failed";
    }
    return "";
}

std::string ViewModel::rate(double mbps) const
{
    if (mbps <= 0.0) return "—";
    char text[32];
    std::snprintf(text, sizeof(text), "%.1f", mbps);
    return text;
}

const char *ViewModel::cache_mode() const noexcept
{
    switch (result_.cache) {
        case CacheMode::direct:
            return "Direct I/O";
        case CacheMode::no_cache:
            return "Cache bypass requested";
        case CacheMode::buffered:
            return "Buffered I/O";
        case CacheMode::unknown:
            return "";
    }
    return "";
}

std::string ViewModel::cell(std::size_t row, bool writing) const
{
    const auto &value = writing ? result_.rows.at(row).write : result_.rows.at(row).read;
    if (!value) {
        if (result_.current == row && result_.phase == (writing ? Phase::writing : Phase::reading)) return "…";
        return "—";
    }
    char text[40];
    if (unit_ == ResultUnit::iops) {
        std::snprintf(text, sizeof(text), "%.0f", *value * 1'000'000 / workloads[row].block_bytes);
    } else {
        std::snprintf(text, sizeof(text), "%.2f", *value);
    }
    return text;
}
}  // namespace disk_test
