#include "battery_tab.hpp"

#include <QButtonGroup>
#include <QDateTime>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QProgressBar>
#include <QPushButton>
#include <QStackedLayout>
#include <QVBoxLayout>

#include <algorithm>

#include "dbus_names.hpp"
#include "theme.hpp"

BatteryTab::BatteryTab(TrackerClient& client, QWidget* parent) : QWidget(parent), client_(client) {
  stack_ = new QStackedLayout(this);

  // page 0: no battery (desktop PC or virtual machine)
  auto* empty = new QWidget;
  auto* el = new QVBoxLayout(empty);
  el->addStretch();
  auto* emptyGauge = new BatteryGauge(QSize(160, 70));
  emptyGauge->setLevel(-1, false);
  el->addWidget(emptyGauge, 0, Qt::AlignHCenter);
  auto* emptyText = new QLabel(QStringLiteral(
      "Bu cihazda pil algılanmadı.\nMasaüstü bilgisayarlarda ve sanal makinelerde pil bilgileri gösterilemez."));
  emptyText->setAlignment(Qt::AlignCenter);
  emptyText->setObjectName(QStringLiteral("muted"));
  el->addWidget(emptyText);
  el->addStretch();
  stack_->addWidget(empty);

  // page 1: battery
  auto* page = new QWidget;
  auto* root = new QHBoxLayout(page);
  root->setContentsMargins(16, 16, 16, 12);
  root->setSpacing(14);

  auto* left = new QVBoxLayout;
  left->setSpacing(12);
  QFrame* hero = makePanel();
  auto* heroRow = new QHBoxLayout;
  heroRow->setSpacing(24);
  gauge_ = new BatteryGauge(QSize(230, 92));
  heroRow->addWidget(gauge_);
  auto* heroText = new QVBoxLayout;
  heroText->setSpacing(3);
  percent_ = new QLabel(QStringLiteral("–"));
  percent_->setObjectName(QStringLiteral("hugeValue"));
  status_ = new QLabel;
  status_->setObjectName(QStringLiteral("good"));
  remaining_ = new QLabel;
  since_ = new QLabel;
  since_->setObjectName(QStringLiteral("muted"));
  heroText->addWidget(percent_);
  heroText->addWidget(status_);
  heroText->addWidget(remaining_);
  heroText->addWidget(since_);
  heroRow->addLayout(heroText);
  heroRow->addStretch();
  static_cast<QVBoxLayout*>(hero->layout())->addLayout(heroRow);
  left->addWidget(hero);

  QFrame* chartPanel = makePanel(QStringLiteral("Pil seviyesi · prizden çıkarıldığından beri"));
  levelChart_ = new LineChart;
  levelChart_->setTone(LineChart::Tone::Green);
  chartPanel->layout()->addWidget(levelChart_);
  left->addWidget(chartPanel, 1);

  QFrame* health = makePanel();
  auto* hl = new QHBoxLayout;
  auto* hTitle = new QVBoxLayout;
  auto* ht = new QLabel(QStringLiteral("Batarya sağlığı (SOH)"));
  ht->setObjectName(QStringLiteral("cardTitle"));
  healthValue_ = new QLabel(QStringLiteral("–"));
  healthValue_->setObjectName(QStringLiteral("bigValue"));
  hTitle->addWidget(ht);
  hTitle->addWidget(healthValue_);
  hl->addLayout(hTitle);
  auto* hRight = new QVBoxLayout;
  healthBar_ = new QProgressBar;
  healthBar_->setRange(0, 100);
  healthBar_->setTextVisible(false);
  healthText_ = new QLabel;
  healthText_->setObjectName(QStringLiteral("muted"));
  healthText_->setWordWrap(true);
  hRight->addWidget(healthBar_);
  hRight->addWidget(healthText_);
  hl->addLayout(hRight, 1);
  static_cast<QVBoxLayout*>(health->layout())->addLayout(hl);
  left->addWidget(health);
  root->addLayout(left, 5);

  // right: battery usage per application (like Android)
  QFrame* usage = makePanel();
  auto* ul = static_cast<QVBoxLayout*>(usage->layout());
  auto* uHeader = new QHBoxLayout;
  auto* uTitle = new QLabel(QStringLiteral("Pil kullanımı"));
  uTitle->setObjectName(QStringLiteral("section"));
  uHeader->addWidget(uTitle);
  uHeader->addStretch();
  auto* seg = new QFrame;
  seg->setObjectName(QStringLiteral("segmentBar"));
  auto* segL = new QHBoxLayout(seg);
  segL->setContentsMargins(2, 2, 2, 2);
  segL->setSpacing(2);
  usageRange_ = new QButtonGroup(this);
  const QStringList names = {QStringLiteral("Son şarjdan beri"), QStringLiteral("Son 24 saat")};
  for (int i = 0; i < names.size(); ++i) {
    auto* b = new QPushButton(names.at(i));
    b->setObjectName(QStringLiteral("segment"));
    b->setCheckable(true);
    usageRange_->addButton(b, i);
    segL->addWidget(b);
  }
  usageRange_->button(0)->setChecked(true);
  uHeader->addWidget(seg);
  ul->addLayout(uHeader);
  usageNote_ = new QLabel;
  usageNote_->setObjectName(QStringLiteral("muted"));
  usageNote_->setWordWrap(true);
  ul->addWidget(usageNote_);
  usageList_ = new BarList;
  usageList_->setEmptyText(QStringLiteral("Bu aralıkta kayıt yok"));
  ul->addWidget(usageList_);
  ul->addStretch();
  auto* note = new QLabel(QStringLiteral(
      "Yalnızca işlemcinin (CPU paketi) harcadığı enerji ölçülür; ekran ve diğer donanım dahil değildir."));
  note->setObjectName(QStringLiteral("hint"));
  note->setWordWrap(true);
  ul->addWidget(note);
  root->addWidget(usage, 4);
  stack_->addWidget(page);

  connect(usageRange_, &QButtonGroup::idClicked, this, [this](int) { refreshHistory(); });
}

