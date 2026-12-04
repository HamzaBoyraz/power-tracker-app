#include "main_window.hpp"

#include <QAction>
#include <QApplication>
#include <QCloseEvent>
#include <QDateTime>
#include <QHBoxLayout>
#include <QLabel>
#include <QMenu>
#include <QStatusBar>
#include <QStyle>
#include <QSystemTrayIcon>
#include <QTabWidget>
#include <QVBoxLayout>

#include "app_icon.hpp"
#include "apps_tab.hpp"
#include "battery_tab.hpp"
#include "notifier.hpp"
#include "overview_tab.hpp"
#include "process_actions.hpp"
#include "processes_tab.hpp"
#include "settings_tab.hpp"
#include "theme.hpp"
#include "widgets.hpp"

namespace {
constexpr int kLiveIntervalMs = 2000;
constexpr int kHistoryIntervalMs = 30000;
enum Tab { kOverview, kApps, kProcesses, kBattery, kSettings };
}  // namespace

MainWindow::MainWindow(bool useSessionBus, QWidget* parent)
    : QMainWindow(parent), client_(useSessionBus) {
  setWindowTitle(QStringLiteral("Pardus PowerTracker"));
  setWindowIcon(makeAppIcon());
  resize(1120, 760);
  setMinimumSize(900, 600);

  actions_ = std::make_unique<ProcessActions>(client_, this, [this](const QString& m) { report(m); });

  auto* central = new QWidget;
  auto* root = new QVBoxLayout(central);
  root->setContentsMargins(0, 0, 0, 0);
  root->setSpacing(0);
  root->addWidget(buildHeader());

  tabs_ = new QTabWidget;
  tabs_->setDocumentMode(true);
  overview_ = new OverviewTab(client_);
  apps_ = new AppsTab(client_, *actions_);
  processesTab_ = new ProcessesTab(*actions_);
  battery_ = new BatteryTab(client_);
  settings_ = new SettingsTab(client_);
  tabs_->addTab(overview_, QStringLiteral("Genel Bakış"));
  tabs_->addTab(apps_, QStringLiteral("Uygulamalar"));
  tabs_->addTab(processesTab_, QStringLiteral("Süreçler"));
  tabs_->addTab(battery_, QStringLiteral("Pil"));
  tabs_->addTab(settings_, QStringLiteral("Ayarlar"));
  root->addWidget(tabs_, 1);
  setCentralWidget(central);

  updatedLabel_ = new QLabel;
  statusBar()->addPermanentWidget(updatedLabel_);
  statusBar()->showMessage(QStringLiteral("Servise bağlanılıyor..."));

  apps_->setReporter([this](const QString& m) { statusBar()->showMessage(m, 10000); });

  // "Uygulamasını göster" in the process menu jumps to the Applications tab
  processesTab_->setShowAppHandler([this](const QString& app) {
    tabs_->setCurrentIndex(kApps);
    apps_->selectApp(app);
  });

  // an opened tab gets fresh data at once
  connect(tabs_, &QTabWidget::currentChanged, this, [this](int) {
    processesTab_->setProcesses(processes_);
    apps_->setProcesses(processes_);
    refreshHistory();
  });

  connect(&liveTimer_, &QTimer::timeout, this, [this] { refreshLive(); });
  connect(&historyTimer_, &QTimer::timeout, this, [this] { refreshHistory(); });
  liveTimer_.start(kLiveIntervalMs);
  historyTimer_.start(kHistoryIntervalMs);

  setupTray();
  notifier_ = std::make_unique<Notifier>(client_, tray_);
  refreshLive();
  refreshHistory();
}

MainWindow::~MainWindow() = default;

QWidget* MainWindow::buildHeader() {
  auto* header = new QWidget;
  auto* layout = new QHBoxLayout(header);
  layout->setContentsMargins(20, 12, 20, 10);
  layout->setSpacing(12);

  auto* icon = new QLabel;
  icon->setPixmap(makeAppIcon().pixmap(36, 36));
  layout->addWidget(icon);

  auto* texts = new QVBoxLayout;
  texts->setSpacing(0);
  auto* title = new QLabel(QStringLiteral("Pardus PowerTracker"));
  title->setObjectName(QStringLiteral("title"));
  auto* subtitle = new QLabel(QStringLiteral("Uygulama bazlı güç ve pil izleyicisi"));
  subtitle->setObjectName(QStringLiteral("subtitle"));
  texts->addWidget(title);
  texts->addWidget(subtitle);
  layout->addLayout(texts);
  layout->addStretch();

  statusPill_ = new QLabel;
  layout->addWidget(statusPill_);
  headerGauge_ = new BatteryGauge(QSize(32, 15));
  layout->addWidget(headerGauge_);
  headerPercent_ = new QLabel;
  layout->addWidget(headerPercent_);
  return header;
}

