#include "battery_monitor.hpp"

#include <cstdint>
#include <fstream>
#include <string>

namespace powertracker {

namespace {

std::optional<uint64_t> read_u64_file(const std::filesystem::path& path) {
  std::ifstream file(path);
  if (!file.is_open()) {
    return std::nullopt;
  }
  uint64_t value = 0;
  if (!(file >> value)) {
    return std::nullopt;
  }
  return value;
}

std::optional<std::string> read_trimmed_line(const std::filesystem::path& path) {
  std::ifstream file(path);
  if (!file.is_open()) {
    return std::nullopt;
  }
  std::string line;
  if (!std::getline(file, line)) {
    return std::nullopt;
  }
  while (!line.empty() && (line.back() == '\r' || line.back() == '\n' ||
                           line.back() == ' ')) {
    line.pop_back();
  }
  return line;
}

// finds the first BAT* folder in /sys/class/power_supply regardless of charging state
std::optional<std::filesystem::path> find_battery_dir() {
  const std::filesystem::path ps_root("/sys/class/power_supply");
  if (!std::filesystem::exists(ps_root)) {
    return std::nullopt;
  }
  std::error_code ec;
  for (const auto& entry : std::filesystem::directory_iterator(ps_root, ec)) {
    const auto name = entry.path().filename().string();
    if (name.rfind("BAT", 0) == 0 &&
        std::filesystem::exists(entry.path() / "status", ec)) {
      return entry.path();
    }
  }
  return std::nullopt;
}

}  // namespace

BatteryMonitor::BatteryMonitor() : battery_dir_(find_battery_dir()) {}

std::string BatteryMonitor::battery_name() const {
  if (!battery_dir_) {
    return "None";
  }
  return battery_dir_->filename().string();
}

std::optional<BatteryStatus> BatteryMonitor::read() const {
  if (!battery_dir_) {
    return std::nullopt;
  }

  const auto status_str = read_trimmed_line(*battery_dir_ / "status");
  if (!status_str) {
    return std::nullopt;
  }

  BatteryStatus info;
  info.status = *status_str;
  info.is_on_battery = (*status_str == "Discharging");

  if (auto cap = read_u64_file(*battery_dir_ / "capacity")) {
    info.capacity_percent = static_cast<int>(*cap);
  }

  // only measure discharge Watts when the laptop is running on battery
  if (info.is_on_battery) {
    if (auto power_uw = read_u64_file(*battery_dir_ / "power_now")) {
      info.discharge_watts = static_cast<double>(*power_uw) / 1'000'000.0;
    } else {
      const auto current_ua = read_u64_file(*battery_dir_ / "current_now");
      const auto voltage_uv = read_u64_file(*battery_dir_ / "voltage_now");
      if (current_ua && voltage_uv) {
        info.discharge_watts = (static_cast<double>(*current_ua) *
                                static_cast<double>(*voltage_uv)) /
                               1'000'000'000'000.0;
      }
    }
  }

  // calculate battery health (SOH) from energy_full / energy_full_design (or charge_*)
  auto full = read_u64_file(*battery_dir_ / "energy_full");
  auto design = read_u64_file(*battery_dir_ / "energy_full_design");
  if (!full || !design) {
    full = read_u64_file(*battery_dir_ / "charge_full");
    design = read_u64_file(*battery_dir_ / "charge_full_design");
  }
  if (full && design && *design > 0) {
    info.health_percent =
        (static_cast<double>(*full) / static_cast<double>(*design)) * 100.0;
  }

  // stored energy in Wh: energy_* files are in uWh; charge_* files are in uAh
  // and need the design voltage (uV) to become energy
  if (auto now = read_u64_file(*battery_dir_ / "energy_now")) {
    info.energy_now_wh = static_cast<double>(*now) / 1e6;
    if (auto f = read_u64_file(*battery_dir_ / "energy_full")) info.energy_full_wh = *f / 1e6;
    if (auto d = read_u64_file(*battery_dir_ / "energy_full_design")) info.energy_full_design_wh = *d / 1e6;
  } else if (auto charge = read_u64_file(*battery_dir_ / "charge_now")) {
    auto volt = read_u64_file(*battery_dir_ / "voltage_min_design");
    if (!volt) volt = read_u64_file(*battery_dir_ / "voltage_now");
    if (volt) {
      const double v = static_cast<double>(*volt) / 1e6;
      info.energy_now_wh = static_cast<double>(*charge) / 1e6 * v;
      if (auto f = read_u64_file(*battery_dir_ / "charge_full")) info.energy_full_wh = *f / 1e6 * v;
      if (auto d = read_u64_file(*battery_dir_ / "charge_full_design")) info.energy_full_design_wh = *d / 1e6 * v;
    }
  }

  return info;
}

}  // namespace powertracker