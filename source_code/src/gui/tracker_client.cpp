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
