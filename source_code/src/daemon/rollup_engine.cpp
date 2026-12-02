#include "rollup_engine.hpp"

#include <chrono>
#include <iostream>

namespace powertracker {

RollupEngine::RollupEngine(Storage& storage) : storage_(storage) {}

bool RollupEngine::rollup_completed_days(const std::string& today_date) {
  sqlite3* db = storage_.handle();
  if (db == nullptr) {
    return false;
  }

  if (!storage_.exec("BEGIN IMMEDIATE TRANSACTION;")) {
    return false;
  }

  // group unrolled past-day process rows into daily_summary (upsert prevents duplicate key errors)
  const char* insert_sql = R"SQL(
    INSERT INTO daily_summary (date, app_name, on_battery, total_energy_joules, total_active_seconds)
    SELECT date, app_name, on_battery, SUM(energy_joules), SUM(active_seconds)
    FROM raw_process_samples
    WHERE date < ? AND daily_rolled_up = 0
    GROUP BY date, app_name, on_battery
    ON CONFLICT(date, app_name, on_battery) DO UPDATE SET
      total_energy_joules = total_energy_joules + excluded.total_energy_joules,
      total_active_seconds = total_active_seconds + excluded.total_active_seconds;
  )SQL";

  sqlite3_stmt* insert_stmt = nullptr;
  if (sqlite3_prepare_v2(db, insert_sql, -1, &insert_stmt, nullptr) != SQLITE_OK) {
    storage_.exec("ROLLBACK;");
    return false;
  }
  sqlite3_bind_text(insert_stmt, 1, today_date.c_str(), -1, SQLITE_TRANSIENT);
  const int insert_rc = sqlite3_step(insert_stmt);
  sqlite3_finalize(insert_stmt);

  if (insert_rc != SQLITE_DONE) {
    storage_.exec("ROLLBACK;");
    return false;
  }

  // mark those rows as rolled up so they are never counted twice
  const char* mark_sql =
      "UPDATE raw_process_samples SET daily_rolled_up = 1 "
      "WHERE date < ? AND daily_rolled_up = 0;";
  sqlite3_stmt* mark_stmt = nullptr;
  if (sqlite3_prepare_v2(db, mark_sql, -1, &mark_stmt, nullptr) != SQLITE_OK) {
    storage_.exec("ROLLBACK;");
    return false;
  }
  sqlite3_bind_text(mark_stmt, 1, today_date.c_str(), -1, SQLITE_TRANSIENT);
  const int mark_rc = sqlite3_step(mark_stmt);
  sqlite3_finalize(mark_stmt);

  if (mark_rc != SQLITE_DONE) {
    storage_.exec("ROLLBACK;");
    return false;
  }

  return storage_.exec("COMMIT;");
}

bool RollupEngine::finalize_battery_session(int64_t session_id,
                                            int64_t end_time,
                                            int end_battery_pct) {
  sqlite3* db = storage_.handle();
  if (db == nullptr) {
    return false;
  }

  if (!storage_.exec("BEGIN IMMEDIATE TRANSACTION;")) {
    return false;
  }

  // 1) save per-app energy breakdown for this battery session
  const char* app_sql = R"SQL(
    INSERT INTO session_app_summary (session_id, app_name, total_energy_joules, total_active_seconds)
    SELECT session_id, app_name, SUM(energy_joules), SUM(active_seconds)
    FROM raw_process_samples
    WHERE session_id = ?
    GROUP BY session_id, app_name
    ON CONFLICT(session_id, app_name) DO UPDATE SET
      total_energy_joules = excluded.total_energy_joules,
      total_active_seconds = excluded.total_active_seconds;
  )SQL";

  sqlite3_stmt* app_stmt = nullptr;
  if (sqlite3_prepare_v2(db, app_sql, -1, &app_stmt, nullptr) != SQLITE_OK) {
    storage_.exec("ROLLBACK;");
    return false;
  }
  sqlite3_bind_int64(app_stmt, 1, session_id);
  const int app_rc = sqlite3_step(app_stmt);
  sqlite3_finalize(app_stmt);
  if (app_rc != SQLITE_DONE) {
    storage_.exec("ROLLBACK;");
    return false;
  }

  // 2) compute total CPU energy (Joules) for this session
  double total_cpu_joules = 0.0;
  const char* cpu_sql =
      "SELECT COALESCE(SUM(energy_joules), 0.0) FROM raw_process_samples "
      "WHERE session_id = ?;";
  sqlite3_stmt* cpu_stmt = nullptr;
  if (sqlite3_prepare_v2(db, cpu_sql, -1, &cpu_stmt, nullptr) == SQLITE_OK) {
    sqlite3_bind_int64(cpu_stmt, 1, session_id);
    if (sqlite3_step(cpu_stmt) == SQLITE_ROW) {
      total_cpu_joules = sqlite3_column_double(cpu_stmt, 0);
    }
    sqlite3_finalize(cpu_stmt);
  }

  // 3) compute total battery discharge energy (average Watts * session duration)
  double avg_battery_watts = 0.0;
  const char* bat_sql =
      "SELECT COALESCE(AVG(battery_watts), 0.0) FROM raw_system_samples "
      "WHERE session_id = ? AND battery_watts IS NOT NULL;";
  sqlite3_stmt* bat_stmt = nullptr;
  if (sqlite3_prepare_v2(db, bat_sql, -1, &bat_stmt, nullptr) == SQLITE_OK) {
    sqlite3_bind_int64(bat_stmt, 1, session_id);
    if (sqlite3_step(bat_stmt) == SQLITE_ROW) {
      avg_battery_watts = sqlite3_column_double(bat_stmt, 0);
    }
    sqlite3_finalize(bat_stmt);
  }

  int64_t start_time = end_time;
  const char* start_sql = "SELECT start_time FROM charge_sessions WHERE id = ?;";
  sqlite3_stmt* start_stmt = nullptr;
  if (sqlite3_prepare_v2(db, start_sql, -1, &start_stmt, nullptr) == SQLITE_OK) {
    sqlite3_bind_int64(start_stmt, 1, session_id);
    if (sqlite3_step(start_stmt) == SQLITE_ROW) {
      start_time = sqlite3_column_int64(start_stmt, 0);
    }
    sqlite3_finalize(start_stmt);
  }

  const int64_t duration_sec = (end_time > start_time) ? (end_time - start_time) : 0;
  const double total_battery_joules =
      avg_battery_watts * static_cast<double>(duration_sec);

  // 4) mark the session as closed with final totals
  const char* close_sql = R"SQL(
    UPDATE charge_sessions
    SET end_time = ?,
        end_battery_pct = ?,
        total_cpu_joules = ?,
        total_battery_joules = ?,
        is_closed = 1
    WHERE id = ?;
  )SQL";

  sqlite3_stmt* close_stmt = nullptr;
  if (sqlite3_prepare_v2(db, close_sql, -1, &close_stmt, nullptr) != SQLITE_OK) {
    storage_.exec("ROLLBACK;");
    return false;
  }
  sqlite3_bind_int64(close_stmt, 1, end_time);
  sqlite3_bind_int(close_stmt, 2, end_battery_pct);
  sqlite3_bind_double(close_stmt, 3, total_cpu_joules);
  sqlite3_bind_double(close_stmt, 4, total_battery_joules);
  sqlite3_bind_int64(close_stmt, 5, session_id);

  const int close_rc = sqlite3_step(close_stmt);
  sqlite3_finalize(close_stmt);
  if (close_rc != SQLITE_DONE) {
    storage_.exec("ROLLBACK;");
    return false;
  }

  return storage_.exec("COMMIT;");
}

