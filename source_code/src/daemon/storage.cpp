#include "storage.hpp"

#include <map>

#include <ctime>
#include <filesystem>
#include <iostream>
#include <utility>

namespace powertracker {

std::string format_local_date(std::chrono::system_clock::time_point tp) {
  const std::time_t t = std::chrono::system_clock::to_time_t(tp);
  std::tm local_tm{};
  localtime_r(&t, &local_tm);  // thread-safe Linux version of localtime
  char buf[16];
  std::strftime(buf, sizeof(buf), "%Y-%m-%d", &local_tm);
  return std::string(buf);
}

int64_t to_unix_seconds(std::chrono::system_clock::time_point tp) {
  return std::chrono::duration_cast<std::chrono::seconds>(
             tp.time_since_epoch())
      .count();
}

Storage::Storage(std::string db_path) : db_path_(std::move(db_path)) {}

// closes the SQLite connection automatically when Storage goes out of scope
Storage::~Storage() {
  if (db_ != nullptr) {
    sqlite3_close(db_);
    db_ = nullptr;
  }
}

bool Storage::exec(const std::string& sql) const {
  if (db_ == nullptr) {
    return false;
  }
  char* err_msg = nullptr;
  const int rc = sqlite3_exec(db_, sql.c_str(), nullptr, nullptr, &err_msg);
  if (rc != SQLITE_OK) {
    std::cerr << "[storage] SQLite hatasi: "
              << (err_msg ? err_msg : "bilinmeyen hata") << "\n";
    sqlite3_free(err_msg);
    return false;
  }
  return true;
}

bool Storage::init() {
  std::filesystem::path p(db_path_);
  if (p.has_parent_path()) {
    std::error_code ec;
    std::filesystem::create_directories(p.parent_path(), ec);
  }

  if (sqlite3_open(db_path_.c_str(), &db_) != SQLITE_OK) {
    std::cerr << "[storage] Veritabani acilamadi (" << db_path_
              << "): " << (db_ ? sqlite3_errmsg(db_) : "bellek hatasi") << "\n";
    if (db_ != nullptr) {
      sqlite3_close(db_);
      db_ = nullptr;
    }
    return false;
  }

  // WAL mode speeds up writes and allows reading while writing
  if (!exec("PRAGMA journal_mode=WAL;") ||
      !exec("PRAGMA synchronous=NORMAL;") ||
      !exec("PRAGMA foreign_keys=ON;")) {
    return false;
  }

  return create_schema();
}

bool Storage::create_schema() const {
  // R"SQL(...)SQL" is a raw string literal: lets us write multi-line SQL cleanly
  const std::string schema_sql = R"SQL(
    CREATE TABLE IF NOT EXISTS charge_sessions (
      id INTEGER PRIMARY KEY AUTOINCREMENT,
      start_time INTEGER NOT NULL,
      end_time INTEGER,
      start_battery_pct INTEGER,
      end_battery_pct INTEGER,
      total_cpu_joules REAL DEFAULT 0.0,
      total_battery_joules REAL DEFAULT 0.0,
      is_closed INTEGER NOT NULL DEFAULT 0
    );

    CREATE TABLE IF NOT EXISTS raw_system_samples (
      id INTEGER PRIMARY KEY AUTOINCREMENT,
      timestamp INTEGER NOT NULL,
      date TEXT NOT NULL,
      session_id INTEGER,
      on_battery INTEGER NOT NULL,
      battery_percent INTEGER,
      cpu_watts REAL NOT NULL,
      battery_watts REAL,
      FOREIGN KEY (session_id) REFERENCES charge_sessions(id)
    );

    CREATE TABLE IF NOT EXISTS raw_process_samples (
      id INTEGER PRIMARY KEY AUTOINCREMENT,
      timestamp INTEGER NOT NULL,
      date TEXT NOT NULL,
      session_id INTEGER,
      on_battery INTEGER NOT NULL,
      app_name TEXT NOT NULL,
      energy_joules REAL NOT NULL,
      active_seconds REAL NOT NULL,
      daily_rolled_up INTEGER NOT NULL DEFAULT 0,
      FOREIGN KEY (session_id) REFERENCES charge_sessions(id)
    );

    CREATE TABLE IF NOT EXISTS session_app_summary (
      session_id INTEGER NOT NULL,
      app_name TEXT NOT NULL,
      total_energy_joules REAL NOT NULL,
      total_active_seconds REAL NOT NULL,
      PRIMARY KEY (session_id, app_name),
      FOREIGN KEY (session_id) REFERENCES charge_sessions(id) ON DELETE CASCADE
    );

    CREATE TABLE IF NOT EXISTS daily_summary (
      date TEXT NOT NULL,
      app_name TEXT NOT NULL,
      on_battery INTEGER NOT NULL,
      total_energy_joules REAL NOT NULL,
      total_active_seconds REAL NOT NULL,
      PRIMARY KEY (date, app_name, on_battery)
    );

    CREATE INDEX IF NOT EXISTS idx_raw_sys_date_session
      ON raw_system_samples(date, session_id);
    CREATE INDEX IF NOT EXISTS idx_raw_proc_date_session
      ON raw_process_samples(date, session_id, daily_rolled_up);
  )SQL";

