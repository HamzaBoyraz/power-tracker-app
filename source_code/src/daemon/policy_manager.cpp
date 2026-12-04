#include "policy_manager.hpp"

#include <sqlite3.h>

#include <algorithm>
#include <cctype>
#include <iterator>
#include <fstream>
#include <iostream>
#include <sstream>
#include <unordered_set>

#include "process_control.hpp"

namespace powertracker {

namespace fs = std::filesystem;

namespace {

bool write_file(const fs::path& path, const std::string& text) {
  std::ofstream out(path);
  if (!out) return false;
  out << text;
  out.flush();
  return static_cast<bool>(out);
}

std::string read_file(const fs::path& path) {
  std::ifstream in(path);
  std::stringstream ss;
  ss << in.rdbuf();
  return ss.str();
}

// cgroup directory names: letters, digits, '-' and '_' only
std::string sanitize(const std::string& name) {
  std::string out;
  for (const unsigned char c : name) {
    out += (std::isalnum(c) || c == '-' || c == '_') ? static_cast<char>(c) : '_';
  }
  return out.empty() ? std::string("app") : out;
}

}  // namespace

PolicyManager::PolicyManager(Storage& storage, fs::path cgroup_root)
    : storage_(storage), cgroup_root_(std::move(cgroup_root)), our_root_(cgroup_root_ / "powertracker") {}

bool PolicyManager::init() {
  sqlite3* db = storage_.handle();
  if (db == nullptr) return false;
  const char* create = R"SQL(
    CREATE TABLE IF NOT EXISTS app_policies (
      app_name TEXT NOT NULL,
      uid INTEGER NOT NULL,
      level INTEGER NOT NULL,
      PRIMARY KEY (app_name, uid)
    );
  )SQL";
  if (sqlite3_exec(db, create, nullptr, nullptr, nullptr) != SQLITE_OK) return false;

  sqlite3_stmt* stmt = nullptr;
  if (sqlite3_prepare_v2(db, "SELECT app_name, uid, level FROM app_policies;", -1, &stmt, nullptr) == SQLITE_OK) {
    while (sqlite3_step(stmt) == SQLITE_ROW) {
      const auto* name = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 0));
      policies_[{name ? name : "", static_cast<uid_t>(sqlite3_column_int64(stmt, 1))}] =
          sqlite3_column_int(stmt, 2);
    }
    sqlite3_finalize(stmt);
  }

  cgroup_ok_ = setup_cgroup_root();
  std::cout << "[kisitlama] " << policies_.size() << " kural yuklendi; CPU siniri (cgroup v2): "
            << (cgroup_ok_ ? "var" : "yok, yalnizca nice kullanilacak") << "\n";
  return true;
}

bool PolicyManager::set_policy(const std::string& app, uid_t uid, int level, std::string& message) {
  if (app.empty() || level < kUnrestricted || level > kRestricted) {
    message = "Geçersiz kural.";
    return false;
  }
  sqlite3* db = storage_.handle();
  if (db == nullptr) {
    message = "Veritabanı açık değil.";
    return false;
  }
  const char* sql = level == kUnrestricted
                        ? "DELETE FROM app_policies WHERE app_name = ? AND uid = ?;"
                        : "INSERT INTO app_policies (app_name, uid, level) VALUES (?, ?, ?) "
                          "ON CONFLICT(app_name, uid) DO UPDATE SET level = excluded.level;";
  sqlite3_stmt* stmt = nullptr;
  if (sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr) != SQLITE_OK) {
    message = "Kural kaydedilemedi.";
    return false;
  }
  sqlite3_bind_text(stmt, 1, app.c_str(), -1, SQLITE_TRANSIENT);
  sqlite3_bind_int64(stmt, 2, uid);
  if (level != kUnrestricted) sqlite3_bind_int(stmt, 3, level);
  const bool ok = sqlite3_step(stmt) == SQLITE_DONE;
  sqlite3_finalize(stmt);
  if (!ok) {
    message = "Kural kaydedilemedi.";
    return false;
  }

  if (level == kUnrestricted) policies_.erase({app, uid});
  else policies_[{app, uid}] = level;

  static const char* const names[] = {"Sınırsız", "Optimize", "Kısıtlı"};
  message = app + " için pil kuralı: " + names[level] + ".";
  if (level == kRestricted && !cgroup_ok_) {
    message += " (CPU sınırı bu sistemde kullanılamıyor; yalnızca öncelik düşürülecek.)";
  }
  if (level != kUnrestricted) message += " Cihaz pille çalışırken uygulanır.";
  return true;
}

std::vector<std::pair<std::string, int>> PolicyManager::policies_of(uid_t uid) const {
  std::vector<std::pair<std::string, int>> out;
  for (const auto& [key, level] : policies_) {
    if (key.second == uid) out.emplace_back(key.first, level);
  }
  return out;
}

int PolicyManager::level_for(const std::string& app, uid_t uid) const {
  const auto it = policies_.find({app, uid});
  return it == policies_.end() ? kUnrestricted : it->second;
}

