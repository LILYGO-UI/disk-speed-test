#include "self_test.hpp"
#include "pages/disk_test/disk_test_view.hpp"
#include <cm0/typography.h>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <stdexcept>
#include <sys/stat.h>
#include <thread>
#include <unistd.h>
#include <vector>

namespace {
using namespace disk_test;
void require(bool success, const char *message)
{
    if (!success) throw std::runtime_error(message);
}

bool shows(lv_obj_t *obj, const char *text)
{
    if (lv_obj_check_type(obj, &lv_label_class) && !std::strcmp(lv_label_get_text(obj), text)) return true;
    for (std::uint32_t i = 0; i < lv_obj_get_child_count(obj); ++i)
        if (shows(lv_obj_get_child(obj, i), text)) return true;
    return false;
}

int scratch_descriptor()
{
    const char *value = std::getenv("LILYGO_HIL_SCRATCH_FD");
    if (!value) return -1;
    char *end = nullptr;
    long fd   = std::strtol(value, &end, 10);
    struct stat st{};
    require(end != value && !*end && fd >= 3 && fd <= 65535 && ::fstat(fd, &st) == 0 && S_ISREG(st.st_mode) &&
                st.st_nlink == 0 && st.st_size == 0 && st.st_uid == ::geteuid(),
            "Expected a new anonymous scratch file");
    return static_cast<int>(fd);
}

void exercise(lv_obj_t *root, int fd)
{
    // The native harness supplies an anonymous file in its private mount namespace.
    const ViewModel::Discover scratch_target = [] {
        auto targets = storage_targets();
        targets.insert(targets.begin(), {TargetState::ready, "HIL scratch file", {}, {}, {}, {}});
        return targets;
    };
    ViewModel vm(fd, fd >= 0 ? scratch_target : storage_targets);
    View view(vm);
    view.create(root, "Disk Speed Test");
    auto widget = [&](const char *name) {
        auto *item = lv_obj_find_by_name(root, name);
        require(item != nullptr, name);
        return item;
    };
    for (const char *label : {"Run all", "Benchmark results", "Target folder", "File size", "Read", "Write"})
        require(shows(root, label), label);
    auto *size = widget("test_size");
    lv_dropdown_set_selected(size, 0);  // The 16 MiB pass fits the lab's per-file limit.
    lv_obj_send_event(size, LV_EVENT_VALUE_CHANGED, nullptr);
    lv_obj_send_event(widget("run_test"), LV_EVENT_CLICKED, nullptr);
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(140);
    auto finish         = [&] {
        while (active(vm.result().phase)) {
            require(std::chrono::steady_clock::now() < deadline, "Benchmark timed out");
            std::this_thread::sleep_for(std::chrono::milliseconds(30));
            vm.poll();
        }
        require(vm.result().phase == Phase::complete && vm.result().progress == 100 && shows(root, "Complete"),
                        "Incomplete benchmark");
    };
    finish();
    const auto first_run = vm.result().rows;
    for (std::size_t i = 0; i < workloads.size(); ++i) {
        auto &rates = vm.result().rows[i];
        require(rates.read && rates.write && std::isfinite(*rates.read) && std::isfinite(*rates.write) &&
                    *rates.read > 0 && *rates.write > 0,
                "Missing measurement");
        require(vm.cell(i, false) == lv_label_get_text(widget(("job_read_" + std::to_string(i)).c_str())) &&
                    vm.cell(i, true) == lv_label_get_text(widget(("job_write_" + std::to_string(i)).c_str())),
                "Result cell mismatch");
    }
    lv_obj_send_event(widget("result_unit"), LV_EVENT_CLICKED, nullptr);
    require(vm.unit() == ResultUnit::iops && std::llabs(std::stoll(lv_label_get_text(widget("job_read_3"))) -
                                                        std::llround(*vm.result().rows[3].read * 1e6 / 4096)) <= 1,
            "Incorrect IOPS display");
    lv_obj_send_event(widget("job_3"), LV_EVENT_CLICKED, nullptr);
    finish();
    require(vm.result().current == 3 && vm.result().rows[3].read && vm.result().rows[3].write,
            "Incomplete single workload");
    for (std::size_t i = 0; i < 3; ++i) {
        require(first_run[i].read == vm.result().rows[i].read && first_run[i].write == vm.result().rows[i].write,
                "Rerunning one workload changed other results");
    }
    lv_refr_now(nullptr);
    const char *keys[] = {"SEQ1M-Q8T1", "SEQ128K-Q32T1", "RND4K-Q32T16", "RND4K-Q1T1"};
    std::printf("{\"protocol\":\"lilygo-hil-self-test-v1\",\"checks\":{");
    for (auto key : keys) std::printf("\"%s\":\"PASS\",", key);
    std::printf("\"result-units\":\"PASS\",\"english-ui\":\"PASS\",\"single-rerun\":\"PASS\"},\"metrics\":{");
    for (std::size_t i = 0; i < workloads.size(); ++i)
        std::printf("%s\"%s\":{\"read_mbps\":%.6f,\"write_mbps\":%.6f}", i ? "," : "", keys[i], *first_run[i].read,
                    *first_run[i].write);
    std::puts("}}");
}
}  // namespace

int run_self_test()
{
    char go[8];
    if (!std::fgets(go, sizeof(go), stdin) || std::strcmp(go, "run\n") != 0) return 2;
    lv_init();
    auto *display = lv_display_create(480, 320);
    std::vector<std::uint32_t> buffer(480 * 48);
    lv_display_set_buffers(display, buffer.data(), nullptr, buffer.size() * sizeof(buffer[0]),
                           LV_DISPLAY_RENDER_MODE_PARTIAL);
    lv_display_set_flush_cb(display,
                            [](lv_display_t *d, const lv_area_t *, std::uint8_t *) { lv_display_flush_ready(d); });
    int status = 0;
    try {
        if (!std::getenv("LILYGO_DISK_TEST_DIR")) ::setenv("LILYGO_DISK_TEST_DIR", "/tmp", 1);
        exercise(lv_screen_active(), scratch_descriptor());
    } catch (const std::exception &e) {
        std::fprintf(stderr, "%s\n", e.what());
        status = 1;
    }
    lv_display_delete(display);
    lilygo_ui_fonts_deinit();
    lv_deinit();
    return status;
}
