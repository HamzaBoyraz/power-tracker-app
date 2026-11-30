#pragma once

#include <sqlite3.h>

#include <chrono>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "types.hpp"

namespace powertracker {

// formats a time_point as local "YYYY-MM-DD" string (used for daily grouping)
std::string format_local_date(std::chrono::system_clock::time_point tp);

// converts a time_point to Unix epoch seconds
int64_t to_unix_seconds(std::chrono::system_clock::time_point tp);

// manages the SQLite database connection, schema, batch writes, and sessions
class Storage {
 public:
  explicit Storage(std::string db_path);
  ~Storage();

  // disable copying so two objects do not close the same sqlite3* pointer twice
  Storage(const Storage&) = delete;
  Storage& operator=(const Storage&) = delete;

  // opens the database file, enables WAL mode, and creates tables if missing
  bool init();

  // returns the active (unclosed) battery session id if one exists
  std::optional<int64_t> get_open_session_id() const;

  // opens a new battery session and returns its id
  std::optional<int64_t> start_battery_session(int64_t start_time,
                                               int start_battery_pct);

  // writes a batch of buffered snapshots to SQLite in a single transaction
  bool flush_batch(const std::vector<SystemPowerSnapshot>& batch,
                   std::optional<int64_t> active_session_id);

  // deletes all permanent summary history (called only when user asks to clear)
  bool clear_all_history();

  // executes a simple SQL statement with no result rows
  bool exec(const std::string& sql) const;

  // exposes the raw SQLite handle for RollupEngine in the next step
  sqlite3* handle() const noexcept { return db_; }

 private:
  bool create_schema() const;

  std::string db_path_;
  sqlite3* db_ = nullptr;
};

}  // namespace powertracker