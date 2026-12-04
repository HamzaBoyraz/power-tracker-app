#include "tracker_client.hpp"

#include <QDBusArgument>
#include <QDBusMessage>
#include <QElapsedTimer>

#include "dbus_names.hpp"

namespace {
constexpr int kCallTimeoutMs = 3000;
}  // namespace

TrackerClient::TrackerClient(bool useSessionBus)
    : bus_(useSessionBus ? QDBusConnection::sessionBus() : QDBusConnection::systemBus()),
      useSessionBus_(useSessionBus) {}

std::optional<QVariantList> TrackerClient::call(const QString& method,
                                                const QVariantList& args) {
  if (!bus_.isConnected()) {
    lastError_ = QStringLiteral("D-Bus veri yoluna bağlanılamadı.");
    return std::nullopt;
  }
  QDBusMessage msg = QDBusMessage::createMethodCall(
      QString::fromLatin1(powertracker::dbus::kServiceName),
      QString::fromLatin1(powertracker::dbus::kObjectPath),
      QString::fromLatin1(powertracker::dbus::kInterface), method);
  msg.setArguments(args);

  const QDBusMessage reply = bus_.call(msg, QDBus::Block, kCallTimeoutMs);
  if (reply.type() != QDBusMessage::ReplyMessage) {
    // ServiceUnknown means nobody owns "org.pardus.PowerTracker" -> daemon is down
    if (reply.errorName() == QLatin1String("org.freedesktop.DBus.Error.ServiceUnknown") ||
        reply.errorName() == QLatin1String("org.freedesktop.DBus.Error.NameHasNoOwner")) {
      lastError_ = QStringLiteral("PowerTracker servisi çalışmıyor.");
    } else {
      lastError_ = reply.errorMessage().isEmpty() ? reply.errorName() : reply.errorMessage();
    }
    return std::nullopt;
  }
  lastError_.clear();
  return reply.arguments();
}

std::optional<Snapshot> TrackerClient::snapshot() {
  const auto args = call(QStringLiteral("GetSnapshot"));
  if (!args || args->size() < 10) {
    if (args) lastError_ = QStringLiteral("Beklenmeyen yanıt (GetSnapshot).");
    return std::nullopt;
  }
  Snapshot s;
  s.timestamp = args->at(0).toLongLong();
  s.source = args->at(1).toString();
  s.totalWatts = args->at(2).toDouble();
  s.cpuPercent = args->at(3).toDouble();
  s.onBattery = args->at(4).toBool();
  s.batteryPercent = args->at(5).toInt();
  s.batteryStatus = args->at(6).toString();
  s.batteryWatts = args->at(7).toDouble();
  s.batteryHealth = args->at(8).toDouble();

  // a(iisddd): array of structs arrives as a QDBusArgument we read step by step
  const QDBusArgument list = args->at(9).value<QDBusArgument>();
  list.beginArray();
  while (!list.atEnd()) {
    ProcessRow row;
    list.beginStructure();
    list >> row.pid >> row.ppid >> row.name >> row.cpuPercent >> row.watts >> row.energyJoules;
    list.endStructure();
    s.processes.append(row);
  }
  list.endArray();
  return s;
}

std::optional<QList<AppUsage>> TrackerClient::appUsage(const QString& range) {
  const auto args = call(QStringLiteral("GetAppUsage"), {range});
  if (!args || args->isEmpty()) {
    if (args) lastError_ = QStringLiteral("Beklenmeyen yanıt (GetAppUsage).");
    return std::nullopt;
  }
  QList<AppUsage> result;
  const QDBusArgument list = args->at(0).value<QDBusArgument>();
  list.beginArray();
  while (!list.atEnd()) {
    AppUsage app;
    list.beginStructure();
    list >> app.name >> app.energyJoules >> app.activeSeconds;
    list.endStructure();
    result.append(app);
  }
  list.endArray();
  return result;
}

std::optional<SessionInfo> TrackerClient::sessionInfo() {
  const auto args = call(QStringLiteral("GetSessionInfo"));
  if (!args || args->size() < 6) {
    if (args) lastError_ = QStringLiteral("Beklenmeyen yanıt (GetSessionInfo).");
    return std::nullopt;
  }
  SessionInfo info;
  info.exists = args->at(0).toBool();
  info.isOpen = args->at(1).toBool();
  info.startTime = args->at(2).toLongLong();
  info.endTime = args->at(3).toLongLong();
  info.startPercent = args->at(4).toInt();
  info.endPercent = args->at(5).toInt();
  return info;
}

std::optional<QList<ProcessInfo>> TrackerClient::processes() {
  const auto args = call(QStringLiteral("GetProcesses"));
  if (!args || args->isEmpty()) return std::nullopt;
  QList<ProcessInfo> result;
  const QDBusArgument list = args->at(0).value<QDBusArgument>();
  list.beginArray();
  while (!list.atEnd()) {
    ProcessInfo p;
    QString state;
    list.beginStructure();
    list >> p.pid >> p.ppid >> p.name >> p.app >> p.uid >> state >> p.nice >> p.threads >>
        p.cpuPercent >> p.watts >> p.energyJoules >> p.rssKib;
    list.endStructure();
    p.state = state.isEmpty() ? QChar('?') : state.at(0);
    result.append(p);
  }
  list.endArray();
  return result;
}

