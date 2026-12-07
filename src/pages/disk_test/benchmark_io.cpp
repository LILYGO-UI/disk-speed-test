#include "benchmark_io.hpp"

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <future>
#include <memory>
#include <numeric>
#include <random>
#include <system_error>
#include <thread>
#include <unistd.h>
#ifdef __linux__
#include <linux/aio_abi.h>
#include <sys/syscall.h>
#else
#include <aio.h>
#include <signal.h>
#endif

namespace disk_test {
namespace {
using Clock                  = std::chrono::steady_clock;
constexpr unsigned max_depth = [] {
    unsigned depth = 1;
    for (const auto &job : workloads) depth = std::max(depth, job.queue_depth);
    return depth;
}();
constexpr std::size_t mib = 1024 * 1024;

void io_error(int error, const char *operation)
{
    throw std::system_error(error, std::generic_category(), operation);
}

using Buffer = std::unique_ptr<unsigned char, decltype(&std::free)>;
Buffer make_buffer(std::size_t bytes, bool writing, unsigned seed)
{
    void *memory = nullptr;
    if (int error = ::posix_memalign(&memory, 4096, bytes)) io_error(error, "Could not allocate the I/O buffer");
    Buffer buffer(static_cast<unsigned char *>(memory), &std::free);
    if (writing) {
        std::mt19937 noise(seed);
        auto *words = reinterpret_cast<std::uint32_t *>(buffer.get());
        std::generate_n(words, bytes / sizeof(*words), [&] { return noise(); });
    } else {
        std::memset(buffer.get(), 0, bytes);
    }
    return buffer;
}

void tag_pages(unsigned char *data, std::size_t bytes, std::uint64_t offset)
{
    for (std::size_t page = 0; page < bytes; page += 4096) {
        const auto tag = offset + page;
        std::memcpy(data + page, &tag, sizeof(tag));
    }
}

void sync_file(int fd)
{
    int rc;
    do {
        rc = ::fsync(fd);
    } while (rc < 0 && errno == EINTR);
    if (rc < 0) io_error(errno, "Could not sync the test file");
}

void blocking_io(int fd, unsigned char *data, std::size_t bytes, off_t offset, bool writing)
{
    ssize_t count;
    do {
        count = writing ? ::pwrite(fd, data, bytes, offset) : ::pread(fd, data, bytes, offset);
    } while (count < 0 && errno == EINTR);
    if (count < 0) io_error(errno, writing ? "Could not write to the test file" : "Could not read the test file");
    if (static_cast<std::size_t>(count) != bytes) io_error(EIO, "Incomplete block transfer");
}

// One queue per issuing thread, with a private, aligned buffer for each in-flight request.
class RequestQueue {
public:
    RequestQueue(int fd, const Workload &job, bool writing, unsigned worker)
        : fd_(fd),
          job_(job),
          writing_(writing),
          buffer_(make_buffer(job.queue_depth * job.block_bytes, writing, 12345 + worker))
    {
#ifdef __linux__
        if (job_.queue_depth > 1 && ::syscall(SYS_io_setup, job_.queue_depth, &context_) < 0)
            io_error(errno, "Could not create the async I/O queue");
#endif
    }
    ~RequestQueue()
    {
#ifdef __linux__
        // Also waits for outstanding operations if the pass exits on an error.
        if (context_) {
            while (::syscall(SYS_io_destroy, context_) < 0 && errno == EINTR) {
            }
        }
#endif
    }
    RequestQueue(const RequestQueue &)            = delete;
    RequestQueue &operator=(const RequestQueue &) = delete;

