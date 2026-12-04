#include "main_window.hpp"

#include <QAction>
#include <QApplication>
#include <QCloseEvent>
#include <QDateTime>
#include <QFile>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QMenu>
#include <QMessageBox>
#include <QProgressBar>
#include <QPushButton>
#include <QStatusBar>
#include <QStyle>
#include <QSystemTrayIcon>
#include <QTabWidget>
#include <QTableWidget>
#include <QVBoxLayout>

#include "app_icon.hpp"
#include "dbus_names.hpp"
#include "theme.hpp"
#include "usage_tab.hpp"

namespace {

constexpr int kLiveIntervalMs = 2000;
constexpr int kUsageIntervalMs = 30000;
constexpr int kLowPriorityNice = 10;  // "Önceliği Düşür" sets nice to this value

// process state from /proc/<pid>/stat ('T' = stopped). Every user can read
// this file, so the GUI checks it directly without asking the daemon.
// Returns 0 if the process no longer exists.
char processState(int pid) {
  QFile file(QStringLiteral("/proc/%1/stat").arg(pid));
  if (!file.open(QIODevice::ReadOnly)) return 0;
  const QByteArray line = file.readLine();
  const int close = line.lastIndexOf(')');  // comm may contain spaces
  if (close < 0 || close + 2 >= line.size()) return 0;
  return line.at(close + 2);
}

// nice value of a process (field 19 of /proc/<pid>/stat)
QString processNice(int pid) {
  QFile file(QStringLiteral("/proc/%1/stat").arg(pid));
  if (!file.open(QIODevice::ReadOnly)) return QStringLiteral("-");
  const QByteArray line = file.readLine();
  const int close = line.lastIndexOf(')');
  if (close < 0) return QStringLiteral("-");
  const QList<QByteArray> fields = line.mid(close + 2).trimmed().split(' ');
  // fields[0] is field 3 (state), so field 19 is fields[16]
  return fields.size() > 16 ? QString::fromLatin1(fields.at(16)) : QStringLiteral("-");
}

QTableWidgetItem* makeItem(const QString& text, Qt::Alignment align = Qt::AlignLeft) {
  auto* item = new QTableWidgetItem(text);
  item->setTextAlignment(align | Qt::AlignVCenter);
  return item;
}

// small rounded card with a title and a big value
QFrame* makeCard(const QString& title, QLabel*& valueLabel) {
  auto* card = new QFrame;
  card->setObjectName(QStringLiteral("card"));
  auto* layout = new QVBoxLayout(card);
  layout->setContentsMargins(14, 10, 14, 12);
  auto* titleLabel = new QLabel(title);
  titleLabel->setObjectName(QStringLiteral("cardTitle"));
  valueLabel = new QLabel(QStringLiteral("–"));
  valueLabel->setObjectName(QStringLiteral("cardValue"));
  layout->addWidget(titleLabel);
  layout->addWidget(valueLabel);
  return card;
}

QTableWidget* makeTable(const QStringList& headers) {
  auto* table = new QTableWidget(0, headers.size());
  table->setHorizontalHeaderLabels(headers);
  table->verticalHeader()->setVisible(false);
  table->setEditTriggers(QAbstractItemView::NoEditTriggers);
  table->setSelectionBehavior(QAbstractItemView::SelectRows);
  table->setSelectionMode(QAbstractItemView::SingleSelection);
  table->setAlternatingRowColors(true);
  table->setShowGrid(false);
  return table;
}

QString sourceName(const QString& source) {
  if (source == QLatin1String("RAPL")) return QStringLiteral("RAPL (donanım)");
  if (source == QLatin1String("Heuristic")) return QStringLiteral("Tahmin modeli");
  return source;
}

}  // namespace

