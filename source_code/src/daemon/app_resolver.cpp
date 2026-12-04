#include "app_resolver.hpp"

#include <array>
#include <string_view>

namespace powertracker {

namespace {

// Names (/proc/<pid>/comm, max 15 characters) of processes that launch
// applications but are not applications themselves.
constexpr std::array<std::string_view, 40> kBoundaryNames = {
    // init, services, session
    "systemd", "init", "kthreadd", "dbus-daemon", "dbus-broker", "dbus-run-sessio",
    "login", "sshd", "sudo", "su", "pkexec", "runuser", "lightdm", "gdm",
    "gdm-session-wor", "sddm", "sddm-helper", "xfce4-session", "gnome-session-b",
    "startplasma-x11", "plasmashell", "kwin_x11", "kwin_wayland", "gnome-shell",
    "xfce4-panel", "xfdesktop", "wrapper-2.0", "panel-1-whisker", "Thunar",
    // shells and terminal multiplexers
    "bash", "sh", "dash", "zsh", "fish", "tmux: server", "screen",
    // terminal emulators
    "xfce4-terminal", "gnome-terminal-", "konsole", "xterm"};

constexpr int kMaxDepth = 64;  // protects against broken (cyclic) parent chains

}  // namespace

bool AppResolver::is_boundary(const std::string& comm) {
  for (const auto name : kBoundaryNames) {
    if (comm == name) return true;
  }
  return false;
}

std::unordered_map<int, std::string> AppResolver::resolve(
    const std::vector<ProcessStat>& procs) const {
  // index the snapshot by pid so parents can be looked up in O(1)
  std::unordered_map<int, const ProcessStat*> by_pid;
  by_pid.reserve(procs.size());
  for (const auto& p : procs) {
    by_pid[p.pid] = &p;
  }

  std::unordered_map<int, std::string> result;
  result.reserve(procs.size());

  for (const auto& p : procs) {
    if (p.pid == 2 || p.ppid == 2) {
      result[p.pid] = "kernel";
      continue;
    }
    // a boundary process (e.g. bash itself) is its own application
    if (p.pid == 1 || is_boundary(p.comm)) {
      result[p.pid] = p.comm;
      continue;
    }

    const ProcessStat* root = &p;
    for (int depth = 0; depth < kMaxDepth; ++depth) {
      auto parent_it = by_pid.find(root->ppid);
      if (parent_it == by_pid.end()) break;  // parent already exited
      const ProcessStat* parent = parent_it->second;
      // stop below boundaries and where the owner changes
      // (a root-owned helper is not part of the user's application)
      if (parent->pid <= 2 || is_boundary(parent->comm) || parent->uid != root->uid) {
        break;
      }
      root = parent;
    }
    result[p.pid] = root->comm;
  }
  return result;
}

}  // namespace powertracker
