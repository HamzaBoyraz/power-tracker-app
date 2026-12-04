#include "overview_tab.hpp"

#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QVBoxLayout>

#include <algorithm>

#include "dbus_names.hpp"
#include "theme.hpp"

namespace {

// legend chip: small colored square + text
QWidget* legend(const QString& text, std::function<QColor()> color) {
  auto* w = new QWidget;
  auto* l = new QHBoxLayout(w);
  l->setContentsMargins(0, 0, 0, 0);
  l->setSpacing(5);
  auto* sw = new QLabel;
  sw->setFixedSize(10, 10);
  auto paint = [sw, color] {
    sw->setStyleSheet(QStringLiteral("background:%1;border-radius:2px;").arg(color().name()));
  };
  paint();
  theme::onChanged(paint);
  auto* t = new QLabel(text);
  t->setObjectName(QStringLiteral("muted"));
  l->addWidget(sw);
  l->addWidget(t);
  return w;
}

}  // namespace

OverviewTab::OverviewTab(TrackerClient& client, QWidget* parent) : QWidget(parent), client_(client) {
  auto* root = new QVBoxLayout(this);
  root->setContentsMargins(16, 16, 16, 12);
  root->setSpacing(12);

  // summary cards
  auto* cards = new QGridLayout;
  cards->setSpacing(12);
  power_ = makeCard(QStringLiteral("Anlık CPU gücü"));
  cpu_ = makeCard(QStringLiteral("CPU kullanımı"));
  battery_ = makeCard(QStringLiteral("Pil"));
  remaining_ = makeCard(QStringLiteral("Tahmini kalan süre"));

  // the battery card shows a gauge instead of the plain value label
  battery_.value->hide();
  auto* batRow = new QHBoxLayout;
  gauge_ = new BatteryGauge(QSize(64, 28));
  batteryValue_ = new QLabel(QStringLiteral("–"));
  batteryValue_->setObjectName(QStringLiteral("cardValue"));
  batRow->addWidget(gauge_);
  batRow->addWidget(batteryValue_);
  batRow->addStretch();
  static_cast<QVBoxLayout*>(battery_.frame->layout())->insertLayout(1, batRow);

  cards->addWidget(power_.frame, 0, 0);
  cards->addWidget(cpu_.frame, 0, 1);
  cards->addWidget(battery_.frame, 0, 2);
  cards->addWidget(remaining_.frame, 0, 3);
  root->addLayout(cards);

  // live power chart + top consumers
  auto* middle = new QHBoxLayout;
  middle->setSpacing(12);
  QFrame* chartPanel = makePanel(QStringLiteral("Güç · son 10 dakika"));
  powerChart_ = new LineChart;
  chartPanel->layout()->addWidget(powerChart_);
  middle->addWidget(chartPanel, 3);

  QFrame* topPanel = makePanel(QStringLiteral("En çok tüketenler · son 24 saat"));
  topApps_ = new BarList;
  topApps_->setEmptyText(QStringLiteral("Henüz kayıt yok"));
  topPanel->layout()->addWidget(topApps_);
  static_cast<QVBoxLayout*>(topPanel->layout())->addStretch();
  middle->addWidget(topPanel, 2);
  root->addLayout(middle, 3);

  // hourly histogram
  QFrame* histPanel = makePanel();
  auto* histHeader = new QHBoxLayout;
  auto* histTitle = new QLabel(QStringLiteral("Saatlik enerji tüketimi · son 24 saat"));
  histTitle->setObjectName(QStringLiteral("section"));
  histHeader->addWidget(histTitle);
  histHeader->addStretch();
  histHeader->addWidget(legend(QStringLiteral("Prizde"), [] { return theme::current().histAc; }));
  histHeader->addWidget(legend(QStringLiteral("Pilde"), [] { return theme::current().histBattery; }));
  histTotal_ = new QLabel;
  histTotal_->setObjectName(QStringLiteral("muted"));
  histHeader->addWidget(histTotal_);
  static_cast<QVBoxLayout*>(histPanel->layout())->addLayout(histHeader);
  histogram_ = new HourHistogram;
  histPanel->layout()->addWidget(histogram_);
  root->addWidget(histPanel, 3);
}