MainWindow::MainWindow(bool useSessionBus, QWidget* parent)
    : QMainWindow(parent), client_(useSessionBus) {
  setWindowTitle(QStringLiteral("Pardus PowerTracker"));
  setWindowIcon(makeAppIcon());
  resize(1000, 680);

  auto* central = new QWidget;
  auto* root = new QVBoxLayout(central);
  root->setContentsMargins(18, 14, 18, 10);
  root->setSpacing(12);
  root->addWidget(buildHeader());

  tabs_ = new QTabWidget;
  tabs_->addTab(buildLiveTab(), QStringLiteral("Anlık"));
  tab24h_ = new UsageTab(client_, QString::fromLatin1(powertracker::dbus::kRange24h),
                         QStringLiteral("Son 24 saatte hangi uygulama ne kadar enerji tüketti:"));
  tabSession_ = new UsageTab(client_, QString::fromLatin1(powertracker::dbus::kRangeSession),
                             QStringLiteral("Cihaz en son prizden çıkarıldığından beri tüketim:"));
  tabWeek_ = new UsageTab(client_, QString::fromLatin1(powertracker::dbus::kRangeWeek),
                          QStringLiteral("Son 7 günün (bugün dahil) uygulama bazlı tüketimi:"));
  tabs_->addTab(tab24h_, QStringLiteral("Son 24 Saat"));
  tabs_->addTab(tabSession_, QStringLiteral("Son Şarjdan Beri"));
  tabs_->addTab(tabWeek_, QStringLiteral("Son 7 Gün"));
  tabs_->addTab(buildBatteryTab(), QStringLiteral("Pil Sağlığı"));
  root->addWidget(tabs_, 1);
  setCentralWidget(central);

  updatedLabel_ = new QLabel;
  statusBar()->addPermanentWidget(updatedLabel_);
  statusBar()->showMessage(QStringLiteral("Servise bağlanılıyor..."));

  // switching to a usage tab refreshes it immediately
  connect(tabs_, &QTabWidget::currentChanged, this, [this](int) { refreshUsage(); });

  connect(&liveTimer_, &QTimer::timeout, this, [this] { refreshLive(); });
  connect(&usageTimer_, &QTimer::timeout, this, [this] { refreshUsage(); });
  liveTimer_.start(kLiveIntervalMs);
  usageTimer_.start(kUsageIntervalMs);

  setupTray();
  refreshLive();
}

QWidget* MainWindow::buildHeader() {
  auto* header = new QWidget;
  auto* layout = new QHBoxLayout(header);
  layout->setContentsMargins(0, 0, 0, 0);

  auto* iconLabel = new QLabel;
  iconLabel->setPixmap(makeAppIcon().pixmap(40, 40));
  layout->addWidget(iconLabel);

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
  return header;
}

