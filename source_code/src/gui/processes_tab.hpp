#pragma once

// "Süreçler" tab: every process with all details, as a flat list or as the
// parent/child tree. Right click opens the actions menu.

#include <QHash>
#include <QList>
#include <QSet>
#include <QString>
#include <QWidget>

#include <functional>

#include "tracker_client.hpp"

class QCheckBox;
class QLabel;
class QLineEdit;
class QTreeWidget;
class QTreeWidgetItem;
class ProcessActions;

class ProcessesTab : public QWidget {
 public:
  ProcessesTab(ProcessActions& actions, QWidget* parent = nullptr);

  // new data from the daemon (called every 2 s by the main window)
  void setProcesses(const QList<ProcessInfo>& processes);
  // the "Uygulamasını göster" menu entry calls this
  void setShowAppHandler(std::function<void(const QString&)> handler) { showApp_ = std::move(handler); }

 private:
  void rebuild();
  void showContextMenu(const QPoint& pos);
  QTreeWidgetItem* makeItem(const ProcessInfo& p);
  static QString userName(uint uid);

  ProcessActions& actions_;
  std::function<void(const QString&)> showApp_;
  QList<ProcessInfo> processes_;

  QLineEdit* search_ = nullptr;
  QCheckBox* onlyMine_ = nullptr;
  QCheckBox* treeView_ = nullptr;
  QLabel* countLabel_ = nullptr;
  QTreeWidget* tree_ = nullptr;

  QSet<int> collapsed_;  // PIDs the user collapsed in tree view (kept across refreshes)
  bool menuOpen_ = false;
};
