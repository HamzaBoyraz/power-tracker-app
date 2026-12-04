#pragma once

#include <sys/types.h>

#include <string>

namespace powertracker {

// result of a process intervention request, sent back to the GUI
struct ControlResult {
  bool ok = false;
  std::string message;  // human readable (Turkish) explanation for the GUI
};

// Sends process control requests to the kernel with system calls:
//   freeze  -> kill(pid, SIGSTOP)  : the scheduler stops running the process
//   resume  -> kill(pid, SIGCONT)  : the process continues where it stopped
//   priority-> setpriority(...)    : same as the `renice` command
//
// The daemon runs as root, so it could control ANY process. To keep this
// safe, every request is checked against the uid of the user who sent it:
// a normal user may only touch his/her own processes and may only lower
// their priority, exactly like the kernel would allow without root.
class ProcessControl {
 public:
  ControlResult freeze(pid_t pid, uid_t caller_uid) const;
  ControlResult resume(pid_t pid, uid_t caller_uid) const;
  ControlResult set_priority(pid_t pid, int nice_value, uid_t caller_uid) const;

  // sets the nice value of every thread of a process (no permission checks;
  // used by the daemon itself, e.g. for battery restrictions).
  // Returns the number of threads changed.
  static int renice_all_threads(pid_t pid, int nice_value);

 private:
  // checks that the process exists, is not critical and belongs to the caller
  ControlResult check_permission(pid_t pid, uid_t caller_uid) const;
};

}  // namespace powertracker