void PolicyManager::enforce(const SystemPowerSnapshot& snapshot) {
  const bool on_battery = snapshot.battery && snapshot.battery->is_on_battery;
  std::unordered_set<int> seen;
  seen.reserve(snapshot.processes.size());

  for (const auto& p : snapshot.processes) {
    seen.insert(p.pid);
    const int wanted = on_battery ? level_for(p.app_name, p.uid) : kUnrestricted;
    auto it = applied_.find(p.pid);
    if (it != applied_.end() && it->second.name != p.name) {
      applied_.erase(it);  // the PID belongs to a new process now
      it = applied_.end();
    }
    const int current = it == applied_.end() ? kUnrestricted : it->second.level;
    if (wanted == current) continue;

    if (wanted == kUnrestricted) {
      undo(p.pid, it->second);
      applied_.erase(it);
      continue;
    }
    if (it == applied_.end()) {
      Applied fresh;
      fresh.name = p.name;
      fresh.original_nice = p.nice;
      fresh.original_cgroup = current_cgroup(p.pid);
      it = applied_.emplace(p.pid, std::move(fresh)).first;
    }
    apply(p.pid, p, it->second, wanted);
  }

  // forget processes that exited
  for (auto it = applied_.begin(); it != applied_.end();) {
    it = seen.count(it->first) ? std::next(it) : applied_.erase(it);
  }
}

void PolicyManager::apply(int pid, const ProcessPowerInfo& p, Applied& state, int level) {
  // never raise priority: if the user already set a higher nice, keep it
  const int target = level == kRestricted ? kRestrictedNice : kOptimizedNice;
  ProcessControl::renice_all_threads(pid, std::max(target, state.original_nice));

  if (level == kRestricted && cgroup_ok_) {
    move_to_cgroup(pid, app_cgroup(p.app_name, p.uid));
  } else if (state.level == kRestricted && !state.original_cgroup.empty()) {
    move_to_cgroup(pid, cgroup_root_ / state.original_cgroup.substr(1));  // Kısıtlı -> Optimize
  }
  if (state.level == kUnrestricted) {
    std::cout << "[kisitlama] " << p.app_name << " / " << p.name << " (PID " << pid << ") -> "
              << (level == kRestricted ? "Kisitli" : "Optimize") << "\n";
  }
  state.level = level;
}

void PolicyManager::undo(int pid, const Applied& state) {
  ProcessControl::renice_all_threads(pid, state.original_nice);
  if (state.level == kRestricted && cgroup_ok_ && !state.original_cgroup.empty()) {
    move_to_cgroup(pid, cgroup_root_ / state.original_cgroup.substr(1));
  }
}

void PolicyManager::restore_all() {
  for (const auto& [pid, state] : applied_) undo(pid, state);
  applied_.clear();
  // remove our (now empty) cgroup directories; rmdir only works on empty groups
  std::error_code ec;
  if (cgroup_ok_ && fs::exists(our_root_, ec)) {
    for (const auto& entry : fs::directory_iterator(our_root_, ec)) {
      if (entry.is_directory(ec)) fs::remove(entry.path(), ec);
    }
  }
}

// ---- cgroup v2 ----
//
// cgroup v2 is one directory tree under /sys/fs/cgroup. Each directory is a
// group of processes; writing a PID to <dir>/cgroup.procs moves the process
// (all its threads) into that group, and <dir>/cpu.max = "QUOTA PERIOD"
// limits the group to QUOTA microseconds of CPU time per PERIOD.
//
//   /sys/fs/cgroup/powertracker/              (controllers enabled for children)
//   /sys/fs/cgroup/powertracker/firefox-1000/ (one limited group per app+user)

bool PolicyManager::setup_cgroup_root() {
  std::error_code ec;
  const std::string controllers = read_file(cgroup_root_ / "cgroup.controllers");
  if (controllers.find("cpu") == std::string::npos) return false;  // no cgroup v2 cpu controller
  if (!fs::exists(our_root_, ec) && !fs::create_directory(our_root_, ec)) return false;
  // children of our group may use the cpu controller
  write_file(our_root_ / "cgroup.subtree_control", "+cpu");
  return read_file(our_root_ / "cgroup.subtree_control").find("cpu") != std::string::npos;
}

fs::path PolicyManager::app_cgroup(const std::string& app, uid_t uid) {
  const fs::path dir = our_root_ / (sanitize(app) + "-" + std::to_string(uid));
  std::error_code ec;
  if (!fs::exists(dir, ec)) {
    fs::create_directory(dir, ec);
    // 25% of one core: 25 ms of CPU time in every 100 ms
    write_file(dir / "cpu.max", std::to_string(kRestrictedCpuPercent * 1000) + " 100000");
  }
  return dir;
}

std::string PolicyManager::current_cgroup(int pid) {
  // cgroup v2 line in /proc/<pid>/cgroup looks like "0::/user.slice/..."
  std::ifstream in("/proc/" + std::to_string(pid) + "/cgroup");
  std::string line;
  while (std::getline(in, line)) {
    if (line.rfind("0::", 0) == 0) return line.substr(3);
  }
  return "";
}

bool PolicyManager::move_to_cgroup(int pid, const fs::path& dir) {
  const bool ok = write_file(dir / "cgroup.procs", std::to_string(pid));
  if (!ok) {
    std::cerr << "[kisitlama] PID " << pid << " su gruba tasinamadi: " << dir << "\n";
  }
  return ok;
}

}  // namespace powertracker
