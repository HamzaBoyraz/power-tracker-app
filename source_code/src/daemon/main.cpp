#include <algorithm>
#include <atomic>
#include <chrono>
#include <csignal>
#include <cstdio>
#include <iomanip>
#include <iostream>
#include <optional>
#include <string>
#include <thread>
#include <vector>

#include "dbus_service.hpp"
#include "policy_manager.hpp"
#include "power_estimator.hpp"
#include "power_source.hpp"
#include "rollup_engine.hpp"
#include "storage.hpp"
#include "usage_queries.hpp"

namespace {

// atomic<bool> is safe to change inside a signal handler
std::atomic<bool> g_running{true};

// stops the loop when user presses Ctrl+C or system stops the service
void handle_signal(int /*sig*/) { g_running.store(false); }

void print_usage(const char* prog) {
  std::cout << "Kullanim: " << prog
            << " [--sample-interval sn] [--flush-interval sn] [--db dosya_yolu]\n"
               "           [--session-bus] [--no-dbus] [--quiet]\n\n"
               "  --session-bus  D-Bus servisini sistem yerine kullanici oturumu veri\n"
               "                 yolunda yayinla (kurulum yapmadan test icin)\n"
               "  --no-dbus      D-Bus servisini acma, yalnizca olc ve kaydet\n"
               "  --quiet        Her olcumde surec tablosunu terminale yazma\n";
}

}  // namespace

