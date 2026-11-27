#include "proc_reader.hpp"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

namespace powertracker {

namespace {

bool is_numeric_string(const std::string& s) {
  return !s.empty() &&
         std::all_of(s.begin(), s.end(),
                     [](unsigned char ch) { return std::isdigit(ch) != 0; });
}

}  // namespace

std::optional<SystemCpuTicks> ProcReader::read_system_cpu_ticks() const {
  std::ifstream file("/proc/stat");
  if (!file.is_open()) {
    return std::nullopt;
  }

  std::string line;
  if (!std::getline(file, line)) {
    return std::nullopt;
  }

  std::istringstream iss(line);
  std::string label;
  iss >> label;
  if (label != "cpu") {
    return std::nullopt;
  }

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

  const std::size_t lparen = line.find('(');
  const std::size_t rparen = line.rfind(')');
  if (lparen == std::string::npos || rparen == std::string::npos ||
      rparen <= lparen) {
    return std::nullopt;
  }

  ProcessStat stat;
  stat.pid = pid;
  stat.comm = line.substr(lparen + 1, rparen - lparen - 1);

  std::istringstream iss(line.substr(rparen + 2));
  char state = '?';
  int ppid = 0;
  if (!(iss >> state >> ppid)) {
    return std::nullopt;
  }
  stat.ppid = ppid;

  // rparen sonrası alanlar: 1:state, 2:ppid, 3..11 (9 alan), 12:utime,
  // 13:stime, 14..19 (6 alan), 20:starttime
  std::string skip;
  for (int i = 0; i < 9; ++i) {
    if (!(iss >> skip)) return std::nullopt;
  }
  if (!(iss >> stat.utime >> stat.stime)) {
    return std::nullopt;
  }
  for (int i = 0; i < 6; ++i) {
    if (!(iss >> skip)) return std::nullopt;
  }
  if (!(iss >> stat.start_time)) {
    return std::nullopt;
  }

  return stat;
}

std::vector<ProcessStat> ProcReader::read_all_processes() const {
  std::vector<ProcessStat> result;
  std::error_code ec;
  for (const auto& entry : std::filesystem::directory_iterator("/proc", ec)) {
    if (!entry.is_directory(ec)) {
      continue;
    }
    const std::string name = entry.path().filename().string();
    if (!is_numeric_string(name)) {
      continue;
    }
    try {
      const int pid = std::stoi(name);
      if (auto stat = read_process_stat(pid)) {
        result.push_back(std::move(*stat));
      }
    } catch (...) {
      continue;
    }
  }
  return result;
}

}  // namespace powertracker
