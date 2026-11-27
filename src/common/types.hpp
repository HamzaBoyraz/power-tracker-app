#pragma once

#include <chrono>
// for std::chrono::system_clock::time_point timestamp; field in SystemPowerSnapshot
#include <cstdint>
// for system independent integer types uint64_t
#include <string>
// for comm and name fields
#include <vector>
// for std::vector<ProcessPowerInfo> processes; field in SystemPowerSnapshot

namespace powertracker {

enum class PowerSourceType {
  RAPL,
  ACPI,
  Heuristic
};

// inline keyword lets a function to be define in more than one source file (.hpp header can be included in more than one file)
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

  // operator '==' is overloaded for this struct
  // like .equals function in Java
  bool operator==(const ProcessKey& other) const = default;
};

struct ProcessKeyHash {
  // operator '()' is overloaded for this struct
  // an object can be called as a function
  // ProcessKeyHash hasher;
  // hasher(key);
  std::size_t operator()(const ProcessKey& key) const noexcept {
    const std::size_t h1 = std::hash<int>{}(key.pid);
    const std::size_t h2 = std::hash<uint64_t>{}(key.start_time);
    return h1 ^ (h2 << 1);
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
