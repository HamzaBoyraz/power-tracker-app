#pragma once

// One tab showing which applications used how much energy in a time range
// ("24h", "session" or "week"): a donut chart plus a table with the details.

#include <QString>
#include <QWidget>

class QLabel;
class QTableWidget;
class PieChart;
class TrackerClient;

class UsageTab : public QWidget {
 public:
  UsageTab(TrackerClient& client, const QString& range, const QString& description,
           QWidget* parent = nullptr);

  // asks the daemon for fresh numbers; returns false if the daemon is unreachable
  bool refresh();

 private:
  void updateSessionLabel();

  TrackerClient& client_;
  QString range_;
  QLabel* infoLabel_ = nullptr;
  PieChart* chart_ = nullptr;
  QTableWidget* table_ = nullptr;
};
