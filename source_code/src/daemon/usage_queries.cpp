#include "usage_queries.hpp"

#include <sqlite3.h>

#include <cstdio>
#include <ctime>

namespace powertracker {

namespace {

// returns the local date `days_back` days before today_date ("YYYY-MM-DD")
std::string shift_date(const std::string& today_date, int days_back) {
  std::tm tm{};
  if (sscanf(today_date.c_str(), "%d-%d-%d", &tm.tm_year, &tm.tm_mon, &tm.tm_mday) != 3) {
    return today_date;
  }
  tm.tm_year -= 1900;
  tm.tm_mon -= 1;
  tm.tm_mday -= days_back;  // mktime normalizes negative days into earlier months
  tm.tm_hour = 12;          // noon avoids daylight-saving edge cases
  tm.tm_isdst = -1;
  std::mktime(&tm);
  char buf[16];
  std::strftime(buf, sizeof(buf), "%Y-%m-%d", &tm);
  return std::string(buf);
}

}  // namespace

UsageQueries::UsageQueries(Storage& storage) : storage_(storage) {}

// prepares the SQL, binds text parameters first and then integer parameters
// (in the order of the '?' marks), and collects (app_name, joules, seconds) rows
std::vector<AppEnergySummary> UsageQueries::run_app_query(
    const char* sql, const std::vector<std::string>& text_args,
    const std::vector<int64_t>& int_args) const {
  std::vector<AppEnergySummary> result;
  sqlite3* db = storage_.handle();
  if (db == nullptr) {
    return result;
  }

  sqlite3_stmt* stmt = nullptr;
  if (sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr) != SQLITE_OK) {
    return result;
  }
  int index = 1;
  for (const auto& text : text_args) {
    sqlite3_bind_text(stmt, index++, text.c_str(), -1, SQLITE_TRANSIENT);
  }
  for (const int64_t value : int_args) {
    sqlite3_bind_int64(stmt, index++, value);
  }

  while (sqlite3_step(stmt) == SQLITE_ROW) {
    AppEnergySummary row;
    const unsigned char* name = sqlite3_column_text(stmt, 0);
    row.app_name = name ? reinterpret_cast<const char*>(name) : "";
    row.total_energy_joules = sqlite3_column_double(stmt, 1);
    row.total_active_seconds = sqlite3_column_double(stmt, 2);
    result.push_back(std::move(row));
  }
  sqlite3_finalize(stmt);
  return result;
}

// usage_queries.cpp
std::vector<AppEnergySummary> UsageQueries::app_usage_since(
    int64_t since_unix, bool battery_only) const {
  const char* sql = battery_only
      ? R"SQL(
          SELECT app_name, SUM(energy_joules) AS e, SUM(active_seconds)
          FROM raw_process_samples
          WHERE timestamp >= ? AND on_battery = 1
          GROUP BY app_name
          ORDER BY e DESC;
        )SQL"
      : R"SQL(
          SELECT app_name, SUM(energy_joules) AS e, SUM(active_seconds)
          FROM raw_process_samples
          WHERE timestamp >= ?
          GROUP BY app_name
          ORDER BY e DESC;
        )SQL";
  return run_app_query(sql, {}, {since_unix});
}

std::vector<AppEnergySummary> UsageQueries::app_usage_last_days(
    const std::string& today_date, int days) const {
  const std::string first_date = shift_date(today_date, days - 1);
  // UNION ALL joins two result sets; the outer query sums them per app.
  // Past days come only from daily_summary and today only from raw samples,
  // so no sample is counted twice.
  const char* sql = R"SQL(
    SELECT app_name, SUM(e) AS total, SUM(s) FROM (
      SELECT app_name, total_energy_joules AS e, total_active_seconds AS s
      FROM daily_summary
      WHERE date >= ? AND date < ?
      UNION ALL
      SELECT app_name, energy_joules, active_seconds
      FROM raw_process_samples
      WHERE date = ?
    )
    GROUP BY app_name
    ORDER BY total DESC;
  )SQL";
  return run_app_query(sql, {first_date, today_date, today_date}, {});
}

std::vector<AppEnergySummary> UsageQueries::app_usage_for_session(
    const ChargeSessionInfo& session) const {
  if (!session.is_closed) {
    const char* sql = R"SQL(
      SELECT app_name, SUM(energy_joules) AS e, SUM(active_seconds)
      FROM raw_process_samples
      WHERE session_id = ?
      GROUP BY app_name
      ORDER BY e DESC;
    )SQL";
    return run_app_query(sql, {}, {session.id});
  }
  const char* sql = R"SQL(
    SELECT app_name, total_energy_joules AS e, total_active_seconds
    FROM session_app_summary
    WHERE session_id = ?
    ORDER BY e DESC;
  )SQL";
  return run_app_query(sql, {}, {session.id});
}