void MainWindow::setupTray() {
  if (!QSystemTrayIcon::isSystemTrayAvailable()) {
    QApplication::setQuitOnLastWindowClosed(true);
    return;
  }
  tray_ = new QSystemTrayIcon(makeAppIcon(), this);
  tray_->setToolTip(QStringLiteral("Pardus PowerTracker"));
  auto* menu = new QMenu(this);
  QAction* show = menu->addAction(QStringLiteral("Pencereyi Göster"));
  QAction* themeAction = menu->addAction(QString());
  menu->addSeparator();
  QAction* quit = menu->addAction(QStringLiteral("Çıkış"));
  auto syncThemeText = [themeAction] {
    themeAction->setText(theme::current().dark ? QStringLiteral("Açık temaya geç")
                                               : QStringLiteral("Koyu temaya geç"));
  };
  syncThemeText();
  theme::onChanged(syncThemeText);
  connect(show, &QAction::triggered, this, [this] {
    showNormal();
    raise();
    activateWindow();
  });
  connect(themeAction, &QAction::triggered, this, [] {
    theme::setMode(theme::current().dark ? theme::Mode::Light : theme::Mode::Dark);
  });
  connect(quit, &QAction::triggered, qApp, &QApplication::quit);
  tray_->setContextMenu(menu);
  connect(tray_, &QSystemTrayIcon::activated, this, [this](QSystemTrayIcon::ActivationReason r) {
    if (r != QSystemTrayIcon::Trigger) return;
    if (isVisible()) {
      hide();
    } else {
      showNormal();
      raise();
      activateWindow();
    }
  });
  // clicking a notification opens the application it is about
  connect(tray_, &QSystemTrayIcon::messageClicked, this, [this] {
    showNormal();
    raise();
    activateWindow();
    if (notifier_ && !notifier_->lastApp().isEmpty()) {
      tabs_->setCurrentIndex(kApps);
      apps_->selectApp(notifier_->lastApp());
    }
  });
  tray_->show();
}

void MainWindow::closeEvent(QCloseEvent* event) {
  if (tray_ != nullptr && tray_->isVisible()) {
    hide();
    event->ignore();
    if (!trayHintShown_) {
      tray_->showMessage(QStringLiteral("PowerTracker arka planda"),
                         QStringLiteral("Uygulama sistem tepsisinde çalışmaya devam ediyor. "
                                        "Kapatmak için simgeye sağ tıklayıp 'Çıkış'ı seçin."),
                         makeAppIcon(), 4000);
      trayHintShown_ = true;
    }
    return;
  }
  event->accept();
}

void MainWindow::setConnected(bool connected, const QString& error) {
  if (connected && !connected_) statusBar()->clearMessage();
  connected_ = connected;
  statusPill_->setObjectName(connected ? QStringLiteral("statusOk") : QStringLiteral("statusError"));
  statusPill_->style()->unpolish(statusPill_);
  statusPill_->style()->polish(statusPill_);
  if (!connected) {
    statusPill_->setText(QStringLiteral("● Servis bağlantısı yok"));
    statusBar()->showMessage(error + QStringLiteral("  ") +
                             (client_.usesSessionBus()
                                  ? QStringLiteral("Daemon'u --session-bus ile başlatın.")
                                  : QStringLiteral("Başlatmak için: sudo systemctl start power-tracker-daemon")));
    updatedLabel_->clear();
  }
}

void MainWindow::report(const QString& message) {
  statusBar()->showMessage(message, 10000);
  refreshLive();  // show the new process state right away
}

void MainWindow::refreshLive() {
  const auto snap = client_.snapshot();
  if (!snap) {
    setConnected(false, client_.lastError());
    if (tray_) tray_->setToolTip(QStringLiteral("Pardus PowerTracker: servis bağlantısı yok"));
    return;
  }
  const bool reconnected = !connected_;
  setConnected(true);
  statusPill_->setText(QStringLiteral("● Servise bağlı · ") +
                       (snap->source == QLatin1String("RAPL") ? QStringLiteral("RAPL")
                                                              : QStringLiteral("Tahmin")));
  if (snap->timestamp == 0) {
    updatedLabel_->setText(QStringLiteral("İlk ölçüm bekleniyor..."));
    return;
  }

  if (const auto procs = client_.processes()) processes_ = *procs;

  headerGauge_->setLevel(snap->batteryPercent, snap->batteryPercent >= 0);
  headerPercent_->setText(snap->batteryPercent >= 0 ? formatPercent(snap->batteryPercent) : QString());

  overview_->setSnapshot(*snap, processes_);
  apps_->setProcesses(processes_);
  processesTab_->setProcesses(processes_);
  battery_->setSnapshot(*snap);
  notifier_->update(*snap, processes_);

  if (tray_) {
    tray_->setToolTip(QStringLiteral("Pardus PowerTracker\nCPU gücü: %1  •  CPU: %2%3")
                          .arg(formatWatts(snap->totalWatts), formatPercent(snap->cpuPercent),
                               snap->batteryPercent >= 0
                                   ? QStringLiteral("  •  Pil: ") + formatPercent(snap->batteryPercent)
                                   : QString()));
  }
  updatedLabel_->setText(QStringLiteral("Son güncelleme: %1")
                             .arg(QDateTime::currentDateTime().toString(QStringLiteral("HH:mm:ss"))));
  if (reconnected) refreshHistory();
}

void MainWindow::refreshHistory() {
  if (!connected_) return;
  // only the visible tab asks the database; the others load when opened
  switch (tabs_->currentIndex()) {
    case kOverview: overview_->refreshHistory(); break;
    case kApps: apps_->refreshHistory(); break;
    case kBattery: battery_->refreshHistory(); break;
    default: break;
  }
}
