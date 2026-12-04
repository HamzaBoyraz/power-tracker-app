#include "apps_tab.hpp"

#include <pwd.h>

#include <QButtonGroup>
#include <QDateTime>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QHash>
#include <QHeaderView>
#include <QLabel>
#include <QListWidget>
#include <QMenu>
#include <QPushButton>
#include <QSet>
#include <QTableWidget>
#include <QVBoxLayout>

#include <algorithm>

#include "dbus_names.hpp"
#include "process_actions.hpp"
#include "theme.hpp"
#include "widgets.hpp"

namespace {

enum Column { kApp, kProcs, kShare, kValue, kPolicy, kColumns };

const char* const kPolicyNames[] = {"Sınırsız", "Optimize", "Kısıtlı"};

QString policyText(int level) { return QString::fromUtf8(kPolicyNames[std::clamp(level, 0, 2)]); }

QColor policyColor(int level) {
  const auto& pal = theme::current();
  if (level == 1) return pal.chipBlueText;
  if (level == 2) return pal.chipPurpleText;
  return pal.muted;
}

const char* const kRangeKeys[] = {"", powertracker::dbus::kRange24h,
                                  powertracker::dbus::kRangeSession,
                                  powertracker::dbus::kRangeWeek};

QFrame* makeStat(const QString& title, QLabel*& value, QLabel** titleOut = nullptr) {
  auto* frame = new QFrame;
  frame->setObjectName(QStringLiteral("stat"));
  auto* l = new QVBoxLayout(frame);
  l->setContentsMargins(10, 7, 10, 8);
  l->setSpacing(1);
  auto* t = new QLabel(title);
  t->setObjectName(QStringLiteral("cardTitle"));
  value = new QLabel(QStringLiteral("–"));
  QFont f = value->font();
  f.setBold(true);
  f.setPointSizeF(f.pointSizeF() * 1.25);
  value->setFont(f);
  l->addWidget(t);
  l->addWidget(value);
  if (titleOut) *titleOut = t;
  return frame;
}

}  // namespace

