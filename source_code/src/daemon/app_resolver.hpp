#pragma once

#include <string>
#include <unordered_map>
#include <vector>

#include "types.hpp"

namespace powertracker {

// Groups processes into applications using the process tree (PPID links).
//
// A browser or an editor starts many helper processes with different names
// (firefox -> "Isolated Web Co", "RDD Process", "WebExtensions"...). To show
// them as ONE application, every process climbs up its parent chain and stops
// right below a "boundary": a process that starts other programs but is not
// itself part of them (PID 1, systemd, a shell, the desktop session, a
// terminal, sudo...). The topmost process below the boundary is the
// application root, and its name becomes the application name.
//
//   systemd(1) -> xfce4-session -> firefox -> Isolated Web Co
//                 ^ boundary       ^ app root = "firefox"
//
//   xfce4-terminal -> bash -> stress-ng -> stress-ng-cpu
//                     ^ boundary ^ app root = "stress-ng"
//
// Kernel threads (children of kthreadd, PID 2) are grouped as "kernel".
class AppResolver {
 public:
  // returns pid -> application name for every process in the list
  std::unordered_map<int, std::string> resolve(const std::vector<ProcessStat>& procs) const;

  // true if a process with this name only launches other programs
  static bool is_boundary(const std::string& comm);
};

}  // namespace powertracker
