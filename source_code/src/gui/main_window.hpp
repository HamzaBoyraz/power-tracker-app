#pragma once

#include <QMainWindow>
#include <QMap>
#include <QString>
#include <QTimer>

#include "tracker_client.hpp"

class QLabel;
class QProgressBar;
class QPushButton;
class QSystemTrayIcon;
class QTabWidget;
class QTableWidget;
class UsageTab;

// Main window: live view, three usage tabs, battery health and a tray icon.
// The window polls the daemon over D-Bus every 2 seconds (live data) and
// every 30 seconds (usage history).
class MainWindow : public QMainWindow {
 public:
  explicit MainWindow(bool useSessionBus, QWidget* parent = nullptr);

 protected:
  // closing the window only hides it; the app keeps running in the tray
  void closeEvent(QCloseEvent* event) override;

 private:
  QWidget* buildHeader();
  QWidget* buildLiveTab();
  QWidget* buildBatteryTab();
  void setupTray();

  void refreshLive();
  void refreshUsage();
  void setConnected(bool connected, const QString& error = QString());
  void updateFrozenTable();

  // actions on the selected process
  int selectedPid(QTableWidget* table) const;
  QString selectedName(QTableWidget* table) const;
  void freezeSelected();
  void resumePid(int pid);
  void lowerPrioritySelected();
  void showResult(const ControlReply& reply, const QString& action);

  TrackerClient client_;
  QTimer liveTimer_;
  QTimer usageTimer_;

  // header
  QLabel* statusPill_ = nullptr;
  QTabWidget* tabs_ = nullptr;

  // live tab
  QLabel* powerValue_ = nullptr;
  QLabel* cpuValue_ = nullptr;
  QLabel* batteryValue_ = nullptr;
  QLabel* sourceValue_ = nullptr;
  QTableWidget* processTable_ = nullptr;
  QPushButton* freezeButton_ = nullptr;
  QPushButton* resumeButton_ = nullptr;
  QPushButton* reniceButton_ = nullptr;
  QTableWidget* frozenTable_ = nullptr;
  QPushButton* resumeFrozenButton_ = nullptr;
  QLabel* lastActionLabel_ = nullptr;

  // usage tabs
  UsageTab* tab24h_ = nullptr;
  UsageTab* tabSession_ = nullptr;
  UsageTab* tabWeek_ = nullptr;

  // battery tab
  QLabel* batteryInfo_ = nullptr;
  QProgressBar* healthBar_ = nullptr;
  QLabel* healthText_ = nullptr;

  QLabel* updatedLabel_ = nullptr;  // "last update" text, right side of the status bar
  QSystemTrayIcon* tray_ = nullptr;
  bool trayHintShown_ = false;
  bool connected_ = false;
  bool firstRefresh_ = true;

  // processes frozen from this window (pid -> name). A frozen process uses no
  // CPU, so it drops out of the "top consumers" list; this list keeps it
  // visible so the user can always undo the action.
  QMap<int, QString> frozen_;
};