AppsTab::AppsTab(TrackerClient& client, ProcessActions& actions, QWidget* parent)
    : QWidget(parent), client_(client), actions_(actions) {
  auto* root = new QVBoxLayout(this);
  root->setContentsMargins(16, 14, 16, 12);
  root->setSpacing(12);

  // range selector (segmented control)
  auto* top = new QHBoxLayout;
  auto* segBar = new QFrame;
  segBar->setObjectName(QStringLiteral("segmentBar"));
  auto* segLayout = new QHBoxLayout(segBar);
  segLayout->setContentsMargins(3, 3, 3, 3);
  segLayout->setSpacing(2);
  rangeGroup_ = new QButtonGroup(this);
  const QStringList labels = {QStringLiteral("Şimdi"), QStringLiteral("Son 24 saat"),
                              QStringLiteral("Son şarjdan beri"), QStringLiteral("Son 7 gün")};
  for (int i = 0; i < labels.size(); ++i) {
    auto* b = new QPushButton(labels.at(i));
    b->setObjectName(QStringLiteral("segment"));
    b->setCheckable(true);
    b->setCursor(Qt::PointingHandCursor);
    rangeGroup_->addButton(b, i);
    segLayout->addWidget(b);
  }
  rangeGroup_->button(range_)->setChecked(true);
  rangeNote_ = new QLabel;
  rangeNote_->setObjectName(QStringLiteral("muted"));
  top->addWidget(segBar);
  top->addWidget(rangeNote_);
  top->addStretch();
  root->addLayout(top);

  auto* body = new QHBoxLayout;
  body->setSpacing(12);

  // left: application table
  table_ = new QTableWidget(0, kColumns);
  table_->setHorizontalHeaderLabels({QStringLiteral("Uygulama"), QStringLiteral("Süreç"),
                                     QStringLiteral("Pay"), QStringLiteral("Enerji"),
                                     QStringLiteral("Pil kuralı")});
  table_->verticalHeader()->setVisible(false);
  table_->setEditTriggers(QAbstractItemView::NoEditTriggers);
  table_->setSelectionBehavior(QAbstractItemView::SelectRows);
  table_->setSelectionMode(QAbstractItemView::SingleSelection);
  table_->setShowGrid(false);
  table_->setAlternatingRowColors(true);
  table_->setContextMenuPolicy(Qt::CustomContextMenu);
  table_->setItemDelegateForColumn(kShare, new ShareBarDelegate(table_));
  table_->horizontalHeader()->setSectionResizeMode(kApp, QHeaderView::Stretch);
  table_->horizontalHeader()->setSectionResizeMode(kProcs, QHeaderView::ResizeToContents);
  table_->horizontalHeader()->setSectionResizeMode(kShare, QHeaderView::Stretch);
  table_->horizontalHeader()->setSectionResizeMode(kValue, QHeaderView::ResizeToContents);
  table_->horizontalHeader()->setSectionResizeMode(kPolicy, QHeaderView::ResizeToContents);
  table_->setIconSize(QSize(20, 20));
  body->addWidget(table_, 5);

  // right: details of the selected application
  QFrame* detail = makePanel();
  auto* dl = static_cast<QVBoxLayout*>(detail->layout());
  dl->setSpacing(10);
  detailTitle_ = new QLabel(QStringLiteral("Bir uygulama seçin"));
  detailTitle_->setObjectName(QStringLiteral("bigValue"));
  detailSub_ = new QLabel;
  detailSub_->setObjectName(QStringLiteral("muted"));
  detailSub_->setWordWrap(true);
  dl->addWidget(detailTitle_);
  dl->addWidget(detailSub_);

  auto* stats = new QGridLayout;
  stats->setSpacing(8);
  stats->addWidget(makeStat(QStringLiteral("Şu an"), statNow_), 0, 0);
  stats->addWidget(makeStat(QStringLiteral("Seçili aralık"), statRange_, &statRangeTitle_), 0, 1);
  stats->addWidget(makeStat(QStringLiteral("Toplamdaki payı"), statShare_), 0, 2);
  dl->addLayout(stats);

  auto* histTitle = new QLabel(QStringLiteral("Saatlik tüketim · son 24 saat"));
  histTitle->setObjectName(QStringLiteral("section"));
  dl->addWidget(histTitle);
  histogram_ = new HourHistogram;
  histogram_->setCompact(true);
  histogram_->setMinimumHeight(80);
  dl->addWidget(histogram_);

  auto* procTitle = new QLabel(QStringLiteral("Bu uygulamanın süreçleri"));
  procTitle->setObjectName(QStringLiteral("section"));
  dl->addWidget(procTitle);
  procList_ = new QListWidget;
  procList_->setSelectionMode(QAbstractItemView::NoSelection);
  procList_->setMinimumHeight(90);
  dl->addWidget(procList_, 1);

  auto* policyTitle = new QLabel(QStringLiteral("Pil kullanımı kısıtlaması"));
  policyTitle->setObjectName(QStringLiteral("section"));
  dl->addWidget(policyTitle);
  auto* policyBar = new QFrame;
  policyBar->setObjectName(QStringLiteral("segmentBar"));
  auto* pbl = new QHBoxLayout(policyBar);
  pbl->setContentsMargins(3, 3, 3, 3);
  pbl->setSpacing(2);
  policyGroup_ = new QButtonGroup(this);
  for (int i = 0; i < 3; ++i) {
    auto* b = new QPushButton(policyText(i));
    b->setObjectName(QStringLiteral("segment"));
    b->setCheckable(true);
    b->setCursor(Qt::PointingHandCursor);
    policyGroup_->addButton(b, i);
    pbl->addWidget(b, 1);
  }
  dl->addWidget(policyBar);
  policyNote_ = new QLabel;
  policyNote_->setObjectName(QStringLiteral("muted"));
  policyNote_->setWordWrap(true);
  dl->addWidget(policyNote_);

  auto* hint = new QLabel(QStringLiteral(
      "Sağ tık: uygulamanın tüm süreçlerini dondur, devam ettir, önceliğini düşür veya pil kuralını değiştir."));
  hint->setObjectName(QStringLiteral("hint"));
  hint->setWordWrap(true);
  dl->addWidget(hint);
  body->addWidget(detail, 4);
  root->addLayout(body, 1);

  connect(policyGroup_, &QButtonGroup::idClicked, this, [this](int level) {
    if (!selected_.isEmpty()) setPolicy(selected_, level);
  });
  connect(rangeGroup_, &QButtonGroup::idClicked, this, [this](int id) {
    range_ = id;
    refreshHistory();
  });
  connect(table_, &QTableWidget::itemSelectionChanged, this, [this] {
    const auto rows = table_->selectionModel()->selectedRows();
    if (rows.isEmpty()) return;
    const QTableWidgetItem* item = table_->item(rows.first().row(), kApp);
    if (item && item->text() != selected_) {
      selected_ = item->text();
      updateDetail();
    }
  });
  connect(table_, &QTableWidget::customContextMenuRequested, this,
          [this](const QPoint& pos) { showContextMenu(pos); });
  theme::onChanged([this] { rebuildTable(); });
}

