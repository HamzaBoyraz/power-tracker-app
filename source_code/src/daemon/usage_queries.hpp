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
  std::vector<AppEnergySummary> app_usage_since(int64_t since_unix) const;

  // energy per app for the last `days` days: daily_summary for past days
  // plus today's raw samples (today is not rolled up yet)
  std::vector<AppEnergySummary> app_usage_last_days(const std::string& today_date,
                                                    int days) const;

  // energy per app for one battery session; open sessions are read from raw
  // samples, closed ones from session_app_summary
  std::vector<AppEnergySummary> app_usage_for_session(const ChargeSessionInfo& s) const;

  // the open battery session, or the most recently closed one
  std::optional<ChargeSessionInfo> current_or_last_session() const;

 private:
  std::vector<AppEnergySummary> run_app_query(const char* sql,
                                              const std::vector<std::string>& text_args,
                                              const std::vector<int64_t>& int_args) const;

  Storage& storage_;
};

}  // namespace powertracker