QWidget* MainWindow::buildLiveTab() {
  auto* page = new QWidget;
  auto* root = new QVBoxLayout(page);
  root->setContentsMargins(16, 16, 16, 16);
  root->setSpacing(12);

  auto* cards = new QHBoxLayout;
  cards->setSpacing(12);
  cards->addWidget(makeCard(QStringLiteral("Toplam CPU gücü"), powerValue_));
  cards->addWidget(makeCard(QStringLiteral("CPU kullanımı"), cpuValue_));
  cards->addWidget(makeCard(QStringLiteral("Pil"), batteryValue_));
  cards->addWidget(makeCard(QStringLiteral("Ölçüm kaynağı"), sourceValue_));
  root->addLayout(cards);

  auto* listTitle = new QLabel(QStringLiteral("En çok güç tüketen süreçler"));
  listTitle->setObjectName(QStringLiteral("sectionTitle"));
  root->addWidget(listTitle);

  processTable_ = makeTable({QStringLiteral("PID"), QStringLiteral("Süreç"),
                             QStringLiteral("CPU"), QStringLiteral("Güç"),
                             QStringLiteral("Toplam enerji"), QStringLiteral("Nice"),
                             QStringLiteral("Durum")});
  processTable_->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
  for (int c : {0, 2, 3, 4, 5, 6}) {
    processTable_->horizontalHeader()->setSectionResizeMode(c, QHeaderView::ResizeToContents);
  }
  root->addWidget(processTable_, 3);

  auto* buttons = new QHBoxLayout;
  freezeButton_ = new QPushButton(QStringLiteral("Dondur (SIGSTOP)"));
  freezeButton_->setObjectName(QStringLiteral("primary"));
  freezeButton_->setToolTip(QStringLiteral(
      "Süreç kapatılmaz, yalnızca durdurulur. 'Devam Ettir' ile kaldığı yerden sürer."));
  resumeButton_ = new QPushButton(QStringLiteral("Devam Ettir (SIGCONT)"));
  reniceButton_ = new QPushButton(QStringLiteral("Önceliği Düşür (nice %1)").arg(kLowPriorityNice));
  reniceButton_->setObjectName(QStringLiteral("secondary"));
  reniceButton_->setToolTip(QStringLiteral(
      "Süreç çalışmaya devam eder ama işlemciyi diğer süreçlerden sonra kullanır."));
  buttons->addWidget(freezeButton_);
  buttons->addWidget(resumeButton_);
  buttons->addWidget(reniceButton_);
  buttons->addStretch();
  root->addLayout(buttons);

  connect(freezeButton_, &QPushButton::clicked, this, [this] { freezeSelected(); });
  connect(resumeButton_, &QPushButton::clicked, this,
          [this] { resumePid(selectedPid(processTable_)); });
  connect(reniceButton_, &QPushButton::clicked, this, [this] { lowerPrioritySelected(); });

  auto* frozenTitle = new QLabel(QStringLiteral("Dondurulan süreçler"));
  frozenTitle->setObjectName(QStringLiteral("sectionTitle"));
  root->addWidget(frozenTitle);

  frozenTable_ = makeTable({QStringLiteral("PID"), QStringLiteral("Süreç"),
                            QStringLiteral("Durum")});
  frozenTable_->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
  frozenTable_->setMaximumHeight(120);
  root->addWidget(frozenTable_, 1);

  auto* frozenRow = new QHBoxLayout;
  resumeFrozenButton_ = new QPushButton(QStringLiteral("Seçileni Devam Ettir"));
  frozenRow->addWidget(resumeFrozenButton_);
  lastActionLabel_ = new QLabel;
  lastActionLabel_->setObjectName(QStringLiteral("subtitle"));
  lastActionLabel_->setWordWrap(true);
  frozenRow->addWidget(lastActionLabel_, 1);
  root->addLayout(frozenRow);
  connect(resumeFrozenButton_, &QPushButton::clicked, this,
          [this] { resumePid(selectedPid(frozenTable_)); });

  updateFrozenTable();
  return page;
}

QWidget* MainWindow::buildBatteryTab() {
  auto* page = new QWidget;
  auto* root = new QVBoxLayout(page);
  root->setContentsMargins(24, 24, 24, 24);
  root->setSpacing(14);

  auto* title = new QLabel(QStringLiteral("Batarya sağlığı (State of Health)"));
  title->setObjectName(QStringLiteral("sectionTitle"));
  root->addWidget(title);

  healthBar_ = new QProgressBar;
  healthBar_->setRange(0, 100);
  healthBar_->setValue(0);
  healthBar_->setFormat(QStringLiteral("%p%"));
  root->addWidget(healthBar_);

  healthText_ = new QLabel;
  healthText_->setWordWrap(true);
  root->addWidget(healthText_);

  batteryInfo_ = new QLabel;
  batteryInfo_->setObjectName(QStringLiteral("subtitle"));
  batteryInfo_->setWordWrap(true);
  root->addWidget(batteryInfo_);

  auto* hint = new QLabel(QStringLiteral(
      "Sağlık oranı, bataryanın şu an dolabildiği en yüksek kapasitenin (energy_full) "
      "fabrika tasarım kapasitesine (energy_full_design) oranıdır. Değerler "
      "/sys/class/power_supply/BAT* dizininden okunur."));
  hint->setObjectName(QStringLiteral("hint"));
  hint->setWordWrap(true);
  root->addWidget(hint);
  root->addStretch();
  return page;
}

