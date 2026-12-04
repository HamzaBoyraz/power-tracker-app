#pragma once

// "Uygulamalar" tab: processes grouped into applications (PID tree, done by
// the daemon). A range selector chooses Şimdi / Son 24 saat / Son şarjdan
// beri / Son 7 gün; the right panel shows the selected application.

#include <QHash>
#include <QList>
#include <QString>
#include <QWidget>

#include <functional>

#include "tracker_client.hpp"

class QButtonGroup;
class QFrame;
class QLabel;
class QListWidget;
class QTableWidget;
class HourHistogram;
class ProcessActions;

class AppsTab : public QWidget {
 public:
  AppsTab(TrackerClient& client, ProcessActions& actions, QWidget* parent = nullptr);

  void setProcesses(const QList<ProcessInfo>& processes);  // live data, every 2 s
  void refreshHistory();       // range data from the database (every 30 s / on show)
  void selectApp(const QString& app);
  // shows messages in the status bar
  void setReporter(std::function<void(const QString&)> report) { report_ = std::move(report); }

 private:
  struct AppRow {
    QString name;
    double value = 0.0;     // W for "Şimdi", J for the other ranges
    double seconds = 0.0;   // active time (ranges)
    int processCount = 0;
    double watts = 0.0;     // current power of the running processes
  };

  void rebuildTable();
  void updateDetail();
  void showContextMenu(const QPoint& pos);
  QList<int> pidsOf(const QString& app) const;
  bool isNow() const { return range_ == 0; }

  TrackerClient& client_;
  ProcessActions& actions_;
  QList<ProcessInfo> processes_;
  QList<AppUsage> usage_;     // result of GetAppUsage for the selected range
  int range_ = 1;             // 0 now, 1 24h, 2 session, 3 week
  QString selected_;
  QString histogramApp_;      // app whose histogram is on screen

  QButtonGroup* rangeGroup_ = nullptr;
  QLabel* rangeNote_ = nullptr;
  QTableWidget* table_ = nullptr;

  QLabel* detailTitle_ = nullptr;
  QLabel* detailSub_ = nullptr;
  QLabel* statNow_ = nullptr;
  QLabel* statRange_ = nullptr;
  QLabel* statRangeTitle_ = nullptr;
  QLabel* statShare_ = nullptr;
  HourHistogram* histogram_ = nullptr;
  QListWidget* procList_ = nullptr;
  bool menuOpen_ = false;

  // battery restrictions
  void loadPolicies();
  void setPolicy(const QString& app, int level);
  int policyOf(const QString& app) const { return policies_.value(app, 0); }
  QHash<QString, int> policies_;
  std::function<void(const QString&)> report_;
  bool cpuLimitSupported_ = false;
  QButtonGroup* policyGroup_ = nullptr;
  QLabel* policyNote_ = nullptr;
};