std::optional<ChargeSessionInfo> UsageQueries::current_or_last_session() const {
  sqlite3* db = storage_.handle();
  if (db == nullptr) {
    return std::nullopt;
  }
  // open session first (is_closed = 0 sorts before 1), then the newest one
  const char* sql = R"SQL(
    SELECT id, start_time, COALESCE(end_time, 0), COALESCE(start_battery_pct, -1),
           COALESCE(end_battery_pct, -1), total_cpu_joules, total_battery_joules, is_closed
    FROM charge_sessions
    ORDER BY is_closed ASC, id DESC
    LIMIT 1;
  )SQL";
  sqlite3_stmt* stmt = nullptr;
  if (sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr) != SQLITE_OK) {
    return std::nullopt;
  }
  std::optional<ChargeSessionInfo> result;
  if (sqlite3_step(stmt) == SQLITE_ROW) {
    ChargeSessionInfo info;
    info.id = sqlite3_column_int64(stmt, 0);
    info.start_time = sqlite3_column_int64(stmt, 1);
    info.end_time = sqlite3_column_int64(stmt, 2);
    info.start_battery_pct = sqlite3_column_int(stmt, 3);
    info.end_battery_pct = sqlite3_column_int(stmt, 4);
    info.total_cpu_joules = sqlite3_column_double(stmt, 5);
    info.total_battery_joules = sqlite3_column_double(stmt, 6);
    info.is_closed = sqlite3_column_int(stmt, 7) != 0;
    result = info;
  }
  sqlite3_finalize(stmt);
  return result;
}

std::vector<UsageQueries::HourBucket> UsageQueries::hourly_energy(
    int64_t now_unix, const std::string& app_name) const {
  // buckets start at full hours; Turkey's UTC+3 offset is a whole number of
  // hours, so Unix hour boundaries are also local clock hours
  const int64_t current_hour = now_unix - (now_unix % 3600);
  const int64_t first_hour = current_hour - 23 * 3600;

  std::vector<HourBucket> buckets(24);
  for (int i = 0; i < 24; ++i) {
    buckets[i].hour_start = first_hour + i * 3600;
  }

  sqlite3* db = storage_.handle();
  if (db == nullptr) return buckets;

  // (timestamp - first_hour) / 3600 = bucket index 0..23 (integer division)
  const char* sql = R"SQL(
    SELECT (timestamp - ?1) / 3600 AS bucket,
           SUM(CASE WHEN on_battery = 0 THEN energy_joules ELSE 0 END),
           SUM(CASE WHEN on_battery = 1 THEN energy_joules ELSE 0 END)
    FROM raw_process_samples
    WHERE timestamp >= ?1 AND (?2 = '' OR app_name = ?2)
    GROUP BY bucket;
  )SQL";
  sqlite3_stmt* stmt = nullptr;
  if (sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr) != SQLITE_OK) return buckets;
  sqlite3_bind_int64(stmt, 1, first_hour);
  sqlite3_bind_text(stmt, 2, app_name.c_str(), -1, SQLITE_TRANSIENT);
  while (sqlite3_step(stmt) == SQLITE_ROW) {
    const int64_t index = sqlite3_column_int64(stmt, 0);
    if (index < 0 || index >= 24) continue;
    buckets[index].ac_joules = sqlite3_column_double(stmt, 1);
    buckets[index].battery_joules = sqlite3_column_double(stmt, 2);
  }
  sqlite3_finalize(stmt);
  return buckets;
}

std::vector<UsageQueries::LevelPoint> UsageQueries::battery_levels_since(
    int64_t since_unix) const {
  std::vector<LevelPoint> points;
  sqlite3* db = storage_.handle();
  if (db == nullptr) return points;
  const char* sql = R"SQL(
    SELECT (timestamp / 60) * 60 AS minute, AVG(battery_percent)
    FROM raw_system_samples
    WHERE timestamp >= ? AND battery_percent IS NOT NULL
    GROUP BY minute
    ORDER BY minute;
  )SQL";
  sqlite3_stmt* stmt = nullptr;
  if (sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr) != SQLITE_OK) return points;
  sqlite3_bind_int64(stmt, 1, since_unix);
  while (sqlite3_step(stmt) == SQLITE_ROW) {
    points.push_back({sqlite3_column_int64(stmt, 0), sqlite3_column_double(stmt, 1)});
  }
  sqlite3_finalize(stmt);
  return points;
}

std::vector<UsageQueries::MinuteSample> UsageQueries::system_minutes_since(int64_t since_unix) const {
  std::vector<MinuteSample> rows;
  sqlite3* db = storage_.handle();
  if (db == nullptr) return rows;
  const char* sql = R"SQL(
    SELECT (timestamp / 60) * 60 AS minute, AVG(cpu_watts),
           COALESCE(AVG(battery_watts), -1), COALESCE(AVG(battery_percent), -1), COUNT(*)
    FROM raw_system_samples
    WHERE timestamp >= ?
    GROUP BY minute
    ORDER BY minute;
  )SQL";
  sqlite3_stmt* stmt = nullptr;
  if (sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr) != SQLITE_OK) return rows;
  sqlite3_bind_int64(stmt, 1, since_unix);
  while (sqlite3_step(stmt) == SQLITE_ROW) {
    rows.push_back({sqlite3_column_int64(stmt, 0), sqlite3_column_double(stmt, 1),
                    sqlite3_column_double(stmt, 2), sqlite3_column_double(stmt, 3),
                    sqlite3_column_int(stmt, 4)});
  }
  sqlite3_finalize(stmt);
  return rows;
}

}  // namespace powertracker
