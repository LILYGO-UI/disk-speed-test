#include "pages/disk_test/storage_targets.hpp"
#include "pages/disk_test/usb_mount.hpp"
#include <cassert>
#include <chrono>
#include <cstdio>
#include <thread>

using namespace disk_test;
using namespace std::chrono_literals;

static StorageTarget volume(const char *device)
{
    return {TargetState::unmounted, {}, device, "fixture", "vfat", {}};
}

static void wait_input(UsbMount &mount, MountInput input)
{
    const auto limit = std::chrono::steady_clock::now() + 4s;
    while (mount.input() != input) {
        if (const auto result = mount.poll()) {
            std::fprintf(stderr, "Fixture exited before challenge %d: %s\n", static_cast<int>(input), result->c_str());
            assert(false);
        }
        assert(std::chrono::steady_clock::now() < limit);
        std::this_thread::sleep_for(2ms);
    }
}

static std::string finish(UsbMount &mount)
{
    const auto limit = std::chrono::steady_clock::now() + 4s;
    while (true) {
        if (auto result = mount.poll()) return *result;
        assert(std::chrono::steady_clock::now() < limit);
        std::this_thread::sleep_for(2ms);
    }
}

int main()
{
    UsbMount mount;
    assert(mount.start(volume("/dev/test-allowed")).empty() && finish(mount).empty());
    assert(mount.start(volume("/dev/test-denied")).empty());
    assert(finish(mount).find("policy denied") != std::string::npos);
    assert(mount.start(volume("/dev/test-choice")).empty());
    wait_input(mount, MountInput::identity);
    assert(mount.prompt().find("Example admin") != std::string::npos);
    assert(!mount.respond("fixture-response"));
    assert(mount.respond("2"));
    wait_input(mount, MountInput::secret);
    assert(mount.prompt().find("Password:") != std::string::npos && mount.prompt().find('\x1b') == std::string::npos);
    assert(!mount.respond("line one\nline two"));
    assert(mount.respond("fixture-response") && finish(mount).empty());
    assert(!mount.pending() && mount.prompt().empty());
    assert(mount.start(volume("/dev/test-challenge")).empty());
    wait_input(mount, MountInput::secret);
    assert(mount.respond("rejected-fixture"));
    const auto result = finish(mount);
    assert(result.find("Authentication failed") != result.npos && result.find("rejected-fixture") == result.npos);
    assert(mount.start(volume("/dev/test-challenge")).empty());
    wait_input(mount, MountInput::secret);
    mount.cancel();
    assert(!mount.pending() && mount.input() == MountInput::none && !mount.respond("late-response"));
}
