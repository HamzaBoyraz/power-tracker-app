#include "proc_reader.hpp"

#include <sys/stat.h>

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

namespace powertracker {

// functions only  used in this file
namespace {

// returns true if the string contains only digits (used to find PID folders in /proc)
bool is_numeric_string(const std::string& s) {
  // '[](...) { ... }' is a lambda (like -> in Java)
  return !s.empty() && std::all_of(s.begin(), s.end(), [](unsigned char ch) { return std::isdigit(ch) != 0; });
}

}  // namespace

// reads the first line of /proc/stat to get total and idle CPU time
std::optional<SystemCpuTicks> ProcReader::read_system_cpu_ticks() const {

  std::ifstream file("/proc/stat");
  if (!file.is_open()) {
    return std::nullopt;
  }

  std::string line;
  if (!std::getline(file, line)) {
    return std::nullopt;
  }

  // std::istringstream reads words/numbers from a string (similar to Scanner in Java)
  std::istringstream iss(line);
  std::string label;
  iss >> label;
  if (label != "cpu") {
    return std::nullopt;
  }

  // The first line of /proc/stat reports cumulative CPU time
  //   cpu  <user> <nice> <system> <idle> [<iowait> <irq> <softirq> <steal>]
  //
  //   user    : normal user-space processes
  //   nice    : low-priority (niced) user-space processes
  //   system  : kernel-space execution
  //   idle    : CPU completely idle
  //   iowait  : idle while waiting for I/O to complete
  //   irq     : servicing hardware interrupts
  //   softirq : servicing software interrupts
  //   steal   : time stolen by the hypervisor in virtualized environments
  //
  // The first 4 fields are mandatory across all Linux kernels
  // so failure to read them is treated as an error.
  // The remaining 4 fields were added in later kernel versions
  // so missing columns simply stay 0.

  uint64_t user = 0, nice = 0, system = 0, idle = 0;
  uint64_t iowait = 0, irq = 0, softirq = 0, steal = 0;
  if (!(iss >> user >> nice >> system >> idle)) {
    return std::nullopt;
  }
  iss >> iowait >> irq >> softirq >> steal;

  SystemCpuTicks ticks;
  ticks.idle = idle + iowait;
  ticks.total = user + nice + system + idle + iowait + irq + softirq + steal;
  return ticks;
}

// reads name, parent PID, CPU time, and start time for one process from /proc/[pid]/stat
// The file contains a single space-separated line with 50+ fields:
// <pid> (<comm>) <state> <ppid> ... <utime> <stime> ... <starttime> ...
std::optional<ProcessStat> ProcReader::read_process_stat(int pid) const {

  const std::string stat_path = "/proc/" + std::to_string(pid) + "/stat";
  std::ifstream file(stat_path);
  if (!file.is_open()) {
    return std::nullopt;
  }

  std::string line;
  if (!std::getline(file, line)) {
    return std::nullopt;
  }

  // Because <comm> may contain spaces or parentheses (e.g. "(Web Content)"),
  // we cannot split the whole line by spaces. Instead, locate the first '('
  // and the last ')' to safely extract the process name.
  const std::size_t lparen = line.find('(');
  const std::size_t rparen = line.rfind(')');
  if (lparen == std::string::npos || rparen == std::string::npos || rparen <= lparen) {
    return std::nullopt;
  }

  ProcessStat stat;
  stat.pid = pid;
  stat.comm = line.substr(lparen + 1, rparen - lparen - 1);

  // Skip the closing ')' and the single space after it; everything from here
  // onward is strictly space-separated without parentheses.
  std::istringstream iss(line.substr(rparen + 2));
  char state = '?';
  int ppid = 0;
  if (!(iss >> state >> ppid)) {
    return std::nullopt;
  }
  stat.ppid = ppid;

  // skip unused columns to reach utime, stime, and start_time
  std::string skip;
  for (int i = 0; i < 9; ++i) {
    if (!(iss >> skip)) return std::nullopt;
  }
  if (!(iss >> stat.utime >> stat.stime)) {
    return std::nullopt;
  }
  // fields 16-21: cutime, cstime, priority, nice, num_threads, itrealvalue
  int64_t cutime = 0, cstime = 0, priority = 0;
  std::string itrealvalue;
  if (!(iss >> cutime >> cstime >> priority >> stat.nice >> stat.num_threads >> itrealvalue)) {
    return std::nullopt;
  }
  if (!(iss >> stat.start_time)) {
    return std::nullopt;
  }
  // fields 23-24: vsize (bytes), rss (pages)
  uint64_t vsize = 0;
  iss >> vsize >> stat.rss_pages;
  stat.state = state;

  // the owner of /proc/<pid> is the user who runs the process
  struct stat st {};
  if (::stat(("/proc/" + std::to_string(pid)).c_str(), &st) == 0) {
    stat.uid = st.st_uid;
  }

  return stat;
}

// loops over /proc and reads info for every running process
//
// In Linux procfs, each active process has a numeric subdirectory /proc/<pid>.
// Non-directory entries and non-numeric folders (e.g. /proc/sys, /proc/net) are ignored.
std::vector<ProcessStat> ProcReader::read_all_processes() const {

  std::vector<ProcessStat> result;
  std::error_code ec;
  // Passing std::error_code avoids throwing exceptions on unreadable entries.
  for (const auto& entry : std::filesystem::directory_iterator("/proc", ec)) {
    if (!entry.is_directory(ec)) {
      continue;
    }
    // Only numeric directory names correspond to process IDs (PIDs).
    const std::string name = entry.path().filename().string();
    if (!is_numeric_string(name)) {
      continue;
    }
    try {
      const int pid = std::stoi(name);
      if (auto stat = read_process_stat(pid)) {
        // Move the ProcessStat into the vector
        result.push_back(std::move(*stat));
      }
    } catch (...) {
      // skip if the process closed while we were reading it
      continue;
    }
  }

  return result;
}

}  // namespace powertracker