#include "pages/disk_test/storage_targets.hpp"
#include <cassert>
#include <cstdlib>
#include <filesystem>
#include <sys/stat.h>
#include <unistd.h>

using namespace disk_test;
namespace fs = std::filesystem;

int main()
{
    auto path = (fs::temp_directory_path() / "USB volume XXXXXX").string();
    assert(::mkdtemp(path.data()));
    struct stat st{};
    assert(::stat(path.c_str(), &st) == 0);
    const std::vector<std::string> folders{fs::temp_directory_path().string()};
    const UsbBlock reader{"05e3:0747", "05e3:0747", "usb-port", "", "", false, false, false};
    const UsbBlock disk{"/dev/sdz", "/dev/sdz", "diskseq1", "", "", true, false};
    const UsbBlock part{"/dev/sdz1", "/dev/sdz", "diskseq1:1234", "filesystem", "exfat", true, false};
    assert(collect_targets(folders, {reader}, {}).back().state == TargetState::no_block);
    assert(collect_targets(folders, {disk}, {}).back().state == TargetState::unidentified);
    auto empty      = disk;
    empty.has_media = false;
    assert(collect_targets(folders, {empty}, {}).back().state == TargetState::no_media);
    auto whole       = disk;
    whole.usage      = "filesystem";
    whole.filesystem = "vfat";
    assert(collect_targets(folders, {whole}, {}).back().state == TargetState::unmounted);
    auto encrypted  = part;
    encrypted.usage = "crypto";
    assert(collect_targets(folders, {disk, encrypted}, {}).back().state == TargetState::unidentified);
    const auto pending = collect_targets(folders, {disk, part}, {});
    assert(pending.size() == 2 && pending.back().device == part.device &&
           pending.back().state == TargetState::unmounted);
    const MountPoint mount{part.device, path, false, st.st_dev};
    const auto ready = collect_targets(folders, {disk, part}, {mount});
    assert(ready.back().same_volume(pending.back()) && ready.back().state == TargetState::ready &&
           ready.back().path == path);
    assert(ready.back().mounted_dev == st.st_dev && ready.back().label().find(path) != std::string::npos);
    auto ro      = mount;
    ro.read_only = true;
    assert(collect_targets(folders, {part}, {ro}).back().state == TargetState::read_only);
    auto removed      = mount;
    removed.mount_dev = st.st_dev ^ 1;
    assert(collect_targets(folders, {part}, {removed}).back().state == TargetState::inaccessible);
    if (::geteuid() != 0) {
        assert(::chmod(path.c_str(), 0500) == 0);
        auto denied = collect_targets(folders, {part}, {mount}).back();
        assert(denied.state == TargetState::no_write_access && !denied.mounted_dev);
        assert(denied.usb_status().find(path) != std::string::npos);
        assert(::chmod(path.c_str(), 0700) == 0);
    }
    assert(fs::remove(path));
    assert(collect_targets(folders, {part}, {mount}).back().state == TargetState::inaccessible);
}