void AppsTab::setProcesses(const QList<ProcessInfo>& processes) {
  processes_ = processes;
  if (menuOpen_ || !isVisible()) return;
  if (isNow()) rebuildTable();
  updateDetail();
}

void AppsTab::refreshHistory() {
  static const char* const notes[] = {
      "Anlık güç, 2 saniyede bir yenilenir", "Son 24 saatte harcanan enerji",
      "", "Bugün dahil son 7 günün enerjisi"};
  if (range_ == 2) {
    const auto info = client_.sessionInfo();
    if (info && info->exists) {
      const QString start = QDateTime::fromSecsSinceEpoch(info->startTime).toString(QStringLiteral("dd.MM HH:mm"));
      rangeNote_->setText(info->isOpen ? QStringLiteral("Cihaz %1'te prizden çıkarıldı").arg(start)
                                       : QStringLiteral("Son pil oturumu %1'te başladı (şu an şarjda)").arg(start));
    } else {
      rangeNote_->setText(QStringLiteral("Henüz pil oturumu yok: cihaz hiç prizden çıkarılmadı"));
    }
  } else {
    rangeNote_->setText(QString::fromUtf8(notes[range_]));
  }
  if (!isNow()) {
    const auto usage = client_.appUsage(QString::fromLatin1(kRangeKeys[range_]));
    if (usage) usage_ = *usage;
  }
  loadPolicies();
  statRangeTitle_->setText(isNow() ? QStringLiteral("Seçili aralık (anlık)") : QStringLiteral("Seçili aralık"));
  histogramApp_.clear();  // force a histogram reload
  rebuildTable();
  updateDetail();
}

QList<int> AppsTab::pidsOf(const QString& app) const {
  QList<int> pids;
  for (const auto& p : processes_) {
    if (p.app == app) pids.append(p.pid);
  }
  return pids;
}

