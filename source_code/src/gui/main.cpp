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
  QApplication::setOrganizationName(QStringLiteral("Pardus"));
  QApplication::setApplicationName(QStringLiteral("PowerTracker"));
  QApplication::setApplicationDisplayName(QStringLiteral("Pardus PowerTracker"));
  QApplication::setDesktopFileName(QStringLiteral("pardus-powertracker"));
  // installed icon (data/power-tracker.svg) if available, else the same design drawn in code
  QApplication::setWindowIcon(QIcon::fromTheme(QStringLiteral("power-tracker"), makeAppIcon()));

  // Fusion + our stylesheet look the same on XFCE and GNOME
  QApplication::setStyle(QStyleFactory::create(QStringLiteral("Fusion")));
  theme::init();  // loads the saved theme (dark / light / system) and applies it

  // keep running in the tray when the window is closed
  QApplication::setQuitOnLastWindowClosed(false);

  const QStringList args = QApplication::arguments();
  MainWindow window(args.contains(QStringLiteral("--session-bus")));
  if (!args.contains(QStringLiteral("--hidden"))) {
    window.show();
  }
  return QApplication::exec();
}
