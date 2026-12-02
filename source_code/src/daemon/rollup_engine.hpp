#pragma once

#include <cstdint>
#include <optional>
#include <string>

#include "storage.hpp"

namespace powertracker {

// summarizes raw power data into permanent tables and safely removes old raw rows
class RollupEngine {
 public:
  // holds a reference to Storage (does not own it)
  explicit RollupEngine(Storage& storage);

  // summarizes all unfinished past days (date < today_date) into daily_summary
  bool rollup_completed_days(const std::string& today_date);

  // closes a battery session and writes its app summary into session_app_summary
  bool finalize_battery_session(int64_t session_id, int64_t end_time,
                                int end_battery_pct);

  // deletes raw rows only if BOTH conditions hold:
  // 1) recorded before today_date (and already rolled up into daily_summary)
  // 2) does not belong to an open/active battery session
  // 3) older than 24 hours (raw data is kept for the last 24 hours)
  int purge_obsolete_raw_data(const std::string& today_date,
                              std::optional<int64_t> active_session_id);

 private:
  Storage& storage_;
};

}  // namespace powertracker