void AppsTab::rebuildTable() {
  // count running processes and current power per application
  QHash<QString, AppRow> rows;
  for (const auto& p : processes_) {
    AppRow& r = rows[p.app];
    r.name = p.app;
    r.processCount += 1;
    r.watts += p.watts;
  }
  QList<AppRow> list;
  if (isNow()) {
    for (auto& r : rows) {
      r.value = r.watts;
      if (r.value > 0.0) list.append(r);  // only apps that use the CPU now
    }
  } else {
    for (const auto& u : usage_) {
      AppRow r = rows.value(u.name);
      r.name = u.name;
      r.value = u.energyJoules;
      r.seconds = u.activeSeconds;
      list.append(r);
    }
  }
  std::sort(list.begin(), list.end(), [](const AppRow& a, const AppRow& b) { return a.value > b.value; });

  double total = 0.0;
  for (const auto& r : list) total += r.value;

  table_->horizontalHeaderItem(kValue)->setText(isNow() ? QStringLiteral("Güç") : QStringLiteral("Enerji"));
  table_->setUpdatesEnabled(false);
  table_->setRowCount(list.size());
  int selectRow = -1;
  for (int i = 0; i < list.size(); ++i) {
    const AppRow& r = list.at(i);
    const QColor color = theme::seriesColor(std::min(i, 7));
    auto* name = new QTableWidgetItem(letterIcon(r.name, color), r.name);
    table_->setItem(i, kApp, name);
    auto* procs = new QTableWidgetItem(r.processCount > 0 ? QString::number(r.processCount)
                                                          : QStringLiteral("–"));
    procs->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
    procs->setForeground(theme::current().muted);
    table_->setItem(i, kProcs, procs);
    const double share = total > 0.0 ? r.value / total : 0.0;
    auto* shareItem = new QTableWidgetItem(formatPercent(share * 100.0));
    shareItem->setData(Qt::UserRole, share / std::max(1e-9, list.first().value / total));  // longest bar = top app
    shareItem->setData(Qt::UserRole + 1, color);
    table_->setItem(i, kShare, shareItem);
    auto* value = new QTableWidgetItem(isNow() ? formatWatts(r.value) : formatEnergy(r.value));
    value->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
    table_->setItem(i, kValue, value);
    const int level = policyOf(r.name);
    auto* policy = new QTableWidgetItem(policyText(level));
    policy->setForeground(policyColor(level));
    if (level > 0) {
      QFont f = policy->font();
      f.setBold(true);
      policy->setFont(f);
    }
    table_->setItem(i, kPolicy, policy);
    if (r.name == selected_) selectRow = i;
  }
  if (selectRow >= 0) {
    table_->selectRow(selectRow);
  } else if (!list.isEmpty() && selected_.isEmpty()) {
    table_->selectRow(0);
  }
  table_->setUpdatesEnabled(true);
}

void AppsTab::selectApp(const QString& app) {
  selected_ = app;
  rebuildTable();
  updateDetail();
}