  return exec(schema_sql);
}

std::optional<int64_t> Storage::get_open_session_id() const {
  if (db_ == nullptr) {
    return std::nullopt;
  }
  const char* sql =
      "SELECT id FROM charge_sessions WHERE is_closed = 0 ORDER BY id DESC LIMIT 1;";
  sqlite3_stmt* stmt = nullptr;
  if (sqlite3_prepare_v2(db_, sql, -1, &stmt, nullptr) != SQLITE_OK) {
    return std::nullopt;
  }

  std::optional<int64_t> result;
  if (sqlite3_step(stmt) == SQLITE_ROW) {
    result = sqlite3_column_int64(stmt, 0);
  }
  sqlite3_finalize(stmt);
  return result;
}

std::optional<int64_t> Storage::start_battery_session(int64_t start_time,
                                                      int start_battery_pct) {
  if (db_ == nullptr) {
    return std::nullopt;
  }
  const char* sql =
      "INSERT INTO charge_sessions (start_time, start_battery_pct, is_closed) "
      "VALUES (?, ?, 0);";
  sqlite3_stmt* stmt = nullptr;
  if (sqlite3_prepare_v2(db_, sql, -1, &stmt, nullptr) != SQLITE_OK) {
    return std::nullopt;
  }

  sqlite3_bind_int64(stmt, 1, start_time);
  sqlite3_bind_int(stmt, 2, start_battery_pct);

  const int rc = sqlite3_step(stmt);
  sqlite3_finalize(stmt);
  if (rc != SQLITE_DONE) {
    return std::nullopt;
  }
  return sqlite3_last_insert_rowid(db_);
}

