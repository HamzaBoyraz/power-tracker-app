#pragma once

#include <chrono>
#include <cstdint>
#include <string>
#include <vector>

namespace powertracker {

enum class PowerSourceType {
  RAPL,
  ACPI,
  Heuristic
};

inline const char* to_string(PowerSourceType type) {
  switch (type) {
    case PowerSourceType::RAPL:
      return "RAPL";
    case PowerSourceType::ACPI:
      return "ACPI";
    case PowerSourceType::Heuristic:
      return "Heuristic";
  }
  return "Unknown";
}

struct ProcessKey {
  int pid = 0;
  uint64_t start_time = 0;

  bool operator==(const ProcessKey& other) const = default;
};

struct ProcessKeyHash {
  std::size_t operator()(const ProcessKey& key) const noexcept {
    const std::size_t h1 = std::hash<int>{}(key.pid);
    const std::size_t h2 = std::hash<uint64_t>{}(key.start_time);
    return h1 ^ (h2 + 0x9e3779b97f4a7c15ULL + (h1 << 6) + (h1 >> 2));
  }
};

struct ProcessStat {
  int pid = 0;
  int ppid = 0;
  std::string comm;
  uint64_t utime = 0;
  uint64_t stime = 0;
  uint64_t start_time = 0;

  uint64_t total_ticks() const noexcept { return utime + stime; }
  ProcessKey key() const noexcept { return ProcessKey{pid, start_time}; }
};

struct ProcessPowerInfo {
  int pid = 0;
  int ppid = 0;
  std::string name;
  double cpu_percent = 0.0;
  double power_watts = 0.0;
  double cumulative_energy_joules = 0.0;
};

struct SystemPowerSnapshot {
  std::chrono::system_clock::time_point timestamp;
  PowerSourceType source_type = PowerSourceType::Heuristic;
  double total_power_watts = 0.0;
  double total_cpu_percent = 0.0;
  double interval_seconds = 0.0;
  std::vector<ProcessPowerInfo> processes;
};

}  // namespace powertracker
