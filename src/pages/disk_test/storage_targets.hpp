#pragma once

#include <optional>
#include <string>
#include <sys/types.h>
#include <vector>

namespace disk_test {
enum class TargetState { ready, unmounted, no_block, no_media, unidentified, read_only, no_write_access, inaccessible };

struct StorageTarget {
    TargetState state = TargetState::ready;
    std::string path;  // Only ready targets are passed to the benchmark.
    std::string device, media_id, filesystem;
    std::optional<dev_t> mounted_dev;

    bool operator==(const StorageTarget &other) const;
    bool same_volume(const StorageTarget &other) const;
    std::string label() const;
    std::string usb_status() const;
};

struct UsbBlock {
    std::string device, disk, media_id, usage, filesystem;
    bool has_media, read_only;
    bool has_block_device = true;
};
struct MountPoint {
    std::string source, directory;
    bool read_only;
    std::optional<dev_t> mount_dev = {};
};

std::vector<StorageTarget> storage_targets();
std::vector<StorageTarget> collect_targets(const std::vector<std::string> &folders, const std::vector<UsbBlock> &usb,
                                           const std::vector<MountPoint> &mounts);
}  // namespace disk_test
