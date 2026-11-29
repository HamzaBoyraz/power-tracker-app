#include <atomic>
#include <chrono>
#include <csignal>
#include <iomanip>
#include <iostream>
#include <thread>

#include "power_estimator.hpp"
#include "power_source.hpp"

namespace {

// atomic<bool> is safe to change inside a signal handler
std::atomic<bool> g_running{true};

// stops the loop when user presses Ctrl+C or system stops the service
void handle_signal(int /*sig*/) { g_running.store(false); }

}  // namespace

int main() {
  std::signal(SIGINT, handle_signal);
  std::signal(SIGTERM, handle_signal);

  auto source = powertracker::create_best_power_source();
  if (!source) {
    std::cerr << "[power-tracker-daemon] Hata: Kullanilabilir bir guc kaynagi "
                 "olusturulamadi.\n";
    return 1;
  }

  std::cout << "[power-tracker-daemon] Surec guc kaynagi: "
            << source->description() << "\n";

  // std::move hands ownership of 'source' to PowerEstimator
  powertracker::PowerEstimator estimator(std::move(source));
  if (estimator.battery_monitor().has_battery()) {
    std::cout << "[power-tracker-daemon] Pil izleyici aktif: "
              << estimator.battery_monitor().battery_name() << "\n";
  } else {
    std::cout << "[power-tracker-daemon] Pil bulunamadi (masaustu modu).\n";
  }
  std::cout << "[power-tracker-daemon] Ornekleme baslatiliyor (Ctrl+C ile "
               "cikis)...\n";

  estimator.sample();  // first reading to set starting values

  while (g_running.load()) {
    std::this_thread::sleep_for(std::chrono::seconds(1));
    if (!g_running.load()) {
      break;
    }

    auto snapshot = estimator.sample(15);
    if (!snapshot) {
      continue;
    }

    if (snapshot->transition == powertracker::PowerTransition::SwitchedToBattery) {
      std::cout << "\n>>> [OLAY] Cihaz prizden cikarildi: Pil oturumu ve ACPI "
                   "desarj olcumu basladi.\n";
    } else if (snapshot->transition == powertracker::PowerTransition::SwitchedToAC) {
      std::cout << "\n>>> [OLAY] Cihaz sarja takildi: ACPI desarj olcumu durdu "
                   "(oturum ozetleme tetikleyicisi).\n";
    }

    // '->' accesses fields inside std::optional directly
    std::cout << "\n=== CPU Gucu ["
              << powertracker::to_string(snapshot->source_type)
              << "] | Toplam: " << std::fixed << std::setprecision(2)
              << snapshot->total_power_watts
              << " W | CPU: " << snapshot->total_cpu_percent << "%";

    if (snapshot->battery) {
      const auto& bat = *snapshot->battery;
      std::cout << " | Pil: %" << bat.capacity_percent << " (" << bat.status << ")";
      if (bat.discharge_watts) {
        std::cout << " " << *bat.discharge_watts << " W";
      }
      if (bat.health_percent) {
        std::cout << " [SOH: %" << *bat.health_percent << "]";
      }
    }
    std::cout << " ===\n";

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