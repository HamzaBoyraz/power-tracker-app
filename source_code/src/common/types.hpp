#pragma once

#include <chrono>
// for std::chrono::system_clock::time_point timestamp; field in SystemPowerSnapshot
#include <cstdint>
// for system independent integer types uint64_t
#include <optional>
// for optional battery fields (desktop PCs have no battery)
#include <string>
// for comm and name fields
#include <vector>
// for std::vector<ProcessPowerInfo> processes; field in SystemPowerSnapshot

namespace powertracker {

enum class PowerSourceType {
  RAPL,
  Heuristic
};

// inline keyword lets a function to be define in more than one source file (.hpp header can be included in more than one file)
inline const char* to_string(PowerSourceType type) {
  switch (type) {
    case PowerSourceType::RAPL:
      return "RAPL";
    case PowerSourceType::Heuristic:
      return "Heuristic";
  }
  return "Unknown";
}

// tracks AC <-> Battery state changes between two samples
enum class PowerTransition {
  None,
  SwitchedToBattery,
  SwitchedToAC
};

// holds battery info read from ACPI (/sys/class/power_supply/BAT*)
struct BatteryStatus {
  std::string status;  // "Discharging", "Charging", "Full", etc.
  bool is_on_battery = false;
  int capacity_percent = -1;
  std::optional<double> discharge_watts;  // only present while discharging
  std::optional<double> health_percent;   // battery health (SOH)
  // stored energy in watt-hours (from energy_* or charge_* x voltage files)
  std::optional<double> energy_now_wh;
  std::optional<double> energy_full_wh;
  std::optional<double> energy_full_design_wh;
};

// runtime settings for the daemon
struct DaemonConfig {
  int sample_interval_sec = 1;
  int flush_interval_sec = 30;
  std::string db_path = "power.db";
};

// summary row for one application (used by daily and session reports)
struct AppEnergySummary {
  std::string app_name;
  bool on_battery = false;
  double total_energy_joules = 0.0;
  double total_active_seconds = 0.0;
};

// summary of one battery session (from unplug to plug-in)
struct ChargeSessionInfo {
  int64_t id = 0;
  int64_t start_time = 0;
  int64_t end_time = 0;
  int start_battery_pct = -1;
  int end_battery_pct = -1;
  double total_cpu_joules = 0.0;
  double total_battery_joules = 0.0;
  bool is_closed = false;
};

struct ProcessKey {
  int pid = 0;
  uint64_t start_time = 0;

  // operator '==' is overloaded for this struct
  // like .equals function in Java
  bool operator==(const ProcessKey& other) const {
    return pid == other.pid && start_time == other.start_time;
  }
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
  char state = '?';          // R running, S sleeping, T stopped, Z zombie ...
  int nice = 0;              // scheduling priority (-20 high .. 19 low)
  int num_threads = 0;
  uint64_t rss_pages = 0;    // resident memory in pages
  uint32_t uid = 0;          // owner of the process

  uint64_t total_ticks() const noexcept { return utime + stime; }
  ProcessKey key() const noexcept { return ProcessKey{pid, start_time}; }
};

struct ProcessPowerInfo {
  int pid = 0;
  int ppid = 0;
  std::string name;
  std::string app_name;      // application this process belongs to (PID tree)
  uint32_t uid = 0;
  char state = '?';
  int nice = 0;
  int num_threads = 0;
  uint64_t rss_kb = 0;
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
  std::optional<BatteryStatus> battery;
  PowerTransition transition = PowerTransition::None;
  std::vector<ProcessPowerInfo> processes;
};

}  // namespace powertracker