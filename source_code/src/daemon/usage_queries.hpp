#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "storage.hpp"
#include "types.hpp"

namespace powertracker {

// read-only SQL queries that answer the GUI's questions over D-Bus
// (the write side stays in Storage and RollupEngine)
class UsageQueries {
 public:
  explicit UsageQueries(Storage& storage);

  // energy per app since the given Unix time (raw samples, kept for 24 hours)
  // usage_queries.hpp
  std::vector<AppEnergySummary> app_usage_since(int64_t since_unix, bool battery_only = false) const;

  // energy per app for the last `days` days: daily_summary for past days
  // plus today's raw samples (today is not rolled up yet)
  std::vector<AppEnergySummary> app_usage_last_days(const std::string& today_date,
                                                    int days) const;

  // energy per app for one battery session; open sessions are read from raw
  // samples, closed ones from session_app_summary
  std::vector<AppEnergySummary> app_usage_for_session(const ChargeSessionInfo& s) const;

  // the open battery session, or the most recently closed one
  std::optional<ChargeSessionInfo> current_or_last_session() const;

  // one hour of energy split by power source, for the histograms
  struct HourBucket {
    int64_t hour_start = 0;  // Unix time of the full hour
    double ac_joules = 0.0;
    double battery_joules = 0.0;
  };
  // last 24 full hours (oldest first, always 24 entries; empty hours are 0).
  // app_name empty = all applications together
  std::vector<HourBucket> hourly_energy(int64_t now_unix, const std::string& app_name) const;

  // battery percent over time, one point per minute (oldest first)
  struct LevelPoint {
    int64_t time = 0;
    double percent = 0.0;
  };
  std::vector<LevelPoint> battery_levels_since(int64_t since_unix) const;

  // system measurements averaged per minute (for CSV export and tests)
  struct MinuteSample {
    int64_t minute = 0;
    double cpu_watts = 0.0;
    double battery_watts = -1.0;   // -1 = not on battery
    double battery_percent = -1.0; // -1 = no battery
    int samples = 0;               // raw samples in this minute
  };
  std::vector<MinuteSample> system_minutes_since(int64_t since_unix) const;

 private:
  std::vector<AppEnergySummary> run_app_query(const char* sql,
                                              const std::vector<std::string>& text_args,
                                              const std::vector<int64_t>& int_args) const;

  Storage& storage_;
};

}  // namespace powertracker
