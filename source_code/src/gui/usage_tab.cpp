#include "usage_tab.hpp"

#include <QDateTime>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QIcon>
#include <QLabel>
#include <QPixmap>
#include <QTableWidget>
#include <QVBoxLayout>

#include "dbus_names.hpp"
#include "pie_chart.hpp"
#include "theme.hpp"
#include "tracker_client.hpp"

namespace {

constexpr int kMaxSlices = 7;  // the rest is merged into "Diğer"

QString formatEnergy(double joules) {
  // 1 Wh = 3600 J; Wh is easier to relate to battery capacity (e.g. 50 Wh)
  const double wh = joules / 3600.0;
  if (wh >= 1.0) return QString::number(wh, 'f', 2) + QStringLiteral(" Wh");
  return QString::number(wh * 1000.0, 'f', 1) + QStringLiteral(" mWh");
}

QString formatDuration(double seconds) {
  const qint64 s = static_cast<qint64>(seconds);
  if (s >= 3600) return QStringLiteral("%1 sa %2 dk").arg(s / 3600).arg((s % 3600) / 60);
  if (s >= 60) return QStringLiteral("%1 dk %2 sn").arg(s / 60).arg(s % 60);
  return QStringLiteral("%1 sn").arg(s);
}

QTableWidgetItem* makeItem(const QString& text, Qt::Alignment align = Qt::AlignLeft) {
  auto* item = new QTableWidgetItem(text);
  item->setTextAlignment(align | Qt::AlignVCenter);
  return item;
}

QIcon colorSwatch(const QColor& color) {
  QPixmap pix(12, 12);
  pix.fill(color);
  return QIcon(pix);
}

}  // namespace

UsageTab::UsageTab(TrackerClient& client, const QString& range, const QString& description,
                   QWidget* parent)
    : QWidget(parent), client_(client), range_(range) {
  auto* root = new QVBoxLayout(this);
  root->setContentsMargins(16, 16, 16, 16);
  root->setSpacing(12);

  infoLabel_ = new QLabel(description);
  infoLabel_->setObjectName(QStringLiteral("subtitle"));
  infoLabel_->setWordWrap(true);
  root->addWidget(infoLabel_);

  auto* row = new QHBoxLayout;
  row->setSpacing(16);
  chart_ = new PieChart;
  row->addWidget(chart_, 2);

  table_ = new QTableWidget(0, 4);
  table_->setHorizontalHeaderLabels(
      {QStringLiteral("Uygulama"), QStringLiteral("Enerji"), QStringLiteral("Pay"),
       QStringLiteral("Aktif süre")});
  table_->verticalHeader()->setVisible(false);
  table_->setEditTriggers(QAbstractItemView::NoEditTriggers);
  table_->setSelectionMode(QAbstractItemView::NoSelection);
  table_->setAlternatingRowColors(true);
  table_->setShowGrid(false);
  table_->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
  for (int c = 1; c < 4; ++c) {
    table_->horizontalHeader()->setSectionResizeMode(c, QHeaderView::ResizeToContents);
  }
  row->addWidget(table_, 3);
  root->addLayout(row, 1);

  auto* hint = new QLabel(QStringLiteral(
      "Aynı ada sahip süreçler (ör. bir tarayıcının alt süreçleri) tek uygulama olarak "
      "toplanır. Enerji, işlemcinin harcadığı gücün süreçlerin CPU kullanım payına göre "
      "paylaştırılmasıyla hesaplanır."));
  hint->setObjectName(QStringLiteral("hint"));
  hint->setWordWrap(true);
  root->addWidget(hint);
}

void UsageTab::updateSessionLabel() {
  const auto info = client_.sessionInfo();
  if (!info) return;
  if (!info->exists) {
    infoLabel_->setText(QStringLiteral(
        "Henüz bir pil oturumu yok: cihaz, servis çalışırken hiç prizden çıkarılmadı. "
        "Prizden çıkarıldığında bu sekme o andan itibaren pili nelerin tükettiğini gösterir."));
    return;
  }
  const QString start =
      QDateTime::fromSecsSinceEpoch(info->startTime).toString(QStringLiteral("dd.MM.yyyy HH:mm"));
  const QString startPct =
      info->startPercent >= 0 ? QStringLiteral(" (%%1)").arg(info->startPercent) : QString();
  if (info->isOpen) {
    infoLabel_->setText(QStringLiteral("Cihaz %1%2 tarihinde prizden çıkarıldı ve hâlâ pille "
                                       "çalışıyor. O andan bu yana tüketim:")
                            .arg(start, startPct));
  } else {
    const QString end =
        QDateTime::fromSecsSinceEpoch(info->endTime).toString(QStringLiteral("dd.MM.yyyy HH:mm"));
    const QString endPct =
        info->endPercent >= 0 ? QStringLiteral(" (%%1)").arg(info->endPercent) : QString();
    infoLabel_->setText(QStringLiteral("Son pil oturumu: %1%2 → %3%4 (şu an şarjda).")
                            .arg(start, startPct, end, endPct));
  }
}

bool UsageTab::refresh() {
  const auto apps = client_.appUsage(range_);
  if (!apps) {
    return false;
  }
  if (range_ == QLatin1String(powertracker::dbus::kRangeSession)) {
    updateSessionLabel();
  }

  double total = 0.0;
  for (const auto& a : *apps) total += a.energyJoules;

  const QList<QColor> colors = theme::chartColors();
  QList<PieChart::Slice> slices;
  double otherJoules = 0.0;
  for (int i = 0; i < apps->size(); ++i) {
    if (i < kMaxSlices) {
      slices.append(PieChart::Slice{apps->at(i).name, apps->at(i).energyJoules, colors.at(i)});
    } else {
      otherJoules += apps->at(i).energyJoules;
    }
  }
  if (otherJoules > 0.0) {
    slices.append(PieChart::Slice{QStringLiteral("Diğer"), otherJoules, colors.last()});
  }
  chart_->setData(slices, formatEnergy(total),
                  QStringLiteral("%1 uygulama").arg(apps->size()));

  table_->setUpdatesEnabled(false);
  table_->setRowCount(apps->size());
  for (int i = 0; i < apps->size(); ++i) {
    const auto& a = apps->at(i);
    const double share = total > 0.0 ? 100.0 * a.energyJoules / total : 0.0;
    auto* nameItem = makeItem(a.name);
    nameItem->setIcon(colorSwatch(i < kMaxSlices ? colors.at(i) : colors.last()));
    table_->setItem(i, 0, nameItem);
    table_->setItem(i, 1, makeItem(formatEnergy(a.energyJoules), Qt::AlignRight));
    table_->setItem(i, 2, makeItem(QStringLiteral("%") + QString::number(share, 'f', 1),
                                   Qt::AlignRight));
    table_->setItem(i, 3, makeItem(formatDuration(a.activeSeconds), Qt::AlignRight));
  }
  table_->setUpdatesEnabled(true);
  return true;
}
