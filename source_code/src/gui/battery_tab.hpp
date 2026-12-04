#pragma once

// "Pil" tab: big battery gauge, battery level since unplugging (with a
// predicted end), battery health and per-application battery usage.

#include <QWidget>

#include "tracker_client.hpp"
#include "widgets.hpp"

class QButtonGroup;
class QLabel;
class QProgressBar;
class QStackedLayout;
class BatteryGauge;

class BatteryTab : public QWidget {
 public:
  explicit BatteryTab(TrackerClient& client, QWidget* parent = nullptr);

  void setSnapshot(const Snapshot& snap);  // every 2 s
  void refreshHistory();                   // every 30 s / on show

 private:
  TrackerClient& client_;
  QStackedLayout* stack_ = nullptr;  // page 0: no battery, page 1: battery

  BatteryGauge* gauge_ = nullptr;
  QLabel* percent_ = nullptr;
  QLabel* status_ = nullptr;
  QLabel* remaining_ = nullptr;
  QLabel* since_ = nullptr;
  LineChart* levelChart_ = nullptr;
  QLabel* healthValue_ = nullptr;
  QProgressBar* healthBar_ = nullptr;
  QLabel* healthText_ = nullptr;

  QButtonGroup* usageRange_ = nullptr;
  QLabel* usageNote_ = nullptr;
  BarList* usageList_ = nullptr;
  bool onBattery_ = false;
  int percentNow_ = -1;
};
