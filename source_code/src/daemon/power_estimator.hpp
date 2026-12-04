#pragma once

#include <chrono>
#include <cstdint>
#include <memory>
#include <optional>
#include <unordered_map>

#include "app_resolver.hpp"
#include "battery_monitor.hpp"
#include "power_source.hpp"
#include "proc_reader.hpp"
#include "types.hpp"

namespace powertracker {

// calculates how much power (Watts) and energy (Joules) each process uses
class PowerEstimator {
 public:
  explicit PowerEstimator(std::unique_ptr<IPowerSource> power_source);

  const IPowerSource& power_source() const noexcept { return *power_source_; }
  const BatteryMonitor& battery_monitor() const noexcept { return battery_monitor_; }

  // takes a new measurement and returns the top_n highest power processes
  // top_n = 0 keeps every process (idle ones with 0 W); the list is sorted
  // by power, so the first entries are always the biggest consumers
  std::optional<SystemPowerSnapshot> sample(std::size_t top_n = 15);

 private:
  std::unique_ptr<IPowerSource> power_source_;
  BatteryMonitor battery_monitor_;
  ProcReader proc_reader_;
  AppResolver app_resolver_;

  bool initialized_ = false;
  std::optional<bool> prev_on_battery_;
  SystemCpuTicks prev_sys_ticks_;
  std::chrono::steady_clock::time_point prev_time_;
  // unordered_map is a hash map (like HashMap in Java); 3rd parameter is our custom hash struct
  std::unordered_map<ProcessKey, uint64_t, ProcessKeyHash> prev_proc_ticks_;
  std::unordered_map<ProcessKey, double, ProcessKeyHash> cumulative_energy_j_;
};

}  // namespace powertracker