void OverviewTab::setSnapshot(const Snapshot& snap, const QList<ProcessInfo>& processes) {
  power_.value->setText(formatWatts(snap.totalWatts));
  power_.note->setText(snap.source == QLatin1String("RAPL") ? QStringLiteral("RAPL donanım sayacı")
                                                            : QStringLiteral("Tahmin modeli"));
  cpu_.value->setText(formatPercent(snap.cpuPercent));
  cpu_.note->setText(QStringLiteral("%1 süreç").arg(processes.size()));

  const bool hasBattery = snap.batteryPercent >= 0;
  gauge_->setLevel(snap.batteryPercent, hasBattery);
  batteryValue_->setText(hasBattery ? formatPercent(snap.batteryPercent) : QStringLiteral("Yok"));
  battery_.note->setText(!hasBattery ? QStringLiteral("Pil algılanmadı")
                         : snap.onBattery ? QStringLiteral("Pilde") + (snap.batteryWatts >= 0
                                                                           ? QStringLiteral(" · deşarj ") + formatWatts(snap.batteryWatts)
                                                                           : QString())
                                          : QStringLiteral("Prizde"));

  // the live chart reads the daemon's 10-minute history
  if (const auto history = client_.powerHistory()) {
    QList<QPointF> pts;
    pts.reserve(history->size());
    for (const auto& p : *history) pts.append(QPointF(p.time, p.cpuWatts));
    powerChart_->setData(pts, QStringLiteral("W"));
    double sum = 0.0;
    for (const auto& p : *history) sum += p.cpuWatts;
    if (!history->isEmpty()) {
      power_.note->setText(power_.note->text() + QStringLiteral(" · 10 dk ort. ") +
                           formatWatts(sum / history->size()));
    }
  }

  if (!hasBattery) {
    remaining_.value->setText(QStringLiteral("–"));
    remaining_.note->setText(QStringLiteral("Pil yok"));
  } else if (!snap.onBattery) {
    remaining_.value->setText(QStringLiteral("Şarjda"));
    remaining_.note->setText(QStringLiteral("Prize takılı"));
  } else if (const auto d = client_.batteryDetails()) {
    remaining_.value->setText(formatHours(d->remainingHours));
    remaining_.note->setText(d->remainingHours >= 0 ? QStringLiteral("Son 10 dakikanın ortalamasına göre")
                                                    : QStringLiteral("Hesaplanıyor..."));
  }
}

void OverviewTab::refreshHistory() {
  if (const auto usage = client_.appUsage(QString::fromLatin1(powertracker::dbus::kRange24h))) {
    double total = 0.0;
    for (const auto& u : *usage) total += u.energyJoules;
    const double top = usage->isEmpty() ? 1.0 : std::max(1e-9, usage->first().energyJoules);
    QList<BarList::Row> rows;
    for (int i = 0; i < std::min<int>(5, usage->size()); ++i) {
      const auto& u = usage->at(i);
      rows.append(BarList::Row{u.name,
                   formatEnergy(u.energyJoules) + QStringLiteral(" · ") +
                       formatPercent(total > 0 ? 100.0 * u.energyJoules / total : 0.0),
                   u.energyJoules / top, theme::seriesColor(i), QString()});
    }
    topApps_->setRows(rows);
  }
  if (const auto buckets = client_.hourlyEnergy(QString())) {
    QList<HourHistogram::Bar> bars;
    double total = 0.0;
    for (const auto& b : *buckets) {
      bars.append(HourHistogram::Bar{b.hourStart, b.acJoules, b.batteryJoules});
      total += b.acJoules + b.batteryJoules;
    }
    histogram_->setBars(bars);
    histTotal_->setText(QStringLiteral("Toplam ") + formatEnergy(total));
  }
}
