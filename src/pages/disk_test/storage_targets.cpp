#include "storage_targets.hpp"

#include <algorithm>
#include <cerrno>
#include <cstdlib>
#include <filesystem>
#include <memory>
#include <set>
#include <sys/stat.h>
#include <tuple>
#include <unistd.h>
#ifdef __linux__
#include <mntent.h>
#endif
#ifdef DISK_TEST_UDEV
#include <libmount/libmount.h>
#if __has_include(<libudev.h>)
#include <libudev.h>
#else
// The K230 SDK supplies the public libudev.so.1 ABI without its development header.
extern "C" {
struct udev;
struct udev_device;
udev *udev_new();
udev *udev_unref(udev *);
udev_device *udev_device_new_from_syspath(udev *, const char *);
udev_device *udev_device_unref(udev_device *);
udev_device *udev_device_get_parent_with_subsystem_devtype(udev_device *, const char *, const char *);
const char *udev_device_get_devnode(udev_device *);
const char *udev_device_get_property_value(udev_device *, const char *);
const char *udev_device_get_sysattr_value(udev_device *, const char *);
const char *udev_device_get_syspath(udev_device *);
}
#endif
#endif

namespace disk_test {
namespace fs = std::filesystem;
namespace {
bool media_directory(const std::string &path)
{
    for (const std::string base : {"/mnt", "/media", "/run/media"})
        if (path == base || path.rfind(base + "/", 0) == 0) return true;
    return false;
}

std::optional<dev_t> writable_directory(const std::string &path)
{
    struct stat st{};
    if (path.empty() || path.front() != '/' || path.find_first_of("\r\n") != path.npos ||
        ::stat(path.c_str(), &st) != 0 || !S_ISDIR(st.st_mode) || ::access(path.c_str(), W_OK | X_OK) != 0)
        return {};
    return st.st_dev;
}

TargetState mounted_state(const MountPoint &mount, const UsbBlock &block, std::optional<dev_t> &device)
{
    device.reset();
    if (mount.read_only || block.read_only) return TargetState::read_only;
    struct stat st{};
    if (::stat(mount.directory.c_str(), &st) != 0)
        return errno == EACCES || errno == EPERM ? TargetState::no_write_access : TargetState::inaccessible;
    if (!S_ISDIR(st.st_mode) || (mount.mount_dev && *mount.mount_dev != st.st_dev)) return TargetState::inaccessible;
    if (::access(mount.directory.c_str(), W_OK | X_OK) != 0) {
        if (errno == EROFS) return TargetState::read_only;
        return errno == EACCES || errno == EPERM ? TargetState::no_write_access : TargetState::inaccessible;
    }
    device = st.st_dev;
    return TargetState::ready;
}

#ifdef DISK_TEST_UDEV
std::string text(const char *value)
{
    return value ? value : "";
}

std::vector<UsbBlock> usb_blocks()
{
    std::vector<UsbBlock> blocks;
    std::set<std::string> readers;
    std::unique_ptr<udev, decltype(&udev_unref)> ctx(udev_new(), udev_unref);
    if (!ctx) return blocks;
    std::error_code ec;
    for (fs::directory_iterator it("/sys/class/block", ec), end; !ec && it != end; it.increment(ec)) {
        std::error_code err;
        const auto path = fs::canonical(it->path(), err);
        if (err) continue;
        std::unique_ptr<udev_device, decltype(&udev_device_unref)> dev(
            udev_device_new_from_syspath(ctx.get(), path.c_str()), udev_device_unref);
        if (!dev) continue;
        auto *reader = udev_device_get_parent_with_subsystem_devtype(dev.get(), "usb", "usb_device");
        if (!reader) continue;
        readers.insert(text(udev_device_get_syspath(reader)));
        auto *disk = udev_device_get_parent_with_subsystem_devtype(dev.get(), "block", "disk");
        if (!disk) disk = dev.get();  // A filesystem can occupy the whole drive.
        const auto node = text(udev_device_get_devnode(dev.get()));
        if (node.empty()) continue;
        const auto sectors = text(udev_device_get_sysattr_value(dev.get(), "size"));
        const auto id      = text(udev_device_get_syspath(disk)) + ":" +
                        text(udev_device_get_sysattr_value(disk, "diskseq")) + ":" +
                        text(udev_device_get_property_value(dev.get(), "ID_FS_UUID"));
        blocks.push_back({node, text(udev_device_get_devnode(disk)), id,
                          text(udev_device_get_property_value(dev.get(), "ID_FS_USAGE")),
                          text(udev_device_get_property_value(dev.get(), "ID_FS_TYPE")),
                          !sectors.empty() && sectors != "0",
                          text(udev_device_get_sysattr_value(dev.get(), "ro")) == "1"});
    }
    // USB enumeration can precede a block device, e.g. a bridge without media.
    for (fs::directory_iterator it("/sys/bus/usb/devices", ec), end; !ec && it != end; it.increment(ec)) {
        if (it->path().filename().string().find(':') == std::string::npos) continue;
        std::error_code err;
        const auto path = fs::canonical(it->path(), err);
        if (err) continue;
        std::unique_ptr<udev_device, decltype(&udev_device_unref)> iface(
            udev_device_new_from_syspath(ctx.get(), path.c_str()), udev_device_unref);
        if (!iface || text(udev_device_get_sysattr_value(iface.get(), "bInterfaceClass")) != "08") continue;
        auto *reader = udev_device_get_parent_with_subsystem_devtype(iface.get(), "usb", "usb_device");
        if (!reader) continue;
        const auto id = text(udev_device_get_syspath(reader));
        if (!readers.insert(id).second) continue;
        const auto name = text(udev_device_get_sysattr_value(reader, "idVendor")) + ":" +
                          text(udev_device_get_sysattr_value(reader, "idProduct"));
        blocks.push_back({name, name, id, {}, {}, false, false, false});
    }
    std::sort(blocks.begin(), blocks.end(), [](const auto &a, const auto &b) { return a.device < b.device; });
    return blocks;
}
#endif
}  // namespace

bool StorageTarget::operator==(const StorageTarget &other) const
{
    return std::tie(state, path, device, media_id, filesystem, mounted_dev) ==
           std::tie(other.state, other.path, other.device, other.media_id, other.filesystem, other.mounted_dev);
}

bool StorageTarget::same_volume(const StorageTarget &other) const
{
    if (!device.empty() || !other.device.empty()) return device == other.device && media_id == other.media_id;
    return path == other.path;
}

std::string StorageTarget::label() const
{
    if (device.empty()) return path;
    if (state == TargetState::ready) return "USB " + device + "  " + path;
    if (state == TargetState::unmounted) return "USB " + device + " (" + filesystem + ", not mounted)";
    return usb_status();
}

std::string StorageTarget::usb_status() const
{
    if (device.empty()) return {};
    const auto prefix = "USB " + device + " · ";
    switch (state) {
        case TargetState::ready:
            return prefix + path;
        case TargetState::unmounted:
            return prefix + filesystem + " · Select this volume, then tap Mount USB.";
        case TargetState::no_block:
            return prefix + "Reader detected, no block device";
        case TargetState::no_media:
            return prefix + "No media in reader";
        case TargetState::unidentified:
            return prefix + "No mountable filesystem detected";
        case TargetState::read_only:
            return prefix + "Read-only volume";
        case TargetState::no_write_access:
            return prefix + "Mounted at " + path + ". Your account needs write access to this folder.";
        case TargetState::inaccessible:
            return prefix + "Mount no longer accessible at " + path;
    }
    return {};
}

std::vector<StorageTarget> collect_targets(const std::vector<std::string> &folders, const std::vector<UsbBlock> &usb,
                                           const std::vector<MountPoint> &mounts)
{
    std::vector<StorageTarget> result;
    auto add_folder = [&](const std::string &path) {
        if (!writable_directory(path)) return;
        if (std::none_of(result.begin(), result.end(), [&](const auto &t) { return t.path == path; }))
            result.push_back({TargetState::ready, path, {}, {}, {}, {}});
    };
    for (const auto &path : folders) add_folder(path);
    if (result.empty()) add_folder("/tmp");
    for (const auto &mount : mounts) {
        if (mount.read_only || !media_directory(mount.directory)) continue;
        if (std::none_of(usb.begin(), usb.end(), [&](const auto &b) { return b.device == mount.source; }))
            add_folder(mount.directory);
    }
    for (const auto &b : usb) {
        if (b.device == b.disk && std::any_of(usb.begin(), usb.end(),
                                              [&](const auto &p) { return p.disk == b.disk && p.device != b.device; }))
            continue;
        StorageTarget t{TargetState::unidentified, {}, b.device, b.media_id, b.filesystem, {}};
        if (!b.has_block_device)
            t.state = TargetState::no_block;
        else if (!b.has_media)
            t.state = TargetState::no_media;
        else if (b.read_only)
            t.state = TargetState::read_only;
        else if (b.usage == "filesystem" && !b.filesystem.empty())
            t.state = TargetState::unmounted;
        for (const auto &m : mounts) {
            if (m.source != b.device || m.directory.find_first_of("\r\n") != std::string::npos) continue;
            t.path = m.directory;
            t.state = mounted_state(m, b, t.mounted_dev);
            if (t.state == TargetState::ready) break;
        }
        auto existing = std::find_if(result.begin(), result.end(),
                                     [&](const auto &r) { return !t.path.empty() && r.path == t.path; });
        if (existing != result.end())
            *existing = std::move(t);
        else
            result.push_back(std::move(t));
    }
    if (result.empty()) result.push_back({TargetState::inaccessible, "/tmp", {}, {}, {}, {}});
    return result;
}

std::vector<StorageTarget> storage_targets()
{
    std::vector<std::string> folders;
    if (const auto *custom = std::getenv("LILYGO_DISK_TEST_DIR")) folders.emplace_back(custom);
    if (const auto *home = std::getenv("HOME")) folders.emplace_back(home);
    std::error_code ec;
    folders.push_back(fs::temp_directory_path(ec).string());
    std::vector<MountPoint> mounts;
#ifdef DISK_TEST_UDEV
    // mountinfo provides the filesystem device ID even for a FUSE-backed volume.
    std::unique_ptr<libmnt_table, decltype(&mnt_free_table)> table(mnt_new_table_from_file("/proc/self/mountinfo"),
                                                                   mnt_free_table);
    std::unique_ptr<libmnt_iter, decltype(&mnt_free_iter)> iter(mnt_new_iter(MNT_ITER_FORWARD), mnt_free_iter);
    libmnt_fs *entry;
    while (table && iter && mnt_table_next_fs(table.get(), iter.get(), &entry) == 0) {
        auto source = text(mnt_fs_get_source(entry));
        auto path   = text(mnt_fs_get_target(entry));
        if (source.rfind("/dev/", 0) == 0) {
            auto real = fs::canonical(source, ec);
            if (!ec) source = real.string();
        } else if (!media_directory(path))
            continue;
        mounts.push_back({source, path, mnt_fs_match_options(entry, "ro") == 1, mnt_fs_get_devno(entry)});
    }
#elif defined(__linux__)
    if (auto *table = ::setmntent("/proc/self/mounts", "r")) {
        while (auto *m = ::getmntent(table)) {
            std::string source(m->mnt_fsname);
            if (source.rfind("/dev/", 0) == 0) {
                auto canonical = fs::canonical(source, ec);
                if (!ec) source = canonical.string();
            } else if (!media_directory(m->mnt_dir))
                continue;
            mounts.push_back({source, m->mnt_dir, ::hasmntopt(m, "ro") != nullptr});
        }
        ::endmntent(table);
    }
#elif defined(__APPLE__)
    for (fs::directory_iterator it("/Volumes", ec), end; !ec && it != end; it.increment(ec))
        folders.push_back(it->path().string());
#endif
#ifdef DISK_TEST_UDEV
    return collect_targets(folders, usb_blocks(), mounts);
#else
    return collect_targets(folders, {}, mounts);
#endif
}
}  // namespace disk_test
