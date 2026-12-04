#pragma once

// "Genel Bakış" tab: summary cards, live power chart (10 minutes), the top
// consumers of the last 24 hours and the hourly energy histogram.

#include <QWidget>

#include "tracker_client.hpp"
#include "widgets.hpp"

class QLabel;
class BatteryGauge;

class OverviewTab : public QWidget {
 public:
  explicit OverviewTab(TrackerClient& client, QWidget* parent = nullptr);

  void setSnapshot(const Snapshot& snap, const QList<ProcessInfo>& processes);  // every 2 s
  void refreshHistory();  // every 30 s / on show

 private:
  TrackerClient& client_;
  Card power_;
  Card cpu_;
  Card battery_;
  Card remaining_;
  BatteryGauge* gauge_ = nullptr;
  QLabel* batteryValue_ = nullptr;
  LineChart* powerChart_ = nullptr;
  BarList* topApps_ = nullptr;
  HourHistogram* histogram_ = nullptr;
  QLabel* histTotal_ = nullptr;
};
