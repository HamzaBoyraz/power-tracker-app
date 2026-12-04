#pragma once

// D-Bus client: the GUI's only connection to power-tracker-daemon.
// Every method sends one D-Bus call (see common/dbus_names.hpp) and converts
// the reply into simple Qt structs. A failed call returns std::nullopt and
// lastError() tells why (e.g. the daemon is not running).

#include <QDBusConnection>
#include <QHash>
#include <QList>
#include <QString>
#include <QVariantList>

#include <optional>

struct ProcessRow {
  int pid = 0;
  int ppid = 0;
  QString name;
  double cpuPercent = 0.0;
  double watts = 0.0;
  double energyJoules = 0.0;
};

struct Snapshot {
  qint64 timestamp = 0;  // 0 = daemon has not measured anything yet
  QString source;        // "RAPL" or "Heuristic"
  double totalWatts = 0.0;
  double cpuPercent = 0.0;
  bool onBattery = false;
  int batteryPercent = -1;  // -1 = no battery
  QString batteryStatus;
  double batteryWatts = -1.0;
  double batteryHealth = -1.0;
  QList<ProcessRow> processes;
};

struct AppUsage {
  QString name;
  double energyJoules = 0.0;
  double activeSeconds = 0.0;
};

struct SessionInfo {
  bool exists = false;
  bool isOpen = false;
  qint64 startTime = 0;
  qint64 endTime = 0;
  int startPercent = -1;
  int endPercent = -1;
};

// one process from GetProcesses
struct ProcessInfo {
  int pid = 0;
  int ppid = 0;
  QString name;
  QString app;          // application (from the PID tree)
  uint uid = 0;
  QChar state;          // R running, S sleeping, T stopped, Z zombie...
  int nice = 0;
  int threads = 0;
  double cpuPercent = 0.0;
  double watts = 0.0;
  double energyJoules = 0.0;
  quint64 rssKib = 0;
};

struct HourBucket {
  qint64 hourStart = 0;
  double acJoules = 0.0;
  double batteryJoules = 0.0;
};

struct PowerPoint {
  qint64 time = 0;
  double cpuWatts = 0.0;
  double batteryWatts = -1.0;
};

struct BatteryDetails {
  double energyNowWh = -1;
  double energyFullWh = -1;
  double energyDesignWh = -1;
  double avgDischargeWatts = -1;
  double remainingHours = -1;
};

struct LevelPoint {
  qint64 time = 0;
  double percent = 0.0;
};

struct ControlReply {
  bool ok = false;
  QString message;
  qint64 elapsedMs = 0;  // round trip: GUI -> D-Bus -> daemon -> kernel -> back
};

class TrackerClient {
 public:
  explicit TrackerClient(bool useSessionBus);

  std::optional<Snapshot> snapshot();
  std::optional<QList<AppUsage>> appUsage(const QString& range);
  std::optional<SessionInfo> sessionInfo();
  std::optional<QList<ProcessInfo>> processes();
  std::optional<QList<HourBucket>> hourlyEnergy(const QString& app);  // "" = all apps
  std::optional<QList<PowerPoint>> powerHistory();
  std::optional<BatteryDetails> batteryDetails();
  std::optional<QList<LevelPoint>> batteryHistory();

  // battery restriction rules of the current user: app -> level
  // (0 Sınırsız, 1 Optimize, 2 Kısıtlı); cpuLimitSupported = cgroup v2 available
  struct Policies {
    bool cpuLimitSupported = false;
    QHash<QString, int> levels;
  };
  std::optional<Policies> appPolicies();

  struct MinuteRow {
    qint64 minute = 0;
    double cpuWatts = 0.0;
    double batteryWatts = -1.0;
    double batteryPercent = -1.0;
    int samples = 0;
  };
  std::optional<QList<MinuteRow>> systemMinutes();  // last 24 h, per minute
  ControlReply setAppPolicy(const QString& app, int level);

  ControlReply freeze(int pid);
  ControlReply resume(int pid);
  ControlReply setPriority(int pid, int niceValue);

  QString lastError() const { return lastError_; }
  bool usesSessionBus() const { return useSessionBus_; }

 private:
  // sends the call and waits (max 3 s) for the reply; nullopt on error
  std::optional<QVariantList> call(const QString& method, const QVariantList& args = {});
  ControlReply control(const QString& method, const QVariantList& args);

  QDBusConnection bus_;
  bool useSessionBus_;
  QString lastError_;
};
