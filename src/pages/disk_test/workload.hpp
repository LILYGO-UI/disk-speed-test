#pragma once

#include <array>
#include <cstddef>

namespace disk_test {

struct Workload {
    const char *name;
    std::size_t block_bytes;
    unsigned queue_depth;  // Maximum outstanding requests per issuing thread.
    unsigned threads;
    bool random;
};

inline constexpr std::array<Workload, 4> workloads{{
    {"SEQ1M Q8T1", 1024 * 1024, 8, 1, false},
    {"SEQ128K Q32T1", 128 * 1024, 32, 1, false},
    {"RND4K Q32T16", 4096, 32, 16, true},
    {"RND4K Q1T1", 4096, 1, 1, true},
}};

}  // namespace disk_test
