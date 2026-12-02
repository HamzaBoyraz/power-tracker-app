#include "dbus_service.hpp"

#include <systemd/sd-bus.h>

#include <cstring>
#include <iostream>
#include <thread>

#include "dbus_names.hpp"
#include "storage.hpp"

namespace powertracker {

namespace {

constexpr const char* kErrInvalidArgs = "org.freedesktop.DBus.Error.InvalidArgs";
constexpr const char* kErrAccessDenied = "org.freedesktop.DBus.Error.AccessDenied";

// Introspection XML: lets tools like `busctl introspect` and `d-feet`
// list our methods and their argument types.
constexpr const char* kIntrospectXml = R"XML(<!DOCTYPE node PUBLIC "-//freedesktop//DTD D-BUS Object Introspection 1.0//EN"
 "http://www.freedesktop.org/standards/dbus/1.0/introspect.dtd">
<node>
  <interface name="org.freedesktop.DBus.Introspectable">
    <method name="Introspect"><arg name="xml" type="s" direction="out"/></method>
  </interface>
  <interface name="org.freedesktop.DBus.Peer">
    <method name="Ping"/>
    <method name="GetMachineId"><arg name="machine_uuid" type="s" direction="out"/></method>
  </interface>
  <interface name="org.pardus.PowerTracker1">
    <method name="GetSnapshot">
      <arg name="timestamp" type="x" direction="out"/>
      <arg name="source" type="s" direction="out"/>
      <arg name="total_watts" type="d" direction="out"/>
      <arg name="cpu_percent" type="d" direction="out"/>
      <arg name="on_battery" type="b" direction="out"/>
      <arg name="battery_percent" type="i" direction="out"/>
      <arg name="battery_status" type="s" direction="out"/>
      <arg name="battery_watts" type="d" direction="out"/>
      <arg name="battery_health" type="d" direction="out"/>
      <arg name="processes" type="a(iisddd)" direction="out"/>
    </method>
    <method name="GetAppUsage">
      <arg name="range" type="s" direction="in"/>
      <arg name="apps" type="a(sdd)" direction="out"/>
    </method>
    <method name="GetSessionInfo">
      <arg name="exists" type="b" direction="out"/>
      <arg name="is_open" type="b" direction="out"/>
      <arg name="start_time" type="x" direction="out"/>
      <arg name="end_time" type="x" direction="out"/>
      <arg name="start_percent" type="i" direction="out"/>
      <arg name="end_percent" type="i" direction="out"/>
    </method>
    <method name="FreezeProcess">
      <arg name="pid" type="i" direction="in"/>
      <arg name="ok" type="b" direction="out"/>
      <arg name="message" type="s" direction="out"/>
    </method>
    <method name="ResumeProcess">
      <arg name="pid" type="i" direction="in"/>
      <arg name="ok" type="b" direction="out"/>
      <arg name="message" type="s" direction="out"/>
    </method>
    <method name="SetProcessPriority">
      <arg name="pid" type="i" direction="in"/>
      <arg name="nice" type="i" direction="in"/>
      <arg name="ok" type="b" direction="out"/>
      <arg name="message" type="s" direction="out"/>
    </method>
  </interface>
</node>
)XML";

// sd-bus returns negative errno values on failure
std::string errno_text(int r) { return std::strerror(-r); }

// sends an array of (app_name, joules, seconds) as the reply "a(sdd)"
int reply_app_list(sd_bus_message* m, const std::vector<AppEnergySummary>& apps) {
  sd_bus_message* reply = nullptr;
  int r = sd_bus_message_new_method_return(m, &reply);
  if (r < 0) return r;
  r = sd_bus_message_open_container(reply, 'a', "(sdd)");
  for (const auto& app : apps) {
    if (r < 0) break;
    r = sd_bus_message_append(reply, "(sdd)", app.app_name.c_str(),
                              app.total_energy_joules, app.total_active_seconds);
  }
  if (r >= 0) r = sd_bus_message_close_container(reply);
  if (r >= 0) r = sd_bus_send(nullptr, reply, nullptr);
  sd_bus_message_unref(reply);
  return r < 0 ? r : 1;
}

}  // namespace

DbusService::DbusService(UsageQueries& queries, std::function<void()> flush_pending)
    : queries_(queries), flush_pending_(std::move(flush_pending)) {}

DbusService::~DbusService() {
  if (slot_ != nullptr) {
    sd_bus_slot_unref(slot_);
  }
  if (bus_ != nullptr) {
    sd_bus_flush_close_unref(bus_);
  }
}

