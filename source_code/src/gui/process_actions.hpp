#pragma once

// Freeze / resume / renice requests for one process or a whole application,
// shared by the "Süreçler" and "Uygulamalar" tabs. Asks for confirmation
// before freezing and reports the measured response time.

#include <QList>
#include <QString>

#include <functional>

class QMenu;
class QWidget;
class TrackerClient;

class ProcessActions {
 public:
  using Report = std::function<void(const QString& message)>;

  ProcessActions(TrackerClient& client, QWidget* dialogParent, Report report);

  // label is shown in dialogs and messages, e.g. "firefox (PID 2140)" or "firefox (12 süreç)"
  void freeze(const QList<int>& pids, const QString& label);
  void resume(const QList<int>& pids, const QString& label);
  void setNice(const QList<int>& pids, int niceValue, const QString& label);

  // adds the standard entries to a context menu (Dondur, Devam Ettir, Önceliği düşür ▸)
  void addToMenu(QMenu* menu, const QList<int>& pids, const QString& label, bool anyStopped,
                 bool anyRunning);

 private:
  TrackerClient& client_;
  QWidget* dialogParent_;
  Report report_;
};
