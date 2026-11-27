#include "power_source.hpp"

#include <algorithm>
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

}  // namespace

RaplPowerSource::RaplPowerSource(std::filesystem::path domain_dir)
    : energy_path_(domain_dir / "energy_uj") {
  if (auto max_range = read_u64_file(domain_dir / "max_energy_range_uj")) {
    max_energy_range_uj_ = *max_range;
  }
  if (auto initial = read_energy_uj()) {
    last_energy_uj_ = *initial;
    last_time_ = std::chrono::steady_clock::now();
    initialized_ = true;
  }
}

std::unique_ptr<RaplPowerSource> RaplPowerSource::try_create() {
  const std::filesystem::path rapl_root("/sys/class/powercap/intel-rapl:0");
  if (!std::filesystem::exists(rapl_root / "energy_uj")) {
    return nullptr;
  }
  if (!read_u64_file(rapl_root / "energy_uj").has_value()) {
    return nullptr;
  }
  return std::make_unique<RaplPowerSource>(rapl_root);
}

std::string RaplPowerSource::description() const {
  return "Intel/AMD RAPL (" + energy_path_.string() + ")";
}

std::optional<uint64_t> RaplPowerSource::read_energy_uj() const {
  return read_u64_file(energy_path_);
}

std::optional<double> RaplPowerSource::read_power_watts(
    double /*cpu_utilization*/) {
  const auto current_energy = read_energy_uj();
  if (!current_energy) {
    return std::nullopt;
  }
  const auto now = std::chrono::steady_clock::now();
  if (!initialized_) {
    last_energy_uj_ = *current_energy;
    last_time_ = now;
    initialized_ = true;
    return 0.0;
  }

  const double elapsed_sec =
      std::chrono::duration<double>(now - last_time_).count();
  if (elapsed_sec <= 0.0) {
    return 0.0;
  }

  uint64_t delta_uj = 0;
  if (*current_energy >= last_energy_uj_) {
    delta_uj = *current_energy - last_energy_uj_;
  } else if (max_energy_range_uj_ > last_energy_uj_) {
    delta_uj = (max_energy_range_uj_ - last_energy_uj_) + *current_energy;
  }

  last_energy_uj_ = *current_energy;
  last_time_ = now;

  return static_cast<double>(delta_uj) / (1'000'000.0 * elapsed_sec);
}

AcpiPowerSource::AcpiPowerSource(std::filesystem::path battery_dir)
    : battery_dir_(std::move(battery_dir)) {}

std::unique_ptr<AcpiPowerSource> AcpiPowerSource::try_create() {
  const std::filesystem::path ps_root("/sys/class/power_supply");
  if (!std::filesystem::exists(ps_root)) {
    return nullptr;
  }
  std::error_code ec;
  for (const auto& entry : std::filesystem::directory_iterator(ps_root, ec)) {
    const auto name = entry.path().filename().string();
    if (name.rfind("BAT", 0) != 0) {
      continue;
    }
    const auto status = read_trimmed_line(entry.path() / "status");
    if (!status || *status != "Discharging") {
      continue;
    }
    const bool has_power_now =
        read_u64_file(entry.path() / "power_now").has_value();
    const bool has_curr_volt =
        read_u64_file(entry.path() / "current_now").has_value() &&
        read_u64_file(entry.path() / "voltage_now").has_value();
    if (has_power_now || has_curr_volt) {
      return std::make_unique<AcpiPowerSource>(entry.path());
    }
  }
  return nullptr;
}

std::string AcpiPowerSource::description() const {
  return "ACPI Battery (" + battery_dir_.filename().string() + ")";
}

std::optional<double> AcpiPowerSource::read_power_watts(
    double /*cpu_utilization*/) {
  if (auto power_uw = read_u64_file(battery_dir_ / "power_now")) {
    return static_cast<double>(*power_uw) / 1'000'000.0;
  }
  const auto current_ua = read_u64_file(battery_dir_ / "current_now");
  const auto voltage_uv = read_u64_file(battery_dir_ / "voltage_now");
  if (current_ua && voltage_uv) {
    return (static_cast<double>(*current_ua) *
            static_cast<double>(*voltage_uv)) /
           1'000'000'000'000.0;
  }
  return std::nullopt;
}

HeuristicPowerSource::HeuristicPowerSource(double base_tdp_watts,
                                           double idle_watts)
    : base_tdp_watts_(base_tdp_watts), idle_watts_(idle_watts) {}

std::string HeuristicPowerSource::description() const {
  return "Heuristic TDP/P-State Fallback Model";
}

double HeuristicPowerSource::read_frequency_scale() const {
  const std::filesystem::path cpufreq_dir(
      "/sys/devices/system/cpu/cpu0/cpufreq");
  const auto cur = read_u64_file(cpufreq_dir / "scaling_cur_freq");
  const auto max = read_u64_file(cpufreq_dir / "cpuinfo_max_freq");
  if (cur && max && *max > 0) {
    return std::clamp(
        static_cast<double>(*cur) / static_cast<double>(*max), 0.25, 1.0);
  }
  return 0.75;
}

std::optional<double> HeuristicPowerSource::read_power_watts(
    double cpu_utilization) {
  const double util = std::clamp(cpu_utilization, 0.0, 1.0);
  const double freq_scale = read_frequency_scale();
  const double dynamic_watts =
      (base_tdp_watts_ - idle_watts_) * util * freq_scale;
  return idle_watts_ + dynamic_watts;
}

std::unique_ptr<IPowerSource> create_best_power_source() {
  if (auto rapl = RaplPowerSource::try_create()) {
    return rapl;
  }
  if (auto acpi = AcpiPowerSource::try_create()) {
    return acpi;
  }
  return std::make_unique<HeuristicPowerSource>();
}

}  // namespace powertracker