bool DbusService::start(bool use_session_bus) {
  int r = use_session_bus ? sd_bus_open_user(&bus_) : sd_bus_open_system(&bus_);
  if (r < 0) {
    std::cerr << "[dbus] " << (use_session_bus ? "Oturum" : "Sistem")
              << " veri yoluna baglanilamadi: " << errno_text(r) << "\n";
    return false;
  }

  // one callback receives every method call sent to our object path
  r = sd_bus_add_object(bus_, &slot_, dbus::kObjectPath, &DbusService::on_message, this);
  if (r < 0) {
    std::cerr << "[dbus] Nesne kaydedilemedi: " << errno_text(r) << "\n";
    return false;
  }

  r = sd_bus_request_name(bus_, dbus::kServiceName, 0);
  if (r < 0) {
    std::cerr << "[dbus] '" << dbus::kServiceName << "' ismi alinamadi: " << errno_text(r)
              << "\n";
    if (r == -EEXIST) {
      std::cerr << "[dbus] Baska bir power-tracker-daemon zaten calisiyor olabilir.\n";
    } else if (!use_session_bus) {
      std::cerr << "[dbus] Daemon root olarak calismali ve "
                   "/usr/share/dbus-1/system.d/org.pardus.PowerTracker.conf kurulu olmali.\n"
                   "[dbus] Kurulum yapmadan denemek icin: --session-bus\n";
    }
    return false;
  }
  std::cout << "[dbus] " << (use_session_bus ? "Oturum" : "Sistem")
            << " veri yolunda yayinda: " << dbus::kServiceName << "\n";
  return true;
}

void DbusService::process_until(std::chrono::steady_clock::time_point deadline,
                                const std::atomic<bool>& running) {
  if (bus_ == nullptr) {
    std::this_thread::sleep_until(deadline);
    return;
  }
  while (running.load()) {
    // sd_bus_process handles ONE pending message; > 0 means "call me again"
    const int r = sd_bus_process(bus_, nullptr);
    if (r < 0) {
      std::cerr << "[dbus] Mesaj islenemedi: " << errno_text(r) << "\n";
    }
    if (r > 0) {
      continue;
    }
    const auto now = std::chrono::steady_clock::now();
    if (now >= deadline) {
      break;
    }
    // sleep until a message arrives or the next sample is due (max 1 s so
    // Ctrl+C / systemctl stop is noticed quickly)
    auto wait = std::chrono::duration_cast<std::chrono::microseconds>(deadline - now);
    if (wait > std::chrono::seconds(1)) {
      wait = std::chrono::seconds(1);
    }
    sd_bus_wait(bus_, static_cast<uint64_t>(wait.count()));
  }
}

int DbusService::on_message(sd_bus_message* m, void* userdata, sd_bus_error* /*ret_error*/) {
  auto* self = static_cast<DbusService*>(userdata);

  if (sd_bus_message_is_method_call(m, "org.freedesktop.DBus.Introspectable", "Introspect")) {
    return self->handle_introspect(m);
  }
  if (sd_bus_message_is_method_call(m, dbus::kInterface, "GetSnapshot")) {
    return self->handle_get_snapshot(m);
  }
  if (sd_bus_message_is_method_call(m, dbus::kInterface, "GetAppUsage")) {
    return self->handle_get_app_usage(m);
  }
  if (sd_bus_message_is_method_call(m, dbus::kInterface, "GetSessionInfo")) {
    return self->handle_get_session_info(m);
  }
  for (const char* member : {"FreezeProcess", "ResumeProcess", "SetProcessPriority"}) {
    if (sd_bus_message_is_method_call(m, dbus::kInterface, member)) {
      return self->handle_control(m, member);
    }
  }
  return 0;  // not ours: sd-bus answers with an "unknown method" error
}

int DbusService::handle_introspect(sd_bus_message* m) {
  return sd_bus_reply_method_return(m, "s", kIntrospectXml);
}

