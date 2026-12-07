#include "disk_test_model.hpp"
#include "benchmark_io.hpp"

#include <algorithm>
#include <cerrno>
#include <cstdlib>
#include <fcntl.h>
#include <filesystem>
#include <stdexcept>
#include <system_error>
#include <sys/statvfs.h>
#include <unistd.h>
#include <sys/stat.h>

namespace disk_test {
namespace {
constexpr std::size_t mib = 1024 * 1024;

void check_io(bool success, const char *operation)
{
    if (!success) throw std::system_error(errno, std::generic_category(), operation);
}

class ScratchFile {
public:
    ScratchFile(const std::string &directory, int supplied_fd)
    {
        if (supplied_fd >= 0) {
            fd = ::dup(supplied_fd);
            check_io(fd >= 0, "Could not open the test scratch file");
        } else {
            auto path = (std::filesystem::path(directory) / ".lilygo-speed-XXXXXX").string();
            fd        = ::mkstemp(path.data());
            check_io(fd >= 0, "Could not create the test file");
            // Keep the open descriptor for both passes. Even a process exit frees the file.
            if (::unlink(path.c_str()) != 0) {
                const int error = errno;
                ::close(fd);
                throw std::system_error(error, std::generic_category(), "Could not unlink the test file");
            }
        }
#ifdef O_DIRECT
        const int flags = ::fcntl(fd, F_GETFL);
        if (flags >= 0 && ::fcntl(fd, F_SETFL, flags | O_DIRECT) == 0) cache = CacheMode::direct;
#elif defined(F_NOCACHE)
        if (::fcntl(fd, F_NOCACHE, 1) == 0) cache = CacheMode::no_cache;
#endif
    }
    ~ScratchFile()
    {
        ::close(fd);
    }
    ScratchFile(const ScratchFile &)            = delete;
    ScratchFile &operator=(const ScratchFile &) = delete;
    int fd;
    CacheMode cache = CacheMode::buffered;
};

void check_space(const std::string &directory, std::uint64_t bytes, int fd)
{
    struct statvfs space{};
    check_io((fd >= 0 ? ::fstatvfs(fd, &space) : ::statvfs(directory.c_str(), &space)) == 0,
             "Could not check free space");
    if (space.f_frsize == 0 || space.f_bavail < (bytes + 8 * mib + space.f_frsize - 1) / space.f_frsize)
        throw std::runtime_error("Insufficient free space in the target folder.");
}
}  // namespace

bool active(Phase phase) noexcept
{
    return phase == Phase::preparing || phase == Phase::writing || phase == Phase::reading || phase == Phase::stopping;
}

DiskTestModel::~DiskTestModel()
{
    cancel_.store(true);
    if (worker_.joinable()) worker_.join();
}

Result DiskTestModel::snapshot() const
{
    std::lock_guard<std::mutex> lock(mutex_);
    return result_;
}

void DiskTestModel::replace_locked(Result next)
{
    next.revision = result_.revision + 1;
    result_       = std::move(next);
}

void DiskTestModel::clear()
{
    std::lock_guard<std::mutex> lock(mutex_);
    if (!active(result_.phase)) replace_locked({});
}

void DiskTestModel::start(const std::string &directory, unsigned size_mib, std::optional<std::size_t> only,
                          std::optional<dev_t> expected_volume)
{
    if (active(snapshot().phase)) return;
    if (worker_.joinable()) worker_.join();
    std::lock_guard<std::mutex> lock(mutex_);
    Result next;
    if (directory.empty() || size_mib == 0 || size_mib > 256 || (only && *only >= workloads.size())) {
        next.phase = Phase::failed;
        next.error = "Invalid target folder, workload, or file size.";
        replace_locked(std::move(next));
        return;
    }
    if (only && directory == last_directory_ && size_mib == last_size_) {
        next.rows        = result_.rows;
        next.rows[*only] = {};
    }
    last_directory_ = directory;
    last_size_      = size_mib;
    cancel_.store(false);
    next.current = only.value_or(0);
    next.phase   = Phase::preparing;
    replace_locked(std::move(next));
    try {
        worker_ = std::thread(&DiskTestModel::run, this, directory, size_mib, only, result_, expected_volume);
    } catch (const std::system_error &error) {
        result_.phase = Phase::failed;
        result_.error = error.what();
    }
}

void DiskTestModel::stop()
{
    std::lock_guard<std::mutex> lock(mutex_);
    if (active(result_.phase)) {
        cancel_.store(true);
        result_.phase = Phase::stopping;
        ++result_.revision;
    }
}

void DiskTestModel::run(const std::string &directory, unsigned size_mib, std::optional<std::size_t> only, Result sample,
                        std::optional<dev_t> expected_volume)
{
    auto publish = [&] {
        std::lock_guard<std::mutex> lock(mutex_);
        if (!cancel_.load()) replace_locked(sample);
    };
    try {
        const std::uint64_t bytes = std::uint64_t{size_mib} * mib;
        auto target               = directory;
        struct DirectoryHandle {
            int fd = -1;
            ~DirectoryHandle()
            {
                if (fd >= 0) ::close(fd);
            }
        } anchor;
        if (expected_volume && scratch_fd_ < 0) {
#ifdef O_PATH
            // Creating the scratch file needs write and search access, not directory listing permission.
            anchor.fd = ::open(directory.c_str(), O_PATH | O_DIRECTORY | O_CLOEXEC);
#else
            anchor.fd = ::open(directory.c_str(), O_RDONLY | O_DIRECTORY | O_CLOEXEC);
#endif
            struct stat st{};
            if (anchor.fd < 0 || ::fstat(anchor.fd, &st) != 0 || st.st_dev != *expected_volume)
                throw std::runtime_error("The selected USB mount is no longer available.");
            // Linux keeps the directory descriptor on the selected filesystem through unmounts.
            target = "/proc/self/fd/" + std::to_string(anchor.fd);
        }
        check_space(target, bytes, scratch_fd_);
        ScratchFile file(target, scratch_fd_);
        sample.cache = file.cache;
        publish();
        prepare_file(file.fd, size_mib, cancel_);
        const auto first = only.value_or(0);
        const auto count = only ? 1U : workloads.size();
        unsigned passes  = 0;
        for (auto row = first; row < first + count && !cancel_.load(); ++row) {
            sample.current = row;
            for (const bool writing : {false, true}) {
                if (cancel_.load()) break;
                sample.phase     = writing ? Phase::writing : Phase::reading;
                sample.live_mbps = 0;
                publish();
                const auto measured =
                    run_pass(file.fd, workloads[row], bytes, writing, cancel_, [&](auto done, double rate) {
                        sample.live_mbps = rate;
                        sample.progress  = static_cast<int>(100 * (passes * bytes + done) / (2 * count * bytes));
                        sample.progress  = std::min(sample.progress, 99);
                        publish();
                    });
                if (cancel_.load()) break;
                (writing ? sample.rows[row].write : sample.rows[row].read) = measured;
                ++passes;
                sample.progress = static_cast<int>(100 * passes / (2 * count));
            }
        }
        sample.phase = Phase::complete;
    } catch (const std::exception &error) {
        sample.phase = Phase::failed;
        sample.error = error.what();
    }
    std::lock_guard<std::mutex> lock(mutex_);
    if (cancel_.load()) sample.phase = Phase::stopped;
    sample.live_mbps = 0;
    replace_locked(std::move(sample));
}
}  // namespace disk_test
