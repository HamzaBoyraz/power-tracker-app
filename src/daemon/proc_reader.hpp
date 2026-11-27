#pragma once

#include <cstdint>
#include <optional>
#include <vector>

#include "types.hpp"

namespace powertracker {

struct SystemCpuTicks {
  uint64_t total = 0;
  uint64_t idle = 0;
};

class ProcReader {
 public:
  std::optional<SystemCpuTicks> read_system_cpu_ticks() const;
  std::vector<ProcessStat> read_all_processes() const;

 private:
  std::optional<ProcessStat> read_process_stat(int pid) const;
};

}  // namespace powertracker
