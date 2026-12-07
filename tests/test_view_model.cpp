#include "pages/disk_test/disk_test_view_model.hpp"
#include <algorithm>
#include <cassert>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <thread>
#include <unistd.h>

using namespace disk_test;
namespace {
std::vector<StorageTarget> discovered;
void check_usb_selection(const std::string &mounted)
{
    const StorageTarget local{TargetState::ready, "/tmp", {}, {}, {}, {}};
    StorageTarget usb{TargetState::unidentified, {}, "/dev/sdz1", "volume1", {}, {}};
    discovered = {local, usb};
    ViewModel vm(-1, [] { return discovered; });
    vm.select(1, 0);
    vm.toggle();
    vm.run_one(0);
    assert(vm.result().phase == Phase::idle && vm.storage_hint().find("No mountable filesystem") != std::string::npos);
    usb.state         = TargetState::unmounted;
    usb.filesystem    = "exfat";
    discovered.back() = usb;
    lv_tick_inc(1000);
    vm.poll();
    assert(vm.target_index() == 1 && vm.target().state == TargetState::unmounted);
    vm.run_one(0);
    assert(vm.result().phase == Phase::idle);
    usb.state         = TargetState::ready;
    usb.path          = mounted;
    discovered.back() = usb;
    lv_tick_inc(1000);
    vm.poll();
    assert(vm.target().path == mounted && vm.result().phase == Phase::idle);
    // Another drive may reuse the same path and kernel node before the next poll.
    discovered.back().media_id = "volume2";
    vm.toggle();
    assert(vm.target_index() == 0 && vm.result().phase == Phase::idle);
}
}  // namespace

int main()
{
    const auto temp = std::filesystem::temp_directory_path();
    setenv("LILYGO_DISK_TEST_DIR", temp.c_str(), 1);
    auto added_path = (temp / "disk-speed-test-target-refresh-XXXXXX").string();
    assert(::mkdtemp(added_path.data()));
    lv_init();
    {
        ViewModel vm;
        assert(vm.targets().front().path == temp.string());
        assert(vm.result().phase == Phase::idle && vm.rate(0) == "—");

        setenv("LILYGO_DISK_TEST_DIR", added_path.c_str(), 1);
        lv_tick_inc(1000);
        vm.poll();
        assert(std::find_if(vm.targets().begin(), vm.targets().end(),
                            [&](const auto &t) { return t.path == added_path; }) != vm.targets().end());
        assert(vm.target().path == temp.string());

        vm.select(0, 0);
        assert(vm.target().path == added_path);
        assert(file_sizes[vm.size_index()] == 16);
        vm.run_one(3);
        vm.select(0, 2);
        assert(vm.size_index() == 0);
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(30);
        while (active(vm.result().phase)) {
            assert(std::chrono::steady_clock::now() < deadline);
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
            vm.poll();
        }
        assert(vm.result().phase == Phase::complete && vm.result().current == 3);
        assert(vm.cell(0, true) == "—" && vm.cell(2, false) == "—");
        assert(vm.dial_speed(false) == *vm.result().rows[3].read);
        const auto mbps = vm.cell(3, false);
        assert(std::abs(std::stod(mbps) - vm.dial_speed(false)) < 0.006);
        vm.toggle_unit();
        assert(std::stoll(vm.cell(3, false)) == std::llround(vm.dial_speed(false) * 1e6 / 4096));
        vm.toggle_unit();
        assert(vm.cell(3, false) == mbps);
        setenv("LILYGO_DISK_TEST_DIR", temp.c_str(), 1);
        vm.toggle();  // A drive removed just before Run must not start a benchmark on the fallback.
        assert(vm.target().path == temp.string());
        assert(vm.result().phase == Phase::idle && vm.cell(3, false) == "—");
    }
    check_usb_selection(added_path);
    lv_deinit();
    std::filesystem::remove(added_path);
}