int main(int argc, char* argv[]) {
  // line-buffered output: under systemd stdout is not a terminal, so without
  // this the log lines would reach `journalctl` only in large delayed chunks
  std::setvbuf(stdout, nullptr, _IOLBF, 0);

  std::signal(SIGINT, handle_signal);
  std::signal(SIGTERM, handle_signal);

  powertracker::DaemonConfig config;
  bool use_session_bus = false;
  bool enable_dbus = true;
  bool quiet = false;
  for (int i = 1; i < argc; ++i) {
    const std::string arg = argv[i];
    if (arg == "--sample-interval" && i + 1 < argc) {
      config.sample_interval_sec = std::max(1, std::stoi(argv[++i]));
    } else if (arg == "--flush-interval" && i + 1 < argc) {
      config.flush_interval_sec = std::max(1, std::stoi(argv[++i]));
    } else if (arg == "--db" && i + 1 < argc) {
      config.db_path = argv[++i];
    } else if (arg == "--session-bus") {
      use_session_bus = true;
    } else if (arg == "--no-dbus") {
      enable_dbus = false;
    } else if (arg == "--quiet") {
      quiet = true;
    } else if (arg == "--help" || arg == "-h") {
      print_usage(argv[0]);
      return 0;
    }
  }
  if (config.flush_interval_sec < config.sample_interval_sec) {
    config.flush_interval_sec = config.sample_interval_sec;
  }

  auto source = powertracker::create_best_power_source();
  if (!source) {
    std::cerr << "[power-tracker-daemon] Hata: Kullanilabilir bir guc kaynagi "
                 "olusturulamadi.\n";
    return 1;
  }

  powertracker::Storage storage(config.db_path);
  if (!storage.init()) {
    return 1;
  }
  powertracker::RollupEngine rollup(storage);

  powertracker::PowerEstimator estimator(std::move(source));
  powertracker::UsageQueries queries(storage);

  // samples are collected in RAM and written to SQLite every flush_interval_sec
  std::vector<powertracker::SystemPowerSnapshot> buffer;
  auto last_flush = std::chrono::steady_clock::now();
  std::optional<int64_t> active_session_id = storage.get_open_session_id();

  // the GUI asks for usage over D-Bus; write buffered samples first so the
  // answer includes the last few seconds as well
  auto flush_pending = [&]() {
    if (!buffer.empty()) {
      storage.flush_batch(buffer, active_session_id);
      buffer.clear();
      last_flush = std::chrono::steady_clock::now();
    }
  };

  // battery restrictions (Sınırsız / Optimize / Kısıtlı) per application
  powertracker::PolicyManager policies(storage);
  policies.init();

  powertracker::DbusService dbus_service(queries, policies, flush_pending);
  if (enable_dbus && !dbus_service.start(use_session_bus)) {
    std::cerr << "[power-tracker-daemon] D-Bus servisi baslatilamadi. "
                 "D-Bus olmadan calistirmak icin: --no-dbus\n";
    return 1;
  }

  // check battery state and open/close session on startup
  const auto now_sys = std::chrono::system_clock::now();
  std::string current_date = powertracker::format_local_date(now_sys);
  if (auto bat = estimator.battery_monitor().read()) {
    if (bat->is_on_battery && !active_session_id) {
      active_session_id = storage.start_battery_session(
          powertracker::to_unix_seconds(now_sys), bat->capacity_percent);
    } else if (!bat->is_on_battery && active_session_id) {
      // laptop was plugged in while daemon was off -> close old session
      rollup.finalize_battery_session(*active_session_id,
                                      powertracker::to_unix_seconds(now_sys),
                                      bat->capacity_percent);
      active_session_id = std::nullopt;
    }
  }

  // catch-up rollup for any past days missed while computer was powered off
  rollup.rollup_completed_days(current_date);
  rollup.purge_obsolete_raw_data(current_date, active_session_id);

  std::cout << "[power-tracker-daemon] Surec guc kaynagi: "
            << estimator.power_source().description() << "\n";
  std::cout << "[power-tracker-daemon] Veritabani: " << config.db_path
            << " | Okuma: " << config.sample_interval_sec
            << "s | Diske yazma: " << config.flush_interval_sec << "s\n";
  if (estimator.battery_monitor().has_battery()) {
    std::cout << "[power-tracker-daemon] Pil izleyici aktif: "
              << estimator.battery_monitor().battery_name() << "\n";
  } else {
    std::cout << "[power-tracker-daemon] Pil bulunamadi (masaustu modu).\n";
  }
  std::cout << "[power-tracker-daemon] Ornekleme baslatiliyor (Ctrl+C ile "
               "cikis)...\n";

  estimator.sample();  // first reading to set starting values

  auto next_sample = std::chrono::steady_clock::now();
  auto last_purge = std::chrono::steady_clock::now();

  while (g_running.load()) {
    // wait until the next sample is due; meanwhile answer D-Bus requests.
    // (without D-Bus this simply sleeps, checking Ctrl+C every second)
    next_sample += std::chrono::seconds(config.sample_interval_sec);
    if (next_sample < std::chrono::steady_clock::now()) {
      next_sample = std::chrono::steady_clock::now();  // we fell behind; do not burst
    }
    dbus_service.process_until(next_sample, g_running);
    if (!g_running.load()) {
      break;
    }

    auto snapshot = estimator.sample(0);  // 0 = all processes
    if (!snapshot) {
      continue;
    }
    dbus_service.update_snapshot(*snapshot);
    policies.enforce(*snapshot);  // apply / undo battery restrictions

    const int64_t snap_time = powertracker::to_unix_seconds(snapshot->timestamp);
    const std::string snap_date = powertracker::format_local_date(snapshot->timestamp);

    // handle AC <-> Battery transitions before adding the new snapshot
    if (snapshot->transition == powertracker::PowerTransition::SwitchedToBattery) {
      if (!buffer.empty()) {
        storage.flush_batch(buffer, active_session_id);
        buffer.clear();
        last_flush = std::chrono::steady_clock::now();
      }
      const int bat_pct = snapshot->battery ? snapshot->battery->capacity_percent : -1;
      active_session_id = storage.start_battery_session(snap_time, bat_pct);
      std::cout << "\n>>> [OLAY] Cihaz prizden cikarildi: Yeni pil oturumu basladi.\n";
    } else if (snapshot->transition == powertracker::PowerTransition::SwitchedToAC) {
      if (!buffer.empty()) {
        storage.flush_batch(buffer, active_session_id);
        buffer.clear();
        last_flush = std::chrono::steady_clock::now();
      }
      if (active_session_id) {
        const int bat_pct = snapshot->battery ? snapshot->battery->capacity_percent : -1;
        rollup.finalize_battery_session(*active_session_id, snap_time, bat_pct);
        active_session_id = std::nullopt;
        const int purged = rollup.purge_obsolete_raw_data(snap_date, active_session_id);
        std::cout << "\n>>> [OLAY] Cihaz sarja takildi: Pil oturumu ozetlendi";
        if (purged > 0) {
          std::cout << " (" << purged << " eski ham kayit temizlendi)";
        }
        std::cout << ".\n";
      }
    }

    buffer.push_back(*snapshot);

    // flush RAM buffer to SQLite when flush_interval_sec has passed
    const auto now_steady = std::chrono::steady_clock::now();
    const auto since_flush =
        std::chrono::duration_cast<std::chrono::seconds>(now_steady - last_flush).count();
    if (since_flush >= config.flush_interval_sec && !buffer.empty()) {
      storage.flush_batch(buffer, active_session_id);
      buffer.clear();
      last_flush = now_steady;
    }

    // detect midnight / day change
    if (snap_date != current_date) {
      if (!buffer.empty()) {
        storage.flush_batch(buffer, active_session_id);
        buffer.clear();
        last_flush = now_steady;
      }
      rollup.rollup_completed_days(snap_date);
      rollup.purge_obsolete_raw_data(snap_date, active_session_id);
      current_date = snap_date;
      last_purge = now_steady;
      std::cout << "\n>>> [OLAY] Gun degisti (" << current_date
                << "): Gunluk ozet guncellendi.\n";
    }

    // raw samples are kept for 24 hours; delete older ones once an hour
    if (now_steady - last_purge >= std::chrono::hours(1)) {
      rollup.purge_obsolete_raw_data(current_date, active_session_id);
      last_purge = now_steady;
    }

    if (quiet) {
      continue;
    }

    // console summary output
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
              << std::setw(22) << "SUREC" << std::setw(18) << "UYGULAMA" << std::right << std::setw(9)
              << "CPU (%)" << std::setw(11) << "GUC (W)" << std::setw(13)
              << "ENERJI (J)" << "\n";

    // print only the 15 biggest consumers (the list is sorted by power)
    const std::size_t shown = std::min<std::size_t>(15, snapshot->processes.size());
    for (std::size_t i = 0; i < shown; ++i) {
      const auto& proc = snapshot->processes[i];
      std::cout << std::left << std::setw(8) << proc.pid << std::setw(8)
                << proc.ppid << std::setw(22) << proc.name.substr(0, 20)
                << std::setw(18) << proc.app_name.substr(0, 16)
                << std::right << std::fixed << std::setprecision(2)
                << std::setw(9) << proc.cpu_percent << std::setw(11)
                << proc.power_watts << std::setw(13)
                << proc.cumulative_energy_joules << "\n";
    }
  }

  // undo every battery restriction (nice values, cgroups) before exiting
  policies.restore_all();

  // flush remaining buffered samples before exiting
  if (!buffer.empty()) {
    storage.flush_batch(buffer, active_session_id);
    buffer.clear();
  }

  std::cout << "\n[power-tracker-daemon] Veriler kaydedildi ve guvenli sekilde kapatildi.\n";
  return 0;
}