#include "power_estimator.hpp"

#include <algorithm>
#include <unordered_set>

namespace powertracker {

PowerEstimator::PowerEstimator(std::unique_ptr<IPowerSource> power_source)
    : power_source_(std::move(power_source)) {}

std::optional<SystemPowerSnapshot> PowerEstimator::sample(std::size_t top_n) {
  const auto sys_ticks = proc_reader_.read_system_cpu_ticks();
  if (!sys_ticks) {
    return std::nullopt;
  }

  const auto now_steady = std::chrono::steady_clock::now();
  const auto now_sys = std::chrono::system_clock::now();
  const auto current_procs = proc_reader_.read_all_processes();

  if (!initialized_) {
    prev_sys_ticks_ = *sys_ticks;
    prev_time_ = now_steady;
    prev_proc_ticks_.clear();
    for (const auto& proc : current_procs) {
      prev_proc_ticks_[proc.key()] = proc.total_ticks();
    }
    initialized_ = true;
    return std::nullopt;
  }

  const double interval_sec =
      std::chrono::duration<double>(now_steady - prev_time_).count();
  const uint64_t delta_total =
      (sys_ticks->total >= prev_sys_ticks_.total)
          ? (sys_ticks->total - prev_sys_ticks_.total)
          : 0;
  const uint64_t delta_idle =
      (sys_ticks->idle >= prev_sys_ticks_.idle)
          ? (sys_ticks->idle - prev_sys_ticks_.idle)
          : 0;

  prev_sys_ticks_ = *sys_ticks;
  prev_time_ = now_steady;

  if (delta_total == 0 || interval_sec <= 0.0) {
    return std::nullopt;
  }

  const uint64_t delta_busy =
      (delta_total > delta_idle) ? (delta_total - delta_idle) : 0;
  const double cpu_util =
      static_cast<double>(delta_busy) / static_cast<double>(delta_total);

  const auto power_opt = power_source_->read_power_watts(cpu_util);
  const double total_watts = power_opt.value_or(0.0);

  std::unordered_map<ProcessKey, uint64_t, ProcessKeyHash> next_proc_ticks;
  next_proc_ticks.reserve(current_procs.size());
  std::unordered_set<ProcessKey, ProcessKeyHash> active_keys;
  active_keys.reserve(current_procs.size());

  SystemPowerSnapshot snapshot;
  snapshot.timestamp = now_sys;
  snapshot.source_type = power_source_->type();
  snapshot.total_power_watts = total_watts;
  snapshot.total_cpu_percent = cpu_util * 100.0;
  snapshot.interval_seconds = interval_sec;

  for (const auto& proc : current_procs) {
    const ProcessKey key = proc.key();
    const uint64_t cur_ticks = proc.total_ticks();
    next_proc_ticks[key] = cur_ticks;
    active_keys.insert(key);

    auto it = prev_proc_ticks_.find(key);
    if (it == prev_proc_ticks_.end() || cur_ticks <= it->second) {
      continue;
    }

    const uint64_t delta_proc = cur_ticks - it->second;
    const double share =
        static_cast<double>(delta_proc) / static_cast<double>(delta_total);
    const double proc_watts = total_watts * share;
    const double delta_joules = proc_watts * interval_sec;

    cumulative_energy_j_[key] += delta_joules;

    ProcessPowerInfo info;
    info.pid = proc.pid;
    info.ppid = proc.ppid;
    info.name = proc.comm;
    info.cpu_percent = share * 100.0;
    info.power_watts = proc_watts;
    info.cumulative_energy_joules = cumulative_energy_j_[key];
    snapshot.processes.push_back(std::move(info));
  }

  for (auto it = cumulative_energy_j_.begin();
       it != cumulative_energy_j_.end();) {
    if (active_keys.find(it->first) == active_keys.end()) {
      it = cumulative_energy_j_.erase(it);
    } else {
      ++it;
    }
  }

  prev_proc_ticks_ = std::move(next_proc_ticks);

  std::sort(snapshot.processes.begin(), snapshot.processes.end(),
            [](const ProcessPowerInfo& a, const ProcessPowerInfo& b) {
              return a.power_watts > b.power_watts;
            });

  if (top_n > 0 && snapshot.processes.size() > top_n) {
    snapshot.processes.resize(top_n);
  }

  return snapshot;
}

}  // namespace powertracker