void BatteryTab::setSnapshot(const Snapshot& snap) {
  const bool present = snap.batteryPercent >= 0;
  stack_->setCurrentIndex(present ? 1 : 0);
  if (!present) return;
  onBattery_ = snap.onBattery;
  percentNow_ = snap.batteryPercent;
  gauge_->setLevel(snap.batteryPercent, true);
  percent_->setText(formatPercent(snap.batteryPercent));
  status_->setText(snap.onBattery ? QStringLiteral("Pilde") + (snap.batteryWatts >= 0
                                                                   ? QStringLiteral(" · deşarj ") + formatWatts(snap.batteryWatts)
                                                                   : QString())
                                  : (snap.batteryStatus == QLatin1String("Charging")
                                         ? QStringLiteral("Şarj oluyor")
                                         : QStringLiteral("Prizde")));

  if (snap.batteryHealth >= 0) {
    healthValue_->setText(formatPercent(snap.batteryHealth));
    healthBar_->setValue(static_cast<int>(snap.batteryHealth + 0.5));
  } else {
    healthValue_->setText(QStringLiteral("–"));
    healthBar_->setValue(0);
  }
}

void BatteryTab::refreshHistory() {
  if (stack_->currentIndex() == 0) return;

  const auto details = client_.batteryDetails();
  if (details) {
    remaining_->setText(onBattery_ && details->remainingHours >= 0
                            ? QStringLiteral("Tahmini kalan süre: <b>%1</b>").arg(formatHours(details->remainingHours))
                            : QString());
    if (details->energyFullWh > 0 && details->energyDesignWh > 0) {
      const double h = 100.0 * details->energyFullWh / details->energyDesignWh;
      healthText_->setText(QStringLiteral("Tam kapasite %1 Wh · fabrika değeri %2 Wh · %3")
                               .arg(QString::number(details->energyFullWh, 'f', 1).replace('.', ','),
                                    QString::number(details->energyDesignWh, 'f', 1).replace('.', ','),
                                    h >= 80 ? QStringLiteral("iyi durumda")
                                    : h >= 60 ? QStringLiteral("bir miktar yıpranmış")
                                              : QStringLiteral("ciddi şekilde yıpranmış")));
    }
  }

  // level chart since unplugging + predicted end of the battery
  const auto session = client_.sessionInfo();
  if (session && session->exists && session->isOpen) {
    since_->setText(QStringLiteral("%1'te prizden çıkarıldı (%2)")
                        .arg(QDateTime::fromSecsSinceEpoch(session->startTime).toString(QStringLiteral("HH:mm")),
                             formatPercent(session->startPercent)));
  } else {
    since_->setText(QStringLiteral("Grafik son 6 saati gösteriyor"));
  }
  if (const auto levels = client_.batteryHistory()) {
    QList<QPointF> pts;
    for (const auto& p : *levels) pts.append(QPointF(p.time, p.percent));
    levelChart_->setData(pts, QStringLiteral("%"), 100.0);
    if (onBattery_ && details && details->remainingHours > 0 && !pts.isEmpty()) {
      levelChart_->setPrediction(QPointF(pts.last().x() + details->remainingHours * 3600.0, 0.0));
    } else {
      levelChart_->setPrediction(std::nullopt);
    }
  }

  // per-app battery usage
  const bool sinceUnplug = usageRange_->checkedId() == 0;
  const auto usage = client_.appUsage(QString::fromLatin1(
      sinceUnplug ? powertracker::dbus::kRangeSession : powertracker::dbus::kRangeBattery24h));
  if (usage) {
    double total = 0.0;
    for (const auto& u : *usage) total += u.energyJoules;
    usageNote_->setText(total > 0 ? QStringLiteral("Bu aralıkta işlemcinin harcadığı %1 enerjinin uygulamalara dağılımı")
                                        .arg(formatEnergy(total))
                                  : QString());
    const double top = usage->isEmpty() ? 1.0 : std::max(1e-9, usage->first().energyJoules);
    QList<BarList::Row> rows;
    double other = 0.0;
    for (int i = 0; i < usage->size(); ++i) {
      const auto& u = usage->at(i);
      if (i >= 7) {
        other += u.energyJoules;
        continue;
      }
      rows.append(BarList::Row{u.name, formatPercent(total > 0 ? 100.0 * u.energyJoules / total : 0.0),
                               u.energyJoules / top, theme::seriesColor(i),
                               formatEnergy(u.energyJoules) + QStringLiteral(" · ") +
                                   formatDuration(u.activeSeconds) + QStringLiteral(" aktif")});
    }
    if (other > 0) {
      rows.append(BarList::Row{QStringLiteral("Diğer (%1)").arg(usage->size() - 7),
                               formatPercent(100.0 * other / total), other / top, theme::seriesColor(7),
                               formatEnergy(other)});
    }
    usageList_->setRows(rows);
  }
}
