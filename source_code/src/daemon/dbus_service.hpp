#pragma once

// sd-bus: D-Bus library of systemd (package libsystemd-dev)
#include <systemd/sd-bus.h>

#include <atomic>
#include <chrono>
#include <functional>
#include <optional>
#include <string>

#include "process_control.hpp"
#include "types.hpp"
#include "usage_queries.hpp"


namespace powertracker {

// Publishes the daemon on D-Bus as "org.pardus.PowerTracker" and answers
// the GUI's method calls (see common/dbus_names.hpp for the full interface).
//
// D-Bus is the IPC (inter-process communication) channel between the root
// daemon and the GUI running as a normal user. The bus daemon (dbus-daemon)
// routes messages and tells us WHO sent each message (uid), which we use for
// permission checks in ProcessControl.
//
// Everything runs in the daemon's single main thread: between two samples
// the main loop calls process_until(), which waits for D-Bus messages and
// handles them. No locks are needed because nothing runs in parallel.
class DbusService {
 public:
  // flush_pending writes the RAM buffer to SQLite so queries see the latest data
  DbusService(UsageQueries& queries, std::function<void()> flush_pending);
  ~DbusService();

  DbusService(const DbusService&) = delete;
  DbusService& operator=(const DbusService&) = delete;

  // connects to the system bus (or the user's session bus for testing),
  // registers the object and takes the service name
  bool start(bool use_session_bus);

  // handles incoming D-Bus messages until `deadline` or until running == false
  void process_until(std::chrono::steady_clock::time_point deadline,
                     const std::atomic<bool>& running);

  // stores the newest measurement for GetSnapshot
  void update_snapshot(const SystemPowerSnapshot& snapshot) { last_snapshot_ = snapshot; }

 private:
  // sd-bus calls this static function for every message sent to our object
  static int on_message(sd_bus_message* m, void* userdata, sd_bus_error* ret_error);

  int handle_get_snapshot(sd_bus_message* m);
  int handle_get_app_usage(sd_bus_message* m);
  int handle_get_session_info(sd_bus_message* m);
  int handle_control(sd_bus_message* m, const std::string& member);
  int handle_introspect(sd_bus_message* m);

  // uid of the user who sent the message, as reported by the bus
  std::optional<uid_t> caller_uid(sd_bus_message* m) const;

  UsageQueries& queries_;
  std::function<void()> flush_pending_;
  ProcessControl control_;
  std::optional<SystemPowerSnapshot> last_snapshot_;

  sd_bus* bus_ = nullptr;
  sd_bus_slot* slot_ = nullptr;
};

}  // namespace powertracker
