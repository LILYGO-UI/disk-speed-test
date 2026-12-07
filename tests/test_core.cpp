#include "pages/disk_test/disk_test_model.hpp"
#include "pages/disk_test/benchmark_io.hpp"

#include <algorithm>
#include <cassert>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <thread>
#include <sys/stat.h>
#include <unistd.h>

using namespace disk_test;
namespace fs = std::filesystem;

Result finish(DiskTestModel &model)
{
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(30);
    auto sample         = model.snapshot();
    int previous        = 0;
    while (active(sample.phase)) {
        assert(sample.progress >= previous && sample.progress <= 100);
        previous = sample.progress;
        assert(std::chrono::steady_clock::now() < deadline);
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
        sample = model.snapshot();
    }
    return sample;
}

void check_offsets()
{
    constexpr unsigned sizes[]    = {1048576, 131072, 4096, 4096};
    constexpr unsigned depths[]   = {8, 32, 32, 1};
    constexpr unsigned threads[]  = {1, 1, 16, 1};
    constexpr std::uint64_t bytes = 8 * 1048576;
    for (std::size_t i = 0; i < workloads.size(); ++i) {
        const auto &job = workloads[i];
        assert(job.block_bytes == sizes[i] && job.queue_depth == depths[i] && job.threads == threads[i]);
        assert(job.random == (i >= 2));
        auto offsets = block_order(job, bytes, false);
        assert(offsets.size() * job.block_bytes == bytes);
        assert(std::is_sorted(offsets.begin(), offsets.end()) == !job.random);
        if (job.random) assert(offsets != block_order(job, bytes, true));
        std::sort(offsets.begin(), offsets.end());
        for (std::uint32_t j = 0; j < offsets.size(); ++j) assert(offsets[j] == j);
    }
}

// The first word of each page identifies its file offset. Verify that simultaneous random writes
// covered the file exactly where requested, independently of the throughput counters.
void check_queued_writes(const fs::path &directory)
{
    auto path = (directory / "queue-test-XXXXXX").string();
    int fd    = ::mkstemp(path.data());
    assert(fd >= 0 && ::unlink(path.c_str()) == 0);
    constexpr std::uint64_t bytes = 2 * 1048576;
    std::atomic_bool cancel{false};
    const auto rate = run_pass(fd, workloads[2], bytes, true, cancel, [](std::uint64_t, double) {});
    assert(rate > 0 && ::lseek(fd, 0, SEEK_END) == bytes);
    for (std::uint64_t offset = 0; offset < bytes; offset += 4096) {
        std::uint64_t tag;
        assert(::pread(fd, &tag, sizeof(tag), offset) == sizeof(tag));
        assert(tag == offset);
    }
    assert(::close(fd) == 0);
}

int main()
{
    check_offsets();
    auto pattern = (fs::temp_directory_path() / "disk-speed-tests-XXXXXX").string();
    assert(::mkdtemp(pattern.data()));
    fs::path directory(pattern);
    check_queued_writes(directory);
    const auto sentinel = directory / "keep";
    std::ofstream(sentinel) << "untouched";
    {
        DiskTestModel model;
        assert(model.snapshot().phase == Phase::idle);
        struct stat st{};
        assert(::stat(pattern.c_str(), &st) == 0);
        model.start(pattern, 1, 3, st.st_dev ^ 1);
        auto removed = finish(model);
        assert(removed.phase == Phase::failed && removed.error.find("USB mount") != std::string::npos);
#ifdef __linux__
        model.start(pattern, 1, 3, st.st_dev);
        assert(finish(model).phase == Phase::complete);
#endif
        model.start(pattern, 8);
        const auto all = finish(model);
        assert(all.phase == Phase::complete && all.progress == 100);
        for (const auto &row : all.rows) {
            assert(row.read && row.write && std::isfinite(*row.read) && std::isfinite(*row.write));
            assert(*row.read > 0 && *row.write > 0);
        }
        model.start(pattern, 8, 2);
        const auto one = finish(model);
        assert(one.phase == Phase::complete && one.current == 2);
        for (std::size_t i : {0, 1, 3}) {
            assert(one.rows[i].read == all.rows[i].read && one.rows[i].write == all.rows[i].write);
        }
        model.start((directory / "missing").string(), 1);
        const auto failed = finish(model);
        assert(failed.phase == Phase::failed && !failed.error.empty());
        for (const auto &row : failed.rows) assert(!row.read && !row.write);
        model.start(pattern, 256, 3);
        model.stop();
        auto stopped = finish(model);
        assert(stopped.phase == Phase::stopped && !stopped.rows[3].write);
        model.start(pattern, 1, 3);
        const auto again = finish(model);
        assert(again.phase == Phase::complete && again.rows[3].read && again.rows[3].write);
        model.start(pattern, 1, workloads.size());
        assert(model.snapshot().phase == Phase::failed);
        model.start(pattern, 1);  // Closing the app joins the worker and releases the temporary file.
    }
    std::string contents;
    std::ifstream(sentinel) >> contents;
    assert(contents == "untouched");
    assert(std::distance(fs::directory_iterator(directory), fs::directory_iterator{}) == 1);
    fs::remove(sentinel);
    fs::remove(directory);
}
