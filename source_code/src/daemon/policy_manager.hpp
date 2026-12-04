#pragma once

#include <sys/types.h>

#include <cstdint>
#include <filesystem>
#include <map>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "storage.hpp"
#include "types.hpp"

namespace powertracker {

// Android-like battery restrictions per application.
//
//   0 Sınırsız (unrestricted): nothing is changed
//   1 Optimize: on battery, every process of the app runs with nice 10
//   2 Kısıtlı (restricted): on battery, nice 19 AND at most 25% of one CPU
//     core, using a cgroup v2 CPU limit (cpu.max)
//
// Rules are stored in SQLite (table app_policies) per application AND per
// user: a rule only affects processes owned by the user who set it, so a
// normal user can never slow down root's or another user's processes.
//
// enforce() runs after every sample. When the laptop is unplugged the rules
// are applied to matching processes (also ones started later); when it is
// plugged in again (or a rule is removed) every change is undone: the old
// nice value and the old cgroup are restored.
class PolicyManager {
 public:
  enum Level : int { kUnrestricted = 0, kOptimized = 1, kRestricted = 2 };

  static constexpr int kOptimizedNice = 10;
  static constexpr int kRestrictedNice = 19;
  static constexpr int kRestrictedCpuPercent = 25;  // of one CPU core

  explicit PolicyManager(Storage& storage,
                         std::filesystem::path cgroup_root = "/sys/fs/cgroup");

  // creates the table and loads the rules; false if the database failed
  bool init();

  // stores a rule (level 0 deletes it); returns a message for the GUI
  bool set_policy(const std::string& app, uid_t uid, int level, std::string& message);

  // rules of one user: (app, level)
  std::vector<std::pair<std::string, int>> policies_of(uid_t uid) const;

  // applies / undoes rules for the current snapshot
  void enforce(const SystemPowerSnapshot& snapshot);

  // undoes every change (daemon shutdown)
  void restore_all();

  bool cgroup_supported() const { return cgroup_ok_; }

 private:
  struct Applied {
    std::string name;          // process name, detects PID reuse
    int level = 0;
    int original_nice = 0;
    std::string original_cgroup;  // e.g. "/user.slice/user-1000.slice/..."
  };

  int level_for(const std::string& app, uid_t uid) const;
  void apply(int pid, const ProcessPowerInfo& p, Applied& state, int level);
  void undo(int pid, const Applied& state);

  // cgroup v2 helpers
  bool setup_cgroup_root();
  std::filesystem::path app_cgroup(const std::string& app, uid_t uid);
  static std::string current_cgroup(int pid);
  bool move_to_cgroup(int pid, const std::filesystem::path& dir);

  Storage& storage_;
  std::filesystem::path cgroup_root_;
  std::filesystem::path our_root_;  // <cgroup_root>/powertracker
  bool cgroup_ok_ = false;

  std::map<std::pair<std::string, uid_t>, int> policies_;
  std::unordered_map<int, Applied> applied_;  // pid -> what we changed
};

}  // namespace powertracker
