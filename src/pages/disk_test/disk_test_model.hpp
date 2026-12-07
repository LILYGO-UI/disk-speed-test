#pragma once

#include "workload.hpp"
#include <atomic>
#include <cstdint>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <sys/types.h>

namespace disk_test {

enum class Phase { idle, preparing, writing, reading, stopping, stopped, complete, failed };
bool active(Phase phase) noexcept;
enum class CacheMode { unknown, direct, no_cache, buffered };

struct Rates {
    std::optional<double> read, write;  // Only completed passes appear in the matrix.
};

struct Result {
    std::array<Rates, workloads.size()> rows{};
    Phase phase         = Phase::idle;
    CacheMode cache     = CacheMode::unknown;
    std::size_t current = 0;
    double live_mbps    = 0;
    int progress        = 0;
    std::string error;
    std::uint64_t revision = 0;
};

class DiskTestModel {
public:
    explicit DiskTestModel(int scratch_fd = -1) noexcept : scratch_fd_(scratch_fd)
    {
    }
    ~DiskTestModel();
    void start(const std::string &directory, unsigned size_mib, std::optional<std::size_t> only = std::nullopt,
               std::optional<dev_t> expected_volume = std::nullopt);
    void clear();
    void stop();
    [[nodiscard]] Result snapshot() const;

private:
    void run(const std::string &directory, unsigned size_mib, std::optional<std::size_t> only, Result sample,
             std::optional<dev_t> expected_volume);
    void replace_locked(Result next);
    int scratch_fd_;  // Optional borrowed, anonymous scratch file supplied by the on-board test.
    std::atomic_bool cancel_{false};
    mutable std::mutex mutex_;
    Result result_;
    std::string last_directory_;
    unsigned last_size_ = 0;
    std::thread worker_;
};

}  // namespace disk_test
