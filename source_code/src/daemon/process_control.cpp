#include "process_control.hpp"

#include <sys/resource.h>  // getpriority, setpriority
#include <sys/stat.h>      // stat: who owns /proc/<pid>
#include <unistd.h>        // getpid

#include <array>
#include <cerrno>
#include <chrono>
#include <csignal>  // kill, SIGSTOP, SIGCONT
#include <filesystem>
#include <fstream>
#include <optional>
#include <sstream>
#include <string>
#include <thread>

namespace powertracker {

namespace {

namespace fs = std::filesystem;

// processes that must never be frozen: stopping them would freeze the whole
// desktop (display server, window manager) or break this application itself.
// Names are /proc/<pid>/comm values, which the kernel cuts to 15 characters.
constexpr std::array<const char*, 18> kProtectedNames = {
    "systemd",       "systemd-journal", "systemd-logind", "dbus-daemon",
    "dbus-broker",   "Xorg",            "Xwayland",       "gnome-shell",
    "xfwm4",         "xfce4-session",   "kwin_x11",       "kwin_wayland",
    "lightdm",       "gdm",             "gdm-session-wor", "sddm",
    "power-tracker-d", "power-tracker-g"};

struct ProcInfo {
  std::string comm;
  char state = '?';  // R running, S sleeping, T stopped, Z zombie ...
  int ppid = 0;
};

// reads /proc/<pid>/stat; format: "<pid> (<comm>) <state> <ppid> ..."
// comm may contain spaces or ')', so we search for the LAST ')'
std::optional<ProcInfo> read_proc_info(pid_t pid) {
  std::ifstream file("/proc/" + std::to_string(pid) + "/stat");
  std::string line;
  if (!file || !std::getline(file, line)) {
    return std::nullopt;
  }
  const auto open = line.find('(');
  const auto close = line.rfind(')');
  if (open == std::string::npos || close == std::string::npos || close < open) {
    return std::nullopt;
  }
  ProcInfo info;
  info.comm = line.substr(open + 1, close - open - 1);
  std::istringstream rest(line.substr(close + 1));
  rest >> info.state >> info.ppid;
  return info;
}

std::optional<uid_t> process_owner(pid_t pid) {
  struct stat st {};
  if (stat(("/proc/" + std::to_string(pid)).c_str(), &st) != 0) {
    return std::nullopt;
  }
  return st.st_uid;
}

// waits (max 500 ms) until the process state matches what we expect.
// Signals are delivered asynchronously, so we confirm the result instead of
// assuming it. Returns the waited time in milliseconds, or -1 on timeout.
long wait_for_state(pid_t pid, bool want_stopped) {
  const auto start = std::chrono::steady_clock::now();
  for (int i = 0; i < 100; ++i) {
    const auto info = read_proc_info(pid);
    if (!info) {
      return -1;  // process exited
    }
    const bool stopped = (info->state == 'T' || info->state == 't');
    if (stopped == want_stopped) {
      return std::chrono::duration_cast<std::chrono::milliseconds>(
                 std::chrono::steady_clock::now() - start)
          .count();
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(5));
  }
  return -1;
}

std::string label(pid_t pid, const std::string& comm) {
  return comm + " (PID " + std::to_string(pid) + ")";
}

}  // namespace

ControlResult ProcessControl::check_permission(pid_t pid, uid_t caller_uid) const {
  if (pid <= 1) {
    return {false, "Bu sürece müdahale edilemez (PID " + std::to_string(pid) + ")."};
  }
  if (pid == getpid()) {
    return {false, "PowerTracker servisi kendini durduramaz."};
  }
  const auto info = read_proc_info(pid);
  const auto owner = process_owner(pid);
  if (!info || !owner) {
    return {false, "Süreç bulunamadı (PID " + std::to_string(pid) + "), kapanmış olabilir."};
  }
  // kernel threads (children of kthreadd, PID 2) belong to the kernel itself
  if (pid == 2 || info->ppid == 2) {
    return {false, label(pid, info->comm) + " bir çekirdek iş parçacığı; müdahale edilemez."};
  }
  for (const char* name : kProtectedNames) {
    if (info->comm == name) {
      return {false, label(pid, info->comm) +
                         " sistem için kritik; durdurulursa masaüstü donabilir."};
    }
  }
  if (caller_uid != 0 && *owner != caller_uid) {
    return {false, label(pid, info->comm) +
                       " başka bir kullanıcıya ait. Yalnızca kendi süreçlerinize "
                       "müdahale edebilirsiniz."};
  }
  return {true, info->comm};  // message carries the process name on success
}

ControlResult ProcessControl::freeze(pid_t pid, uid_t caller_uid) const {
  ControlResult check = check_permission(pid, caller_uid);
  if (!check.ok) {
    return check;
  }
  const std::string name = label(pid, check.message);
  if (kill(pid, SIGSTOP) != 0) {
    return {false, name + " durdurulamadı (errno " + std::to_string(errno) + ")."};
  }
  const long ms = wait_for_state(pid, true);
  if (ms < 0) {
    return {false, name + " için SIGSTOP gönderildi ama durduğu doğrulanamadı."};
  }
  return {true, name + " donduruldu (" + std::to_string(ms) +
                    " ms). Devam ettirmek için 'Devam Ettir' düğmesini kullanın."};
}

ControlResult ProcessControl::resume(pid_t pid, uid_t caller_uid) const {
  ControlResult check = check_permission(pid, caller_uid);
  if (!check.ok) {
    return check;
  }
  const std::string name = label(pid, check.message);
  if (kill(pid, SIGCONT) != 0) {
    return {false, name + " devam ettirilemedi (errno " + std::to_string(errno) + ")."};
  }
  const long ms = wait_for_state(pid, false);
  if (ms < 0) {
    return {false, name + " için SIGCONT gönderildi ama çalıştığı doğrulanamadı."};
  }
  return {true, name + " yeniden çalışıyor."};
}

int ProcessControl::renice_all_threads(pid_t pid, int nice_value) {
  int changed = 0;
  std::error_code ec;
  for (const auto& entry :
       fs::directory_iterator("/proc/" + std::to_string(pid) + "/task", ec)) {
    const int tid = std::atoi(entry.path().filename().c_str());
    if (tid > 0 && setpriority(PRIO_PROCESS, static_cast<id_t>(tid), nice_value) == 0) {
      ++changed;
    }
  }
  return changed;
}

ControlResult ProcessControl::set_priority(pid_t pid, int nice_value,
                                           uid_t caller_uid) const {
  ControlResult check = check_permission(pid, caller_uid);
  if (!check.ok) {
    return check;
  }
  const std::string name = label(pid, check.message);
  if (nice_value < -20) nice_value = -20;
  if (nice_value > 19) nice_value = 19;

  // getpriority can legally return -1, so errno must be cleared and checked
  errno = 0;
  const int current = getpriority(PRIO_PROCESS, static_cast<id_t>(pid));
  if (errno != 0) {
    return {false, name + " önceliği okunamadı."};
  }
  // without root, the kernel only lets a user LOWER priority (raise nice).
  // We apply the same rule, since the daemon itself runs as root.
  if (caller_uid != 0 && nice_value < 0 && nice_value < current) {
    return {false, "Önceliği artırmak (nice " + std::to_string(current) + " -> " +
                       std::to_string(nice_value) + ") yönetici yetkisi gerektirir."};
  }

  // On Linux, setpriority(PRIO_PROCESS, pid) changes only ONE thread.
  // Multi-threaded apps (browsers) have many threads in /proc/<pid>/task,
  // so we renice every thread to affect the whole process.
  const int changed = renice_all_threads(pid, nice_value);
  if (changed == 0) {
    return {false, name + " önceliği değiştirilemedi."};
  }
  return {true, name + " önceliği " + std::to_string(current) + " -> " +
                    std::to_string(nice_value) + " olarak ayarlandı (" +
                    std::to_string(changed) + " iş parçacığı)."};
}

}  // namespace powertracker
