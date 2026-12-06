#pragma once

// D-Bus names shared by the daemon (server) and the Qt GUI (client).
// Both sides include this header so the names can never get out of sync.
//
// Interface summary (signatures use D-Bus type codes:
//   s=string, i=int32, x=int64, d=double, b=bool, a(...)=array of structs)
//
//   GetSnapshot() -> (x timestamp, s source, d total_watts, d cpu_percent,
//                     b on_battery, i battery_percent, s battery_status,
//                     d battery_watts, d battery_health,
//                     a(iisddd) processes)
//       Latest measurement. battery_* values are -1 / "" when unknown.
//       Each process: (pid, ppid, name, cpu_percent, watts, energy_joules)
//
//   GetAppUsage(s range) -> a(sdd)
//       Energy per application: (app_name, energy_joules, active_seconds).
//       range: "24h"     -> last 24 hours
//              "session" -> since the laptop was last unplugged
//              "week"    -> last 7 days (today included)
//
//   GetSessionInfo() -> (b exists, b is_open, x start_time, x end_time,
//                        i start_percent, i end_percent)
//       The battery session used by GetAppUsage("session").
//
//   GetProcesses() -> a(iissusiidddt)
//       Every process: (pid, ppid, name, app_name, uid, state, nice, threads,
//                       cpu_percent, watts, energy_joules, rss_kib).
//       app_name comes from the PID tree (daemon/app_resolver.hpp).
//
//   GetHourlyEnergy(s app) -> a(xdd)
//       24 entries, oldest first: (hour_start, joules_on_ac, joules_on_battery).
//       app = "" means all applications.
//
//   GetPowerHistory() -> a(xdd)
//       Last 10 minutes, one point per sample: (time, cpu_watts, battery_watts).
//
//   GetBatteryDetails() -> (d energy_now_wh, d energy_full_wh, d design_wh,
//                           d avg_discharge_watts, d remaining_hours)   -1 = unknown
//
//   GetBatteryHistory() -> a(xd)
//       Battery percent per minute, since unplugged (else the last 6 hours).
//
//   GetSystemMinutes() -> a(xdddi)
//       Last 24 hours per minute: (minute, avg cpu_watts, avg battery_watts or -1,
//       avg battery_percent or -1, number of raw samples). Used for CSV export.
//
//   GetAppPolicies() -> (b cpu_limit_supported, a(si) rules)
//       Battery rules of the CALLING user: (app_name, level)
//       level 0 Sınırsız, 1 Optimize (nice 10), 2 Kısıtlı (nice 19 + 25% CPU)
//
//   SetAppPolicy(s app, i level) -> (b ok, s message)
//       Stores a rule for the calling user; applied only while on battery,
//       and only to that user's own processes. level 0 removes the rule.
//
//   FreezeProcess(i pid)              -> (b ok, s message)   SIGSTOP
//   ResumeProcess(i pid)              -> (b ok, s message)   SIGCONT
//   SetProcessPriority(i pid, i nice) -> (b ok, s message)   renice
//       A normal user may only control his/her own processes and may only
//       lower the priority (raise the nice value). root may do anything.

namespace powertracker::dbus {

inline constexpr const char* kServiceName = "org.pardus.PowerTracker";
inline constexpr const char* kObjectPath = "/org/pardus/PowerTracker";
inline constexpr const char* kInterface = "org.pardus.PowerTracker1";

// range names accepted by GetAppUsage
inline constexpr const char* kRange24h = "24h";
inline constexpr const char* kRangeBattery24h = "battery_24h";
inline constexpr const char* kRangeSession = "session";
inline constexpr const char* kRangeWeek = "week";

}  // namespace powertracker::dbus