std::optional<QList<HourBucket>> TrackerClient::hourlyEnergy(const QString& app) {
  const auto args = call(QStringLiteral("GetHourlyEnergy"), {app});
  if (!args || args->isEmpty()) return std::nullopt;
  QList<HourBucket> result;
  const QDBusArgument list = args->at(0).value<QDBusArgument>();
  list.beginArray();
  while (!list.atEnd()) {
    HourBucket b;
    list.beginStructure();
    list >> b.hourStart >> b.acJoules >> b.batteryJoules;
    list.endStructure();
    result.append(b);
  }
  list.endArray();
  return result;
}

std::optional<QList<PowerPoint>> TrackerClient::powerHistory() {
  const auto args = call(QStringLiteral("GetPowerHistory"));
  if (!args || args->isEmpty()) return std::nullopt;
  QList<PowerPoint> result;
  const QDBusArgument list = args->at(0).value<QDBusArgument>();
  list.beginArray();
  while (!list.atEnd()) {
    PowerPoint p;
    list.beginStructure();
    list >> p.time >> p.cpuWatts >> p.batteryWatts;
    list.endStructure();
    result.append(p);
  }
  list.endArray();
  return result;
}

std::optional<BatteryDetails> TrackerClient::batteryDetails() {
  const auto args = call(QStringLiteral("GetBatteryDetails"));
  if (!args || args->size() < 5) return std::nullopt;
  BatteryDetails d;
  d.energyNowWh = args->at(0).toDouble();
  d.energyFullWh = args->at(1).toDouble();
  d.energyDesignWh = args->at(2).toDouble();
  d.avgDischargeWatts = args->at(3).toDouble();
  d.remainingHours = args->at(4).toDouble();
  return d;
}

std::optional<QList<LevelPoint>> TrackerClient::batteryHistory() {
  const auto args = call(QStringLiteral("GetBatteryHistory"));
  if (!args || args->isEmpty()) return std::nullopt;
  QList<LevelPoint> result;
  const QDBusArgument list = args->at(0).value<QDBusArgument>();
  list.beginArray();
  while (!list.atEnd()) {
    LevelPoint p;
    list.beginStructure();
    list >> p.time >> p.percent;
    list.endStructure();
    result.append(p);
  }
  list.endArray();
  return result;
}

std::optional<TrackerClient::Policies> TrackerClient::appPolicies() {
  const auto args = call(QStringLiteral("GetAppPolicies"));
  if (!args || args->size() < 2) return std::nullopt;
  Policies p;
  p.cpuLimitSupported = args->at(0).toBool();
  const QDBusArgument list = args->at(1).value<QDBusArgument>();
  list.beginArray();
  while (!list.atEnd()) {
    QString app;
    int level = 0;
    list.beginStructure();
    list >> app >> level;
    list.endStructure();
    p.levels.insert(app, level);
  }
  list.endArray();
  return p;
}

std::optional<QList<TrackerClient::MinuteRow>> TrackerClient::systemMinutes() {
  const auto args = call(QStringLiteral("GetSystemMinutes"));
  if (!args || args->isEmpty()) return std::nullopt;
  QList<MinuteRow> result;
  const QDBusArgument list = args->at(0).value<QDBusArgument>();
  list.beginArray();
  while (!list.atEnd()) {
    MinuteRow r;
    list.beginStructure();
    list >> r.minute >> r.cpuWatts >> r.batteryWatts >> r.batteryPercent >> r.samples;
    list.endStructure();
    result.append(r);
  }
  list.endArray();
  return result;
}

ControlReply TrackerClient::setAppPolicy(const QString& app, int level) {
  return control(QStringLiteral("SetAppPolicy"), {app, level});
}

ControlReply TrackerClient::control(const QString& method, const QVariantList& args) {
  // measures the full round trip for the "<= 1000 ms" success criterion
  QElapsedTimer timer;
  timer.start();
  const auto reply = call(method, args);
  ControlReply result;
  result.elapsedMs = timer.elapsed();
  if (!reply || reply->size() < 2) {
    result.ok = false;
    result.message = lastError_.isEmpty() ? QStringLiteral("Yanıt alınamadı.") : lastError_;
    return result;
  }
  result.ok = reply->at(0).toBool();
  result.message = reply->at(1).toString();
  return result;
}

ControlReply TrackerClient::freeze(int pid) {
  return control(QStringLiteral("FreezeProcess"), {pid});
}

ControlReply TrackerClient::resume(int pid) {
  return control(QStringLiteral("ResumeProcess"), {pid});
}

ControlReply TrackerClient::setPriority(int pid, int niceValue) {
  return control(QStringLiteral("SetProcessPriority"), {pid, niceValue});
}
