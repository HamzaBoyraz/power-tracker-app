#include <QApplication>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusVirtualObject>
#include <QStringList>
#include <QStyleFactory>

#include "app_icon.hpp"
#include "main_window.hpp"
#include "theme.hpp"

namespace {

constexpr auto kGuiService = "org.pardus.PowerTracker.Gui";
constexpr auto kGuiPath = "/org/pardus/PowerTracker/Gui";
constexpr auto kGuiInterface = "org.pardus.PowerTracker.Gui";

// receives "Activate" over Session D-Bus and brings the hidden window to front
// (uses QDBusVirtualObject so Q_OBJECT / moc is not needed)
class GuiActivator : public QDBusVirtualObject {
 public:
  explicit GuiActivator(MainWindow& window) : window_(window) {}

  QString introspect(const QString&) const override {
    return QStringLiteral(
        "<node><interface name=\"org.pardus.PowerTracker.Gui\">"
        "<method name=\"Activate\"/>"
        "</interface></node>");
  }

  bool handleMessage(const QDBusMessage& msg, const QDBusConnection& conn) override {
    if (msg.interface() == QLatin1String(kGuiInterface) &&
        msg.member() == QLatin1String("Activate")) {
      window_.showNormal();
      window_.raise();
      window_.activateWindow();
      conn.send(msg.createReply());
      return true;
    }
    return false;
  }

 private:
  MainWindow& window_;
};

}  // namespace

int main(int argc, char* argv[]) {
  QApplication app(argc, argv);
  QApplication::setOrganizationName(QStringLiteral("Pardus"));
  QApplication::setApplicationName(QStringLiteral("PowerTracker"));
  QApplication::setApplicationDisplayName(QStringLiteral("Pardus PowerTracker"));
  QApplication::setDesktopFileName(QStringLiteral("pardus-powertracker"));
  QApplication::setWindowIcon(QIcon::fromTheme(QStringLiteral("power-tracker"), makeAppIcon()));

  // check if another GUI instance is already running in this desktop session
  QDBusConnection sessionBus = QDBusConnection::sessionBus();
  if (sessionBus.isConnected() &&
      !sessionBus.registerService(QString::fromLatin1(kGuiService))) {
    QDBusMessage call = QDBusMessage::createMethodCall(
        QString::fromLatin1(kGuiService), QString::fromLatin1(kGuiPath),
        QString::fromLatin1(kGuiInterface), QStringLiteral("Activate"));
    sessionBus.call(call, QDBus::Block, 1500);
    return 0;  // existing instance raised its window; exit cleanly
  }

  QApplication::setStyle(QStyleFactory::create(QStringLiteral("Fusion")));
  theme::init();
  QApplication::setQuitOnLastWindowClosed(false);

  const QStringList args = QApplication::arguments();
  MainWindow window(args.contains(QStringLiteral("--session-bus")));

  GuiActivator activator(window);
  if (sessionBus.isConnected()) {
    sessionBus.registerVirtualObject(QString::fromLatin1(kGuiPath), &activator);
  }

  if (!args.contains(QStringLiteral("--hidden"))) {
    window.show();
  }
  return QApplication::exec();
}