void AppsTab::updateDetail() {
  if (selected_.isEmpty()) return;
  QList<ProcessInfo> procs;
  double watts = 0.0;
  for (const auto& p : processes_) {
    if (p.app == selected_) {
      procs.append(p);
      watts += p.watts;
    }
  }
  std::sort(procs.begin(), procs.end(), [](const ProcessInfo& a, const ProcessInfo& b) { return a.watts > b.watts; });

  detailTitle_->setText(selected_);
  if (procs.isEmpty()) {
    detailSub_->setText(QStringLiteral("Şu an çalışmıyor"));
  } else {
    // the root is the process whose parent is not part of the same app
    QSet<int> pids;
    for (const auto& p : procs) pids.insert(p.pid);
    int rootPid = procs.first().pid;
    uint uid = procs.first().uid;
    for (const auto& p : procs) {
      if (!pids.contains(p.ppid)) {
        rootPid = p.pid;
        uid = p.uid;
        break;
      }
    }
    const passwd* pw = getpwuid(uid);
    detailSub_->setText(QStringLiteral("Kök süreç PID %1 · %2 süreç · kullanıcı: %3")
                            .arg(rootPid)
                            .arg(procs.size())
                            .arg(pw ? QString::fromLocal8Bit(pw->pw_name) : QString::number(uid)));
  }
  statNow_->setText(formatWatts(watts));

  // range value and share from the table data
  double total = 0.0, mine = 0.0;
  if (isNow()) {
    for (const auto& p : processes_) total += p.watts;
    mine = watts;
    statRange_->setText(formatWatts(watts));
  } else {
    for (const auto& u : usage_) {
      total += u.energyJoules;
      if (u.name == selected_) mine = u.energyJoules;
    }
    statRange_->setText(formatEnergy(mine));
  }
  statShare_->setText(total > 0.0 ? formatPercent(100.0 * mine / total) : QStringLiteral("–"));

  // histogram only reloads when another app is selected (or on refreshHistory)
  if (histogramApp_ != selected_) {
    histogramApp_ = selected_;
    QList<HourHistogram::Bar> bars;
    if (const auto buckets = client_.hourlyEnergy(selected_)) {
      for (const auto& b : *buckets) bars.append(HourHistogram::Bar{b.hourStart, b.acJoules, b.batteryJoules});
    }
    histogram_->setBars(bars);
  }

  // restriction buttons show the rule of the selected app
  const int level = policyOf(selected_);
  if (auto* b = policyGroup_->button(level)) b->setChecked(true);
  static const char* const notes[] = {
      "Hiçbir müdahale yapılmaz.",
      "Cihaz pille çalışırken uygulamanın tüm süreçleri düşük öncelikle (nice 10) çalışır; "
      "prize takılınca eski haline döner.",
      "Cihaz pille çalışırken en düşük öncelik (nice 19) ve en fazla tek çekirdeğin %25'i "
      "kadar işlemci; prize takılınca kaldırılır."};
  QString note = QString::fromUtf8(notes[level]);
  if (level == 2 && !cpuLimitSupported_) {
    note += QStringLiteral(" (Bu sistemde CPU sınırı kullanılamıyor; yalnızca öncelik düşürülür.)");
  }
  policyNote_->setText(note);

  procList_->clear();
  for (const auto& p : procs) {
    procList_->addItem(QStringLiteral("%1 · %2   —   %3%4")
                           .arg(p.pid)
                           .arg(p.name, formatWatts(p.watts),
                                (p.state == QChar('T') || p.state == QChar('t'))
                                    ? QStringLiteral("  (donduruldu)")
                                    : QString()));
  }
}

void AppsTab::showContextMenu(const QPoint& pos) {
  const QTableWidgetItem* item = table_->itemAt(pos);
  if (item == nullptr) return;
  const QString app = table_->item(item->row(), kApp)->text();
  const QList<int> pids = pidsOf(app);
  bool anyStopped = false, anyRunning = false;
  for (const auto& p : processes_) {
    if (p.app != app) continue;
    if (p.state == QChar('T') || p.state == QChar('t')) anyStopped = true;
    else anyRunning = true;
  }
  const QString label = QStringLiteral("%1 (%2 süreç)").arg(app).arg(pids.size());

  QMenu menu(this);
  QAction* title = menu.addAction(label);
  title->setEnabled(false);
  menu.addSeparator();
  if (pids.isEmpty()) {
    QAction* none = menu.addAction(QStringLiteral("Uygulama şu an çalışmıyor"));
    none->setEnabled(false);
  } else {
    actions_.addToMenu(&menu, pids, label, anyStopped, anyRunning);
  }
  menu.addSeparator();
  QMenu* policyMenu = menu.addMenu(QStringLiteral("Pil kısıtlaması"));
  const int current = policyOf(app);
  for (int level = 0; level < 3; ++level) {
    QAction* a = policyMenu->addAction(policyText(level));
    a->setCheckable(true);
    a->setChecked(level == current);
    connect(a, &QAction::triggered, this, [this, app, level] { setPolicy(app, level); });
  }
  menuOpen_ = true;
  menu.exec(table_->viewport()->mapToGlobal(pos));
  menuOpen_ = false;
}

void AppsTab::loadPolicies() {
  if (const auto p = client_.appPolicies()) {
    policies_ = p->levels;
    cpuLimitSupported_ = p->cpuLimitSupported;
  }
}

void AppsTab::setPolicy(const QString& app, int level) {
  const ControlReply reply = client_.setAppPolicy(app, level);
  if (reply.ok) {
    if (level == 0) policies_.remove(app);
    else policies_.insert(app, level);
  }
  if (report_) report_(reply.message);
  rebuildTable();
  updateDetail();
}