bool Storage::flush_batch(const std::vector<SystemPowerSnapshot>& batch,
                          std::optional<int64_t> active_session_id) {
  if (db_ == nullptr || batch.empty()) {
    return true;
  }

  if (!exec("BEGIN IMMEDIATE TRANSACTION;")) {
    return false;
  }

  const char* sys_sql =
      "INSERT INTO raw_system_samples "
      "(timestamp, date, session_id, on_battery, battery_percent, cpu_watts, battery_watts) "
      "VALUES (?, ?, ?, ?, ?, ?, ?);";
  const char* proc_sql =
      "INSERT INTO raw_process_samples "
      "(timestamp, date, session_id, on_battery, app_name, energy_joules, active_seconds) "
      "VALUES (?, ?, ?, ?, ?, ?, ?);";

  sqlite3_stmt* sys_stmt = nullptr;
  sqlite3_stmt* proc_stmt = nullptr;

  if (sqlite3_prepare_v2(db_, sys_sql, -1, &sys_stmt, nullptr) != SQLITE_OK ||
      sqlite3_prepare_v2(db_, proc_sql, -1, &proc_stmt, nullptr) != SQLITE_OK) {
    if (sys_stmt) sqlite3_finalize(sys_stmt);
    if (proc_stmt) sqlite3_finalize(proc_stmt);
    exec("ROLLBACK;");
    return false;
  }

  bool ok = true;
  for (const auto& snap : batch) {
    const int64_t ts = to_unix_seconds(snap.timestamp);
    const std::string date_str = format_local_date(snap.timestamp);
    const bool on_battery = snap.battery.has_value() && snap.battery->is_on_battery;

    sqlite3_reset(sys_stmt);
    sqlite3_clear_bindings(sys_stmt);
    sqlite3_bind_int64(sys_stmt, 1, ts);
    sqlite3_bind_text(sys_stmt, 2, date_str.c_str(), -1, SQLITE_TRANSIENT);
    if (on_battery && active_session_id) {
      sqlite3_bind_int64(sys_stmt, 3, *active_session_id);
    } else {
      sqlite3_bind_null(sys_stmt, 3);
    }
    sqlite3_bind_int(sys_stmt, 4, on_battery ? 1 : 0);
    if (snap.battery) {
      sqlite3_bind_int(sys_stmt, 5, snap.battery->capacity_percent);
    } else {
      sqlite3_bind_null(sys_stmt, 5);
    }
    sqlite3_bind_double(sys_stmt, 6, snap.total_power_watts);
    if (snap.battery && snap.battery->discharge_watts) {
      sqlite3_bind_double(sys_stmt, 7, *snap.battery->discharge_watts);
    } else {
      sqlite3_bind_null(sys_stmt, 7);
    }

    if (sqlite3_step(sys_stmt) != SQLITE_DONE) {
      ok = false;
      break;
    }

    // one row per APPLICATION per sample (not per process): all processes of
    // an app (found via the PID tree) are summed. Idle apps are skipped.
    std::map<std::string, double> app_joules;
    for (const auto& proc : snap.processes) {
      if (proc.power_watts > 0.0) {
        app_joules[proc.app_name.empty() ? proc.name : proc.app_name] +=
            proc.power_watts * snap.interval_seconds;
      }
    }
    for (const auto& [app_name, interval_joules] : app_joules) {
      sqlite3_reset(proc_stmt);
      sqlite3_clear_bindings(proc_stmt);
      sqlite3_bind_int64(proc_stmt, 1, ts);
      sqlite3_bind_text(proc_stmt, 2, date_str.c_str(), -1, SQLITE_TRANSIENT);
      if (on_battery && active_session_id) {
        sqlite3_bind_int64(proc_stmt, 3, *active_session_id);
      } else {
        sqlite3_bind_null(proc_stmt, 3);
      }
      sqlite3_bind_int(proc_stmt, 4, on_battery ? 1 : 0);
      sqlite3_bind_text(proc_stmt, 5, app_name.c_str(), -1, SQLITE_TRANSIENT);
      sqlite3_bind_double(proc_stmt, 6, interval_joules);
      sqlite3_bind_double(proc_stmt, 7, snap.interval_seconds);

      if (sqlite3_step(proc_stmt) != SQLITE_DONE) {
        ok = false;
        break;
      }
    }
    if (!ok) {
      break;
    }
  }

  sqlite3_finalize(sys_stmt);
  sqlite3_finalize(proc_stmt);

  if (!ok) {
    exec("ROLLBACK;");
    return false;
  }
  return exec("COMMIT;");
}

bool Storage::clear_all_history() {
  return exec(
      "BEGIN IMMEDIATE TRANSACTION;"
      "DELETE FROM session_app_summary;"
      "DELETE FROM charge_sessions WHERE is_closed = 1;"
      "DELETE FROM daily_summary;"
      "COMMIT;");
}

}  // namespace powertracker