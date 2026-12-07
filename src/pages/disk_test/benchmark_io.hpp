#pragma once

#include "workload.hpp"
#include <atomic>
#include <cstdint>
#include <functional>
#include <vector>

namespace disk_test {

using PassProgress = std::function<void(std::uint64_t completed_bytes, double mbps)>;

// One file-sized pass. Random jobs visit every aligned block once in shuffled order.
std::vector<std::uint32_t> block_order(const Workload &job, std::uint64_t bytes, bool writing);
void prepare_file(int fd, unsigned size_mib, const std::atomic_bool &cancel);
double run_pass(int fd, const Workload &job, std::uint64_t bytes, bool writing, const std::atomic_bool &cancel,
                const PassProgress &progress);

}  // namespace disk_test
