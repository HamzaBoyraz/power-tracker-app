#pragma once

#include <cstdint>
#include <optional>
#include <vector>

#include "types.hpp"

namespace powertracker {

// stores total and idle CPU time read from /proc/stat
// /proc/stat holds CPU ticks, about 10ms, indicating how much time CPU spent in each state
// CPU utilization = (delta_total - delta_idle) / delta_total
struct SystemCpuTicks {
  uint64_t total = 0;
  uint64_t idle = 0;
};

// reads running process info and their CPU time from the /proc folder
class ProcReader {
 public:
  std::optional<SystemCpuTicks> read_system_cpu_ticks() const;
  std::vector<ProcessStat> read_all_processes() const;

 private:
  std::optional<ProcessStat> read_process_stat(int pid) const;
};

}  // namespace powertracker