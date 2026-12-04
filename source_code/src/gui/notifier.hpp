#pragma once

// Desktop notifications shown through the system tray icon:
//
//  1. High consumption: an application uses more than the threshold (W) on
//     average over the last 5 minutes. Repeated at most every 15 minutes per app.
//  2. Low battery: the battery drops below 20% while unplugged; the message
//     names the 3 applications that used the most energy since unplugging.
//
// Clicking a notification opens the application in the "Uygulamalar" tab.

#include <QDateTime>
#include <QHash>
#include <QList>
#include <QString>

#include <deque>
#include <functional>

#include "tracker_client.hpp"

class QSystemTrayIcon;

struct NotifySettings {
  bool enabled = true;  // master switch: false = no notifications at all
  bool highUsage = true;
  int thresholdWatts = 15;
  bool lowBattery = true;

  static NotifySettings load();
  void save() const;
};

class Notifier {
 public:
  Notifier(TrackerClient& client, QSystemTrayIcon* tray);

  // called every 2 s with the newest data
  void update(const Snapshot& snap, const QList<ProcessInfo>& processes);

  // the app named in the last notification (to open it when clicked)
  QString lastApp() const { return lastApp_; }

 private:
  struct Sample {
    qint64 time;
    double watts;
  };
  void checkHighUsage(qint64 now, const QList<ProcessInfo>& processes, double totalWatts);
  void checkLowBattery(const Snapshot& snap);
  void show(const QString& title, const QString& text, const QString& app);

  TrackerClient& client_;
  QSystemTrayIcon* tray_;
  QHash<QString, std::deque<Sample>> history_;  // app -> last 5 minutes of power
  QHash<QString, qint64> lastWarned_;           // app -> time of the last warning
  bool lowWarned_ = false;                      // reset when the laptop is plugged in
  int lastPercent_ = -1;
  QString lastApp_;
};

// "Oturum açılınca tepside başlat": a .desktop file in ~/.config/autostart
namespace autostart {
bool isEnabled();
bool setEnabled(bool on);
}  // namespace autostart
