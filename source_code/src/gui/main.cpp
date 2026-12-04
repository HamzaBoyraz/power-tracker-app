// Pardus PowerTracker - Qt6 GUI (power-tracker-gui)
//
// Runs as the normal desktop user. It never reads hardware counters itself:
// all data comes from power-tracker-daemon (root) over D-Bus, and process
// interventions are sent to the daemon, which checks permissions.
//
// Usage: power-tracker-gui [--session-bus] [--hidden]
//   --session-bus  talk to a daemon started with --session-bus (testing)
//   --hidden       start minimized to the system tray

#include <QApplication>
#include <QStringList>
#include <QStyleFactory>

#include "app_icon.hpp"
#include "main_window.hpp"
#include "theme.hpp"

int main(int argc, char* argv[]) {
  QApplication app(argc, argv);
  QApplication::setApplicationName(QStringLiteral("Pardus PowerTracker"));
  QApplication::setDesktopFileName(QStringLiteral("power-tracker"));
  QApplication::setWindowIcon(makeAppIcon());

  // Fusion style + our stylesheet look the same on XFCE and GNOME
  QApplication::setStyle(QStyleFactory::create(QStringLiteral("Fusion")));
  app.setStyleSheet(theme::styleSheet());

  // keep running in the tray when the window is closed
  QApplication::setQuitOnLastWindowClosed(false);

  const QStringList args = QApplication::arguments();
  const bool useSessionBus = args.contains(QStringLiteral("--session-bus"));
  const bool startHidden = args.contains(QStringLiteral("--hidden"));

  MainWindow window(useSessionBus);
  if (!startHidden) {
    window.show();
  }
  return QApplication::exec();
}
