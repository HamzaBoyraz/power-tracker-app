#include "notifier.hpp"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSettings>
#include <QStandardPaths>
#include <QSystemTrayIcon>

#include <algorithm>

#include "app_icon.hpp"
#include "dbus_names.hpp"
#include "widgets.hpp"

namespace {
constexpr qint64 kWindowSeconds = 5 * 60;     // averaging window
constexpr qint64 kRepeatSeconds = 15 * 60;    // don't repeat sooner for the same app
constexpr int kLowBatteryPercent = 20;
}  // namespace

NotifySettings NotifySettings::load() {
  QSettings s(QStringLiteral("Pardus"), QStringLiteral("PowerTracker"));
  NotifySettings n;
  n.enabled = s.value(QStringLiteral("notify/enabled"), true).toBool();
  n.highUsage = s.value(QStringLiteral("notify/highUsage"), true).toBool();
  n.thresholdWatts = s.value(QStringLiteral("notify/thresholdWatts"), 15).toInt();
  n.lowBattery = s.value(QStringLiteral("notify/lowBattery"), true).toBool();
  return n;
}

void NotifySettings::save() const {
  QSettings s(QStringLiteral("Pardus"), QStringLiteral("PowerTracker"));
  s.setValue(QStringLiteral("notify/enabled"), enabled);
  s.setValue(QStringLiteral("notify/highUsage"), highUsage);
  s.setValue(QStringLiteral("notify/thresholdWatts"), thresholdWatts);
  s.setValue(QStringLiteral("notify/lowBattery"), lowBattery);
}

Notifier::Notifier(TrackerClient& client, QSystemTrayIcon* tray) : client_(client), tray_(tray) {}

void Notifier::show(const QString& title, const QString& text, const QString& app) {
  if (tray_ == nullptr) return;
  lastApp_ = app;
  tray_->showMessage(title, text, makeAppIcon(), 10000);
}

void Notifier::update(const Snapshot& snap, const QList<ProcessInfo>& processes) {
  const NotifySettings settings = NotifySettings::load();
  if (!settings.enabled) {
    history_.clear();  // start fresh when notifications are turned on again
    return;
  }
  const qint64 now = QDateTime::currentSecsSinceEpoch();
  if (settings.highUsage) {
    checkHighUsage(now, processes, snap.totalWatts);
  }
  if (settings.lowBattery) {
    checkLowBattery(snap);
  }
}

void Notifier::checkHighUsage(qint64 now, const QList<ProcessInfo>& processes, double totalWatts) {
  const int threshold = NotifySettings::load().thresholdWatts;

  // current power per application
  QHash<QString, double> perApp;
  for (const auto& p : processes) perApp[p.app] += p.watts;

  // add a sample for every app seen now (0 W for apps that went idle)
  for (auto it = perApp.cbegin(); it != perApp.cend(); ++it) {
    history_[it.key()].push_back({now, it.value()});
  }
  for (auto it = history_.begin(); it != history_.end();) {
    auto& samples = it.value();
    while (!samples.empty() && samples.front().time < now - kWindowSeconds) samples.pop_front();
    if (samples.empty()) {
      it = history_.erase(it);  // app closed more than 5 minutes ago
      continue;
    }
    if (!perApp.contains(it.key())) {  // closed now: keep history, but don't warn
      ++it;
      continue;
    }

    // average only when (almost) the whole 5 minutes are covered
    const qint64 covered = samples.back().time - samples.front().time;
    double sum = 0.0;
    for (const auto& s : samples) sum += s.watts;
    const double avg = sum / static_cast<double>(samples.size());
    const qint64 last = lastWarned_.value(it.key(), 0);
    if (covered >= kWindowSeconds - 20 && avg > threshold && now - last > kRepeatSeconds) {
      lastWarned_.insert(it.key(), now);
      const double share = totalWatts > 0 ? 100.0 * samples.back().watts / totalWatts : 0.0;
      show(QStringLiteral("Yüksek güç tüketimi"),
           QStringLiteral("%1 son 5 dakikadır ortalama %2 harcıyor (şu an toplamın %3'i). "
                          "Dondurmak veya kısıtlamak için tıklayın.")
               .arg(it.key(), formatWatts(avg), formatPercent(share)),
           it.key());
    }
    ++it;
  }
}

void Notifier::checkLowBattery(const Snapshot& snap) {
  if (snap.batteryPercent < 0) return;
  if (!snap.onBattery) {
    lowWarned_ = false;  // plugged in: warn again next time
    lastPercent_ = snap.batteryPercent;
    return;
  }
  lastPercent_ = snap.batteryPercent;
  // once per battery session, when the level is below 20%
  if (snap.batteryPercent >= kLowBatteryPercent || lowWarned_) return;
  lowWarned_ = true;

  QStringList top;
  QString first;
  if (const auto usage = client_.appUsage(QString::fromLatin1(powertracker::dbus::kRangeSession))) {
    for (int i = 0; i < std::min<int>(3, usage->size()); ++i) {
      top << usage->at(i).name;
      if (i == 0) first = usage->at(i).name;
    }
  }
  show(QStringLiteral("Pil azaldı: %1").arg(formatPercent(snap.batteryPercent)),
       top.isEmpty() ? QStringLiteral("Cihazı prize takmanız önerilir.")
                     : QStringLiteral("Prizden çıkarıldığından beri en çok tüketenler: %1. "
                                      "Kısıtlamak için tıklayın.")
                           .arg(top.join(QStringLiteral(", "))),
       first);
}

// ---------------------------------------------------------------- autostart

namespace autostart {

namespace {
QString desktopFilePath() {
  // ~/.config/autostart/power-tracker.desktop (XDG autostart, used by XFCE and GNOME)
  return QStandardPaths::writableLocation(QStandardPaths::ConfigLocation) +
         QStringLiteral("/autostart/power-tracker.desktop");
}
}  // namespace

bool isEnabled() { return QFile::exists(desktopFilePath()); }

bool setEnabled(bool on) {
  const QString path = desktopFilePath();
  if (!on) return !QFile::exists(path) || QFile::remove(path);
  QDir().mkpath(QFileInfo(path).absolutePath());
  QFile file(path);
  if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) return false;
  file.write(QByteArrayLiteral(
      "[Desktop Entry]\n"
      "Type=Application\n"
      "Name=Pardus PowerTracker\n"
      "Comment=Starts the power monitor in the system tray\n"
      "Comment[tr]=Güç izleyicisini sistem tepsisinde başlatır\n"
      "Exec=power-tracker-gui --hidden\n"
      "Icon=power-tracker\n"
      "Terminal=false\n"
      "X-GNOME-Autostart-enabled=true\n"));
  return true;
}

}  // namespace autostart