int DbusService::handle_get_snapshot(sd_bus_message* m) {
  sd_bus_message* reply = nullptr;
  int r = sd_bus_message_new_method_return(m, &reply);
  if (r < 0) return r;

  // before the first measurement we answer with an empty snapshot
  const SystemPowerSnapshot empty{};
  const SystemPowerSnapshot& s = last_snapshot_ ? *last_snapshot_ : empty;
  const int64_t ts = last_snapshot_ ? to_unix_seconds(s.timestamp) : 0;

  const bool on_battery = s.battery && s.battery->is_on_battery;
  const int bat_pct = s.battery ? s.battery->capacity_percent : -1;
  const std::string bat_status = s.battery ? s.battery->status : "";
  const double bat_watts =
      (s.battery && s.battery->discharge_watts) ? *s.battery->discharge_watts : -1.0;
  const double bat_health =
      (s.battery && s.battery->health_percent) ? *s.battery->health_percent : -1.0;

  r = sd_bus_message_append(reply, "xsddbisdd", ts, to_string(s.source_type),
                            s.total_power_watts, s.total_cpu_percent, on_battery ? 1 : 0,
                            bat_pct, bat_status.c_str(), bat_watts, bat_health);
  if (r >= 0) r = sd_bus_message_open_container(reply, 'a', "(iisddd)");
  for (const auto& p : s.processes) {
    if (r < 0) break;
    r = sd_bus_message_append(reply, "(iisddd)", p.pid, p.ppid, p.name.c_str(),
                              p.cpu_percent, p.power_watts, p.cumulative_energy_joules);
  }
  if (r >= 0) r = sd_bus_message_close_container(reply);
  if (r >= 0) r = sd_bus_send(nullptr, reply, nullptr);
  sd_bus_message_unref(reply);
  return r < 0 ? r : 1;
}

int DbusService::handle_get_app_usage(sd_bus_message* m) {
  const char* range = nullptr;
  int r = sd_bus_message_read(m, "s", &range);
  if (r < 0) return r;

  if (flush_pending_) {
    flush_pending_();  // include samples still waiting in RAM
  }

  const auto now = std::chrono::system_clock::now();
  const std::string wanted = range ? range : "";
  if (wanted == dbus::kRange24h) {
    return reply_app_list(m, queries_.app_usage_since(to_unix_seconds(now) - 24 * 3600));
  }
  if (wanted == dbus::kRangeWeek) {
    return reply_app_list(m, queries_.app_usage_last_days(format_local_date(now), 7));
  }
  if (wanted == dbus::kRangeSession) {
    const auto session = queries_.current_or_last_session();
    if (!session) {
      return reply_app_list(m, {});
    }
    return reply_app_list(m, queries_.app_usage_for_session(*session));
  }
  return sd_bus_reply_method_errorf(m, kErrInvalidArgs,
                                    "Geçersiz aralık '%s' (24h, session veya week olmalı)",
                                    wanted.c_str());
}

int DbusService::handle_get_session_info(sd_bus_message* m) {
  if (flush_pending_) {
    flush_pending_();
  }
  const auto s = queries_.current_or_last_session();
  if (!s) {
    return sd_bus_reply_method_return(m, "bbxxii", 0, 0, int64_t{0}, int64_t{0}, -1, -1);
  }
  return sd_bus_reply_method_return(m, "bbxxii", 1, s->is_closed ? 0 : 1, s->start_time,
                                    s->end_time, s->start_battery_pct, s->end_battery_pct);
}

std::optional<uid_t> DbusService::caller_uid(sd_bus_message* m) const {
  // Ask the bus who sent this message. dbus-daemon gets the uid from the
  // kernel (SO_PEERCRED) when the client connects, so it cannot be faked.
  sd_bus_creds* creds = nullptr;
  if (sd_bus_query_sender_creds(m, SD_BUS_CREDS_EUID | SD_BUS_CREDS_UID, &creds) < 0) {
    return std::nullopt;
  }
  uid_t uid = 0;
  std::optional<uid_t> result;
  if (sd_bus_creds_get_euid(creds, &uid) >= 0 || sd_bus_creds_get_uid(creds, &uid) >= 0) {
    result = uid;
  }
  sd_bus_creds_unref(creds);
  return result;
}

int DbusService::handle_control(sd_bus_message* m, const std::string& member) {
  int32_t pid = 0;
  int32_t nice_value = 0;
  int r = (member == "SetProcessPriority") ? sd_bus_message_read(m, "ii", &pid, &nice_value)
                                           : sd_bus_message_read(m, "i", &pid);
  if (r < 0) return r;

  const auto uid = caller_uid(m);
  if (!uid) {
    // fail closed: if we cannot tell who is asking, we refuse
    return sd_bus_reply_method_errorf(m, kErrAccessDenied, "İsteği gönderen kullanıcı belirlenemedi");
  }

  ControlResult result;
  if (member == "FreezeProcess") {
    result = control_.freeze(pid, *uid);
  } else if (member == "ResumeProcess") {
    result = control_.resume(pid, *uid);
  } else {
    result = control_.set_priority(pid, nice_value, *uid);
  }
  std::cout << "[mudahale] uid=" << *uid << " " << member << "(" << pid
            << (member == "SetProcessPriority" ? ", " + std::to_string(nice_value) : "")
            << ") -> " << (result.ok ? "OK" : "RED") << ": " << result.message << "\n";
  return sd_bus_reply_method_return(m, "bs", result.ok ? 1 : 0, result.message.c_str());
}

}  // namespace powertracker