    void transfer(const std::uint32_t *blocks, unsigned count)
    {
        for (unsigned i = 0; i < count; ++i) {
            auto *data        = buffer_.get() + i * job_.block_bytes;
            const auto offset = static_cast<off_t>(blocks[i] * static_cast<std::uint64_t>(job_.block_bytes));
            if (writing_) tag_pages(data, job_.block_bytes, offset);
            if (job_.queue_depth == 1) {
                blocking_io(fd_, data, job_.block_bytes, offset, writing_);
                return;
            }
            auto &request = requests_[i];
            request       = {};
#ifdef __linux__
            request.aio_lio_opcode = writing_ ? IOCB_CMD_PWRITE : IOCB_CMD_PREAD;
            request.aio_fildes     = fd_;
            request.aio_buf        = reinterpret_cast<std::uintptr_t>(data);
            pointers_[i]           = &request;
#else
            request.aio_fildes                = fd_;
            request.aio_buf                   = data;
            request.aio_sigevent.sigev_notify = SIGEV_NONE;
#endif
            request.aio_nbytes = job_.block_bytes;
            request.aio_offset = offset;
        }
        transfer_async(count);
    }

private:
#ifdef __linux__
    void transfer_async(unsigned count)
    {
        unsigned submitted = 0, reaped = 0;
        std::array<io_event, max_depth> events;
        while (reaped < count) {
            if (submitted < count) {
                const long n = ::syscall(SYS_io_submit, context_, count - submitted, pointers_.data() + submitted);
                if (n < 0 && errno == EINTR) continue;
                if (n < 0 && (errno != EAGAIN || submitted == reaped))
                    io_error(errno, "Could not submit the async I/O request");
                if (n > 0) submitted += static_cast<unsigned>(n);
                if (submitted == reaped) io_error(EAGAIN, "Async I/O queue unavailable");
            }
            const long n = ::syscall(SYS_io_getevents, context_, 1L, submitted - reaped, events.data(), nullptr);
            if (n < 0 && errno == EINTR) continue;
            if (n < 0) io_error(errno, "Could not wait for I/O completion");
            for (long i = 0; i < n; ++i) {
                if (events[i].res < 0) io_error(static_cast<int>(-events[i].res), "Async I/O failed");
                if (events[i].res != static_cast<std::int64_t>(job_.block_bytes))
                    io_error(EIO, "Incomplete block transfer");
            }
            reaped += static_cast<unsigned>(n);
        }
    }
    aio_context_t context_{};
    std::array<iocb, max_depth> requests_{};
    std::array<iocb *, max_depth> pointers_{};
#else
    void transfer_async(unsigned count)
    {
        // macOS may briefly limit submissions across all 16 queues. Reap every accepted request before reuse.
        unsigned next      = 0;
        auto last_progress = Clock::now();
        while (next < count) {
            const unsigned first = next;
            int error            = 0;
            while (next < count) {
                auto *request = &requests_[next];
                if ((writing_ ? ::aio_write(request) : ::aio_read(request)) < 0) {
                    if (errno == EINTR) continue;
                    if (errno != EAGAIN) error = errno;
                    break;
                }
                ++next;
            }
            for (unsigned i = first; i < next; ++i) {
                auto *request          = &requests_[i];
                const aiocb *pending[] = {request};
                int status;
                while ((status = ::aio_error(request)) == EINPROGRESS) {
                    if (::aio_suspend(pending, 1, nullptr) < 0 && errno != EINTR)
                        std::this_thread::sleep_for(std::chrono::milliseconds(1));
                }
                const auto transferred = ::aio_return(request);
                if (!error && status != 0) error = status > 0 ? status : EIO;
                if (!error && transferred != static_cast<ssize_t>(job_.block_bytes)) error = EIO;
            }
            if (error) io_error(error, "Async I/O failed");
            if (first != next)
                last_progress = Clock::now();
            else {
                if (Clock::now() - last_progress > std::chrono::seconds(5)) io_error(EAGAIN, "Async I/O queue full");
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }
        }
    }
    std::array<aiocb, max_depth> requests_{};
#endif
    int fd_;
    const Workload &job_;
    bool writing_;
    Buffer buffer_;
};

double speed(std::uint64_t bytes, Clock::duration duration)
{
    const auto seconds = std::chrono::duration<double>(duration).count();
    return seconds > 0 ? bytes / (1'000'000.0 * seconds) : 0;
}
}  // namespace

std::vector<std::uint32_t> block_order(const Workload &job, std::uint64_t bytes, bool writing)
{
    std::vector<std::uint32_t> blocks(bytes / job.block_bytes);
    std::iota(blocks.begin(), blocks.end(), 0U);
    if (job.random) {
        std::mt19937 random(writing ? 0x51eed : 0x4ead);
        std::shuffle(blocks.begin(), blocks.end(), random);
    }
    return blocks;
}

void prepare_file(int fd, unsigned size_mib, const std::atomic_bool &cancel)
{
    if (cancel.load()) return;
    auto buffer = make_buffer(mib, true, 0xbed51);
    for (unsigned i = 0; i < size_mib; ++i) {
        if (cancel.load()) return;
        const auto offset = std::uint64_t{i} * mib;
        tag_pages(buffer.get(), mib, offset);
        blocking_io(fd, buffer.get(), mib, offset, true);
    }
    if (!cancel.load()) sync_file(fd);
}

double run_pass(int fd, const Workload &job, std::uint64_t bytes, bool writing, const std::atomic_bool &cancel,
                const PassProgress &progress)
{
    const auto blocks = block_order(job, bytes, writing);
    std::vector<std::unique_ptr<RequestQueue>> queues;
    for (unsigned i = 0; i < job.threads; ++i) {
        if (cancel.load()) return 0;
        queues.push_back(std::make_unique<RequestQueue>(fd, job, writing, i));
    }
#ifdef POSIX_FADV_DONTNEED
    if (!writing) ::posix_fadvise(fd, 0, 0, POSIX_FADV_DONTNEED);
#endif
    // All buffers, offsets and queues are ready before the common timing window starts.
    std::promise<void> release;
    auto gate = release.get_future().share();
    std::atomic_bool failed{false};
    std::atomic<std::uint64_t> completed{0};
    std::vector<std::future<Clock::time_point>> workers;
    workers.reserve(job.threads);
    try {
        for (unsigned lane = 0; lane < job.threads; ++lane) {
            workers.push_back(std::async(std::launch::async, [&, lane] {
                gate.wait();
                try {
                    const auto end = blocks.size() * (lane + 1) / job.threads;
                    for (auto i = blocks.size() * lane / job.threads; i < end && !cancel.load() && !failed.load();) {
                        const auto count = static_cast<unsigned>(std::min<std::size_t>(job.queue_depth, end - i));
                        queues[lane]->transfer(blocks.data() + i, count);
                        completed.fetch_add(count * job.block_bytes, std::memory_order_relaxed);
                        i += count;
                    }
                } catch (...) {
                    failed.store(true);
                    throw;
                }
                return Clock::now();
            }));
        }
    } catch (...) {
        failed.store(true);
        release.set_value();
        throw;
    }
    const auto start = Clock::now();
    auto finish      = start;
    release.set_value();
    for (auto &worker : workers) {
        while (worker.wait_for(std::chrono::milliseconds(100)) != std::future_status::ready) {
            const auto done = completed.load(std::memory_order_relaxed);
            progress(done, speed(done, Clock::now() - start));
        }
        finish = std::max(finish, worker.get());
    }
    if (cancel.load()) return 0;
    if (writing) {
        sync_file(fd);
        finish = Clock::now();
    }
    return speed(completed.load(), finish - start);
}
}  // namespace disk_test
