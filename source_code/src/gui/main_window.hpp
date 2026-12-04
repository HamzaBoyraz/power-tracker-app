#pragma once

#include <QList>
#include <QMainWindow>
#include <QTimer>

#include <memory>

#include "tracker_client.hpp"

class QLabel;
class QSystemTrayIcon;
class QTabWidget;
class AppsTab;
class BatteryGauge;
class BatteryTab;
class OverviewTab;
class ProcessActions;
class Notifier;
class ProcessesTab;
class SettingsTab;

// Main window: header, five tabs and the system tray icon.
// Polls the daemon every 2 s (live data) and every 30 s (history) and hands
// the results to the tabs; hidden tabs are refreshed when they are opened.
class MainWindow : public QMainWindow {
 public:
  explicit MainWindow(bool useSessionBus, QWidget* parent = nullptr);
  ~MainWindow() override;

 protected:
  void closeEvent(QCloseEvent* event) override;  // close = hide to tray

 private:
  QWidget* buildHeader();
  void setupTray();
  void refreshLive();
  void refreshHistory();
  void setConnected(bool connected, const QString& error = QString());
  void report(const QString& message);

  TrackerClient client_;
  std::unique_ptr<ProcessActions> actions_;
  std::unique_ptr<Notifier> notifier_;
  QTimer liveTimer_;
  QTimer historyTimer_;
  QList<ProcessInfo> processes_;

  QLabel* statusPill_ = nullptr;
  BatteryGauge* headerGauge_ = nullptr;
  QLabel* headerPercent_ = nullptr;
  QLabel* updatedLabel_ = nullptr;
  QTabWidget* tabs_ = nullptr;
  OverviewTab* overview_ = nullptr;
  AppsTab* apps_ = nullptr;
  ProcessesTab* processesTab_ = nullptr;
  BatteryTab* battery_ = nullptr;
  SettingsTab* settings_ = nullptr;

  QSystemTrayIcon* tray_ = nullptr;
  bool trayHintShown_ = false;
  bool connected_ = false;
};
