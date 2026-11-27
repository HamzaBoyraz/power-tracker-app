#include <atomic>
#include <chrono>
#include <csignal>
#include <iomanip>
#include <iostream>
#include <thread>

#include "power_estimator.hpp"
#include "power_source.hpp"

namespace {

std::atomic<bool> g_running{true};

void handle_signal(int /*sig*/) { g_running.store(false); }

}  // namespace

int main() {
  std::signal(SIGINT, handle_signal);
  std::signal(SIGTERM, handle_signal);

  auto source = powertracker::create_best_power_source();
  std::cout << "[power-tracker-daemon] Aktif guc kaynagi: "
            << source->description() << "\n";
  std::cout << "[power-tracker-daemon] Ornekleme baslatiliyor (Ctrl+C ile "
               "cikis)...\n";

  powertracker::PowerEstimator estimator(std::move(source));
  estimator.sample();  // Baz (baseline) ölçümü

  while (g_running.load()) {
    std::this_thread::sleep_for(std::chrono::seconds(1));
    if (!g_running.load()) {
      break;
    }

    auto snapshot = estimator.sample(15);
    if (!snapshot) {
      continue;
    }

    std::cout << "\n=== Sistem Ozeti ["
              << powertracker::to_string(snapshot->source_type)
              << "] | Toplam: " << std::fixed << std::setprecision(2)
              << snapshot->total_power_watts
              << " W | CPU: " << snapshot->total_cpu_percent << "% ===\n";

    std::cout << std::left << std::setw(8) << "PID" << std::setw(8) << "PPID"
              << std::setw(22) << "SUREC" << std::right << std::setw(9)
              << "CPU (%)" << std::setw(11) << "GUC (W)" << std::setw(13)
              << "ENERJI (J)" << "\n";

    for (const auto& proc : snapshot->processes) {
      std::cout << std::left << std::setw(8) << proc.pid << std::setw(8)
                << proc.ppid << std::setw(22) << proc.name.substr(0, 20)
                << std::right << std::fixed << std::setprecision(2)
                << std::setw(9) << proc.cpu_percent << std::setw(11)
                << proc.power_watts << std::setw(13)
                << proc.cumulative_energy_joules << "\n";
    }
  }

  std::cout << "\n[power-tracker-daemon] Guvenli sekilde kapatildi.\n";
  return 0;
}
