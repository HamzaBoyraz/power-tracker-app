#include "power_source.hpp"

#include <algorithm>
#include <fstream>
#include <string>

namespace powertracker {

// two functions defined for only this file
// internal linkage, similar to 'static' functions in C
namespace {

// read a uint64_t from the file
// 'const T&' passes by const reference: avoids copying the object while preventing modification
std::optional<uint64_t> read_u64_file(const std::filesystem::path& path) {
  // std::ifstream closes the file automatically when leaving scope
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

// read a line from the file and trim the spaces at the end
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

// RAPL POWER SOURCE

// Constructor
// '/' operator is overloaded for std::filesystem::path, used for concat
RaplPowerSource::RaplPowerSource(std::filesystem::path domain_dir)
    : energy_path_(domain_dir / "energy_uj") {
  // auto keyword decides the type in compilation time, is not a dynamic type
  if (auto max_range = read_u64_file(domain_dir / "max_energy_range_uj")) {
    max_energy_range_uj_ = *max_range;
  }
  if (auto initial = read_energy_uj()) {
    last_energy_uj_ = *initial;
    // steady_clock is monotonic (does not jumps back if system clock changes)
    last_time_ = std::chrono::steady_clock::now();
    initialized_ = true;
  }
}

// check if the necessery files for this class are available and an object can be created
std::unique_ptr<RaplPowerSource> RaplPowerSource::try_create() {
  const std::filesystem::path rapl_root("/sys/class/powercap/intel-rapl:0");
  if (!std::filesystem::exists(rapl_root / "energy_uj")) {
    return nullptr;
  }
  if (!read_u64_file(rapl_root / "energy_uj").has_value()) {
    return nullptr;
  }
  // std::make_unique allocates the object on the heap and wraps it safely in a unique_ptr (preferred over raw 'new')
  // simply creates an object
  return std::make_unique<RaplPowerSource>(rapl_root);
}

std::string RaplPowerSource::description() const {
  return "Intel/AMD RAPL (" + energy_path_.string() + ")";
}

// reads the current cumulative microjoule counter from RAPL
std::optional<uint64_t> RaplPowerSource::read_energy_uj() const {
  return read_u64_file(energy_path_);
}

// calculates average power (Watts) since the previous call using delta energy / delta time
std::optional<double> RaplPowerSource::read_power_watts(
    double /*cpu_utilization*/) {  // commented-out param name silences unused-parameter compiler warnings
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

  const double elapsed_sec = std::chrono::duration<double>(now - last_time_).count();

  if (elapsed_sec <= 0) return 0.0;

  // handle hardware counter wrap-around using max_energy_range_uj_
  uint64_t delta_uj = 0;
  if (*current_energy >= last_energy_uj_) {
    delta_uj = *current_energy - last_energy_uj_;
  } else if (max_energy_range_uj_ > last_energy_uj_) {
    delta_uj = (max_energy_range_uj_ - last_energy_uj_) + *current_energy;
  }

  last_energy_uj_ = *current_energy;
  last_time_ = now;

  // static_cast<T> is C++'s explicit compile-time cast
  return static_cast<double>(delta_uj) / (1'000'000.0 * elapsed_sec);
}

// HEURISTIC POWER  SOURCE

HeuristicPowerSource::HeuristicPowerSource(double base_tdp_watts,
                                           double idle_watts)
    : base_tdp_watts_(base_tdp_watts), idle_watts_(idle_watts) {}

std::unique_ptr<HeuristicPowerSource> HeuristicPowerSource::try_create() {
  if (!std::filesystem::exists("/proc/stat")) {
    return nullptr;
  }
  return std::make_unique<HeuristicPowerSource>();
}

std::string HeuristicPowerSource::description() const {
  return "Heuristic TDP/P-State Fallback Model";
}

// reads current/max CPU frequency ratio (0.25..1.0) to scale dynamic power estimation
double HeuristicPowerSource::read_frequency_scale() const {
  const std::filesystem::path cpufreq_dir(
      "/sys/devices/system/cpu/cpu0/cpufreq");
  const auto cur = read_u64_file(cpufreq_dir / "scaling_cur_freq");
  const auto max = read_u64_file(cpufreq_dir / "cpuinfo_max_freq");
  if (cur && max && *max > 0) {
    // std::clamp restricts a value to [min, max]
    return std::clamp(
        static_cast<double>(*cur) / static_cast<double>(*max), 0.25, 1.0);
  }
  return 0.75;
}

// estimates total Watts from idle power + dynamic TDP scaled by CPU utilization and frequency
std::optional<double> HeuristicPowerSource::read_power_watts(
    double cpu_utilization) {
  const double util = std::clamp(cpu_utilization, 0.0, 1.0);
  const double freq_scale = read_frequency_scale();
  const double dynamic_watts =
      (base_tdp_watts_ - idle_watts_) * util * freq_scale;
  return idle_watts_ + dynamic_watts;
}

// selects the best available CPU power source on this machine (RAPL -> Heuristic)
std::unique_ptr<IPowerSource> create_best_power_source() {
  if (auto rapl = RaplPowerSource::try_create()) {
    return rapl;  // automatically converts unique_ptr<Derived> to unique_ptr<Base>
  }
  if (auto heuristic = HeuristicPowerSource::try_create()) {
    return heuristic;
  }
  return nullptr;
}

}  // namespace powertracker