void MainWindow::setupTray() {
  if (!QSystemTrayIcon::isSystemTrayAvailable()) {
    // no tray (some desktops): closing the window quits the app
    QApplication::setQuitOnLastWindowClosed(true);
    return;
  }
  tray_ = new QSystemTrayIcon(makeAppIcon(), this);
  tray_->setToolTip(QStringLiteral("Pardus PowerTracker"));

  auto* menu = new QMenu(this);
  QAction* showAction = menu->addAction(QStringLiteral("Pencereyi Göster"));
  menu->addSeparator();
  QAction* quitAction = menu->addAction(QStringLiteral("Çıkış"));
  connect(showAction, &QAction::triggered, this, [this] {
    showNormal();
    raise();
    activateWindow();
  });
  connect(quitAction, &QAction::triggered, qApp, &QApplication::quit);
  tray_->setContextMenu(menu);

  // left click toggles the window
  connect(tray_, &QSystemTrayIcon::activated, this,
          [this](QSystemTrayIcon::ActivationReason reason) {
            if (reason != QSystemTrayIcon::Trigger) return;
            if (isVisible()) {
              hide();
            } else {
              showNormal();
              raise();
              activateWindow();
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
  if (connected && !connected_) {
    statusBar()->clearMessage();  // remove the old "service is down" message
  }
  connected_ = connected;
  statusPill_->setObjectName(connected ? QStringLiteral("statusOk")
                                       : QStringLiteral("statusError"));
  statusPill_->setText(connected ? QStringLiteral("● Servise bağlı")
                                 : QStringLiteral("● Servis bağlantısı yok"));
  // object name changed -> re-apply the stylesheet to pick the new colors
  statusPill_->style()->unpolish(statusPill_);
  statusPill_->style()->polish(statusPill_);

  if (!connected) {
    const QString hint = client_.usesSessionBus()
                             ? QStringLiteral("Daemon'u --session-bus ile başlatın.")
                             : QStringLiteral("Başlatmak için: sudo systemctl start power-tracker-daemon");
    statusBar()->showMessage(error + QStringLiteral("  ") + hint);
    updatedLabel_->clear();
  }
}

void MainWindow::refreshLive() {
  const auto snap = client_.snapshot();
  if (!snap) {
    setConnected(false, client_.lastError());
    processTable_->setRowCount(0);
    powerValue_->setText(QStringLiteral("–"));
    cpuValue_->setText(QStringLiteral("–"));
    if (tray_) tray_->setToolTip(QStringLiteral("Pardus PowerTracker: servis bağlantısı yok"));
    updateFrozenTable();
    return;
  }
  const bool wasConnected = connected_ && !firstRefresh_;
  firstRefresh_ = false;
  setConnected(true);
  if (!wasConnected) {
    refreshUsage();  // the daemon just came back
  }

  if (snap->timestamp == 0) {
    updatedLabel_->setText(QStringLiteral("İlk ölçüm bekleniyor..."));
    return;
  }

  // cards
  powerValue_->setText(QString::number(snap->totalWatts, 'f', 2) + QStringLiteral(" W"));
  cpuValue_->setText(QStringLiteral("%") + QString::number(snap->cpuPercent, 'f', 1));
  if (snap->batteryPercent < 0) {
    batteryValue_->setText(QStringLiteral("Yok"));
  } else {
    batteryValue_->setText(QStringLiteral("%%1 %2")
                               .arg(snap->batteryPercent)
                               .arg(snap->onBattery ? QStringLiteral("(pilde)")
                                                    : QStringLiteral("(şarjda)")));
  }
  sourceValue_->setText(sourceName(snap->source));

  // process table: keep the selected PID selected after the refresh
  const int keepPid = selectedPid(processTable_);
  processTable_->setUpdatesEnabled(false);
  processTable_->setRowCount(snap->processes.size());
  int reselectRow = -1;
  for (int i = 0; i < snap->processes.size(); ++i) {
    const auto& p = snap->processes.at(i);
    const char state = processState(p.pid);
    const bool stopped = (state == 'T' || state == 't');
    processTable_->setItem(i, 0, makeItem(QString::number(p.pid), Qt::AlignRight));
    processTable_->setItem(i, 1, makeItem(p.name));
    processTable_->setItem(
        i, 2, makeItem(QStringLiteral("%") + QString::number(p.cpuPercent, 'f', 1), Qt::AlignRight));
    processTable_->setItem(
        i, 3, makeItem(QString::number(p.watts, 'f', 2) + QStringLiteral(" W"), Qt::AlignRight));
    processTable_->setItem(
        i, 4, makeItem(QString::number(p.energyJoules, 'f', 1) + QStringLiteral(" J"), Qt::AlignRight));
    processTable_->setItem(i, 5, makeItem(processNice(p.pid), Qt::AlignRight));
    auto* stateItem = makeItem(stopped ? QStringLiteral("Donduruldu") : QStringLiteral("Çalışıyor"));
    stateItem->setForeground(stopped ? theme::kPurpleLight : theme::kTextMuted);
    processTable_->setItem(i, 6, stateItem);
    if (p.pid == keepPid) reselectRow = i;
  }
  if (reselectRow >= 0) processTable_->selectRow(reselectRow);
  processTable_->setUpdatesEnabled(true);

  // battery tab
  if (snap->batteryPercent < 0) {
    healthBar_->setValue(0);
    healthBar_->setFormat(QStringLiteral("Pil bulunamadı"));
    healthText_->setText(QStringLiteral(
        "Bu cihazda pil algılanmadı (masaüstü bilgisayar veya sanal makine)."));
    batteryInfo_->clear();
  } else {
    if (snap->batteryHealth >= 0) {
      healthBar_->setValue(static_cast<int>(snap->batteryHealth + 0.5));
      healthBar_->setFormat(QStringLiteral("%p%"));
      const double h = snap->batteryHealth;
      const QString verdict = h >= 80 ? QStringLiteral("Batarya iyi durumda.")
                              : h >= 60 ? QStringLiteral("Batarya bir miktar yıpranmış.")
                                        : QStringLiteral("Batarya ciddi şekilde yıpranmış; "
                                                         "değişim düşünülebilir.");
      healthText_->setText(QStringLiteral("Bataryanın şu anki tam kapasitesi, ilk günkü "
                                          "kapasitesinin %%1'i. %2")
                               .arg(QString::number(h, 'f', 1), verdict));
    } else {
      healthBar_->setValue(0);
      healthBar_->setFormat(QStringLiteral("Bilinmiyor"));
      healthText_->setText(QStringLiteral("Bu batarya kapasite bilgisi sağlamıyor."));
    }
    QString info = QStringLiteral("Doluluk: %%1  •  Durum: %2").arg(snap->batteryPercent).arg(snap->batteryStatus);
    if (snap->batteryWatts >= 0) {
      info += QStringLiteral("  •  Deşarj gücü: %1 W").arg(QString::number(snap->batteryWatts, 'f', 2));
    }
    batteryInfo_->setText(info);
  }

  if (tray_) {
    tray_->setToolTip(QStringLiteral("Pardus PowerTracker\nCPU gücü: %1 W  •  CPU: %%2")
                          .arg(QString::number(snap->totalWatts, 'f', 2),
                               QString::number(snap->cpuPercent, 'f', 0)));
  }
  updateFrozenTable();
  updatedLabel_->setText(QStringLiteral("Son güncelleme: %1")
                             .arg(QDateTime::currentDateTime().toString(QStringLiteral("HH:mm:ss"))));
}

void MainWindow::refreshUsage() {
  if (!connected_) return;
  // only the visible usage tab is refreshed (the others when they are opened)
  QWidget* current = tabs_->currentWidget();
  if (current == tab24h_) {
    tab24h_->refresh();
  } else if (current == tabSession_) {
    tabSession_->refresh();
  } else if (current == tabWeek_) {
    tabWeek_->refresh();
  }
}

void MainWindow::updateFrozenTable() {
  // drop processes that exited or were resumed from outside (e.g. kill -CONT)
  for (auto it = frozen_.begin(); it != frozen_.end();) {
    const char state = processState(it.key());
    if (state == 0 || (state != 'T' && state != 't')) {
      it = frozen_.erase(it);
    } else {
      ++it;
    }
  }
  const int keepPid = selectedPid(frozenTable_);
  frozenTable_->setRowCount(frozen_.size());
  int row = 0;
  for (auto it = frozen_.cbegin(); it != frozen_.cend(); ++it, ++row) {
    frozenTable_->setItem(row, 0, makeItem(QString::number(it.key()), Qt::AlignRight));
    frozenTable_->setItem(row, 1, makeItem(it.value()));
    auto* stateItem = makeItem(QStringLiteral("Donduruldu"));
    stateItem->setForeground(theme::kPurpleLight);
    frozenTable_->setItem(row, 2, stateItem);
    if (it.key() == keepPid) frozenTable_->selectRow(row);
  }
  if (frozen_.size() == 1) frozenTable_->selectRow(0);
  resumeFrozenButton_->setEnabled(!frozen_.isEmpty());
}

int MainWindow::selectedPid(QTableWidget* table) const {
  const auto rows = table->selectionModel()->selectedRows();
  if (rows.isEmpty()) return -1;
  const QTableWidgetItem* item = table->item(rows.first().row(), 0);
  return item ? item->text().toInt() : -1;
}

QString MainWindow::selectedName(QTableWidget* table) const {
  const auto rows = table->selectionModel()->selectedRows();
  if (rows.isEmpty()) return QString();
  const QTableWidgetItem* item = table->item(rows.first().row(), 1);
  return item ? item->text() : QString();
}

void MainWindow::freezeSelected() {
  const int pid = selectedPid(processTable_);
  const QString name = selectedName(processTable_);
  if (pid <= 0) {
    statusBar()->showMessage(QStringLiteral("Önce listeden bir süreç seçin."), 4000);
    return;
  }
  // the user decides; we explain what happens and how to undo it
  const auto answer = QMessageBox::question(
      this, QStringLiteral("Süreci dondur"),
      QStringLiteral("<b>%1</b> (PID %2) dondurulacak.<br><br>"
                     "• Süreç <b>kapatılmaz</b>, işlemci kullanımı durur ve güç tüketimi düşer.<br>"
                     "• Penceresi varsa siz devam ettirene kadar yanıt vermez.<br>"
                     "• Kaydedilmemiş veri kaybolmaz.<br><br>"
                     "Geri almak için: 'Dondurulan süreçler' listesinden "
                     "<b>Seçileni Devam Ettir</b>.<br><br>Devam edilsin mi?")
          .arg(name.toHtmlEscaped())
          .arg(pid),
      QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
  if (answer != QMessageBox::Yes) return;

  const ControlReply reply = client_.freeze(pid);
  if (reply.ok) {
    frozen_.insert(pid, name);
  }
  showResult(reply, QStringLiteral("Dondurma"));
  updateFrozenTable();
}

void MainWindow::resumePid(int pid) {
  if (pid <= 0) {
    statusBar()->showMessage(QStringLiteral("Önce listeden bir süreç seçin."), 4000);
    return;
  }
  const ControlReply reply = client_.resume(pid);
  if (reply.ok) {
    frozen_.remove(pid);
  }
  showResult(reply, QStringLiteral("Devam ettirme"));
  updateFrozenTable();
}

void MainWindow::lowerPrioritySelected() {
  const int pid = selectedPid(processTable_);
  if (pid <= 0) {
    statusBar()->showMessage(QStringLiteral("Önce listeden bir süreç seçin."), 4000);
    return;
  }
  showResult(client_.setPriority(pid, kLowPriorityNice), QStringLiteral("Öncelik düşürme"));
}

void MainWindow::showResult(const ControlReply& reply, const QString& action) {
  // the measured round trip is the evidence for the "<= 1000 ms" criterion
  const QString line = QStringLiteral("%1: %2  (toplam yanıt süresi: %3 ms)")
                           .arg(action, reply.message)
                           .arg(reply.elapsedMs);
  lastActionLabel_->setText(line);
  statusBar()->showMessage(line, 8000);
  if (!reply.ok) {
    QMessageBox::warning(this, QStringLiteral("İşlem yapılamadı"), reply.message);
  }
}
