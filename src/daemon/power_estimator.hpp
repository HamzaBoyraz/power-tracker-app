#pragma once

#include <chrono>
#include <cstdint>
#include <memory>
#include <optional>
#include <unordered_map>

#include "power_source.hpp"
#include "proc_reader.hpp"
#include "types.hpp"

namespace powertracker {

class PowerEstimator {
 public:
  explicit PowerEstimator(std::unique_ptr<IPowerSource> power_source);

  const IPowerSource& power_source() const noexcept { return *power_source_; }
  std::optional<SystemPowerSnapshot> sample(std::size_t top_n = 15);

 private:
  std::unique_ptr<IPowerSource> power_source_;
  ProcReader proc_reader_;

  bool initialized_ = false;
  SystemCpuTicks prev_sys_ticks_;
  std::chrono::steady_clock::time_point prev_time_;
  std::unordered_map<ProcessKey, uint64_t, ProcessKeyHash> prev_proc_ticks_;
  std::unordered_map<ProcessKey, double, ProcessKeyHash> cumulative_energy_j_;
};

}  // namespace powertracker