int RollupEngine::purge_obsolete_raw_data(
    const std::string& today_date, std::optional<int64_t> active_session_id) {
  sqlite3* db = storage_.handle();
  if (db == nullptr) {
    return 0;
  }

  if (!storage_.exec("BEGIN IMMEDIATE TRANSACTION;")) {
    return 0;
  }

  // double-lock rule: delete ONLY rows older than today_date AND not in an open session
  // + keep raw rows for the last 24 hours, so the GUI can show "last 24 hours"
  //   usage even right after midnight (they are already in daily_summary)
  const int64_t active_id = active_session_id.value_or(-1);
  const int64_t cutoff_24h = to_unix_seconds(std::chrono::system_clock::now()) - 24 * 3600;

  const char* del_proc_sql = R"SQL(
    DELETE FROM raw_process_samples
    WHERE date < ?
      AND daily_rolled_up = 1
      AND (session_id IS NULL OR (
            session_id != ? AND
            session_id IN (SELECT id FROM charge_sessions WHERE is_closed = 1)
          ))
      AND timestamp < ?;
  )SQL";

  const char* del_sys_sql = R"SQL(
    DELETE FROM raw_system_samples
    WHERE date < ?
      AND (session_id IS NULL OR (
            session_id != ? AND
            session_id IN (SELECT id FROM charge_sessions WHERE is_closed = 1)
          ))
      AND timestamp < ?;
  )SQL";

  int deleted_rows = 0;

  sqlite3_stmt* proc_stmt = nullptr;
  if (sqlite3_prepare_v2(db, del_proc_sql, -1, &proc_stmt, nullptr) != SQLITE_OK) {
    storage_.exec("ROLLBACK;");
    return 0;
  }
  sqlite3_bind_text(proc_stmt, 1, today_date.c_str(), -1, SQLITE_TRANSIENT);
  sqlite3_bind_int64(proc_stmt, 2, active_id);
  sqlite3_bind_int64(proc_stmt, 3, cutoff_24h);
  if (sqlite3_step(proc_stmt) != SQLITE_DONE) {
    sqlite3_finalize(proc_stmt);
    storage_.exec("ROLLBACK;");
    return 0;
  }
  deleted_rows += sqlite3_changes(db);
  sqlite3_finalize(proc_stmt);

  sqlite3_stmt* sys_stmt = nullptr;
  if (sqlite3_prepare_v2(db, del_sys_sql, -1, &sys_stmt, nullptr) != SQLITE_OK) {
    storage_.exec("ROLLBACK;");
    return 0;
  }
  sqlite3_bind_text(sys_stmt, 1, today_date.c_str(), -1, SQLITE_TRANSIENT);
  sqlite3_bind_int64(sys_stmt, 2, active_id);
  sqlite3_bind_int64(sys_stmt, 3, cutoff_24h);
  if (sqlite3_step(sys_stmt) != SQLITE_DONE) {
    sqlite3_finalize(sys_stmt);
    storage_.exec("ROLLBACK;");
    return 0;
  }
  deleted_rows += sqlite3_changes(db);
  sqlite3_finalize(sys_stmt);

  if (!storage_.exec("COMMIT;")) {
    return 0;
  }
  return deleted_rows;
}

}  // namespace powertracker