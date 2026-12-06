#include "widgets.hpp"

#include <QDateTime>
#include <QEvent>
#include <QFrame>
#include <QHelpEvent>
#include <QLabel>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
#include <QToolTip>
#include <QVBoxLayout>
#include <QApplication>
#include <QStyle>

#include <algorithm>
#include <cmath>

#include "theme.hpp"

// ---------------------------------------------------------------- formatting

namespace {
// Turkish style decimal comma: 12,4
QString num(double v, int decimals) { return QString::number(v, 'f', decimals).replace('.', ','); }
}  // namespace

QString formatEnergy(double joules) {
  const double wh = joules / 3600.0;  // 1 Wh = 3600 J
  if (wh >= 10.0) return num(wh, 1) + QStringLiteral(" Wh");
  if (wh >= 1.0) return num(wh, 2) + QStringLiteral(" Wh");
  return num(wh * 1000.0, 0) + QStringLiteral(" mWh");
}

QString formatWatts(double watts) {
  return num(watts, watts >= 10.0 ? 1 : 2) + QStringLiteral(" W");
}

QString formatDuration(double seconds) {
  const qint64 s = static_cast<qint64>(seconds);
  if (s >= 3600) return QStringLiteral("%1 sa %2 dk").arg(s / 3600).arg((s % 3600) / 60);
  if (s >= 60) return QStringLiteral("%1 dk").arg(s / 60);
  return QStringLiteral("%1 sn").arg(s);
}

QString formatHours(double hours) {
  if (hours < 0) return QStringLiteral("–");
  const qint64 minutes = static_cast<qint64>(hours * 60.0 + 0.5);
  if (minutes >= 60) return QStringLiteral("%1 sa %2 dk").arg(minutes / 60).arg(minutes % 60);
  return QStringLiteral("%1 dk").arg(minutes);
}

QString formatPercent(double value, int decimals) {
  return QStringLiteral("%") + num(value, decimals);
}

QString formatMemory(quint64 kib) {
  if (kib >= 1024 * 1024) return num(kib / (1024.0 * 1024.0), 1) + QStringLiteral(" GB");
  if (kib >= 1024) return num(kib / 1024.0, 0) + QStringLiteral(" MB");
  return QString::number(kib) + QStringLiteral(" KB");
}

Card makeCard(const QString& title) {
  Card card;
  card.frame = new QFrame;
  card.frame->setObjectName(QStringLiteral("card"));
  auto* layout = new QVBoxLayout(card.frame);
  layout->setContentsMargins(14, 10, 14, 12);
  layout->setSpacing(2);
  auto* titleLabel = new QLabel(title);
  titleLabel->setObjectName(QStringLiteral("cardTitle"));
  card.value = new QLabel(QStringLiteral("–"));
  card.value->setObjectName(QStringLiteral("cardValue"));
  card.note = new QLabel;
  card.note->setObjectName(QStringLiteral("cardNote"));
  layout->addWidget(titleLabel);
  layout->addWidget(card.value);
  layout->addWidget(card.note);
  return card;
}

QFrame* makePanel(const QString& title) {
  auto* panel = new QFrame;
  panel->setObjectName(QStringLiteral("panel"));
  auto* layout = new QVBoxLayout(panel);
  layout->setContentsMargins(14, 12, 14, 12);
  layout->setSpacing(8);
  if (!title.isEmpty()) {
    auto* label = new QLabel(title);
    label->setObjectName(QStringLiteral("section"));
    layout->addWidget(label);
  }
  return panel;
}

QIcon letterIcon(const QString& name, const QColor& color, int size) {
  QPixmap pix(size, size);
  pix.fill(Qt::transparent);
  QPainter p(&pix);
  p.setRenderHint(QPainter::Antialiasing);
  p.setPen(Qt::NoPen);
  p.setBrush(color);
  p.drawRoundedRect(QRectF(0, 0, size, size), size * 0.27, size * 0.27);
  QFont f;
  f.setBold(true);
  f.setPixelSize(static_cast<int>(size * 0.5));
  p.setFont(f);
  p.setPen(QColor("#1b1c2b"));
  p.drawText(QRectF(0, 0, size, size), Qt::AlignCenter,
             name.isEmpty() ? QStringLiteral("?") : name.left(1).toUpper());
  return QIcon(pix);
}

// ---------------------------------------------------------------- LineChart

LineChart::LineChart(QWidget* parent) : QWidget(parent) {
  setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
}

void LineChart::setData(const QList<QPointF>& points, const QString& unit, double yMax) {
  points_ = points;
  unit_ = unit;
  yMax_ = yMax;
  update();
}

void LineChart::paintEvent(QPaintEvent*) {
  const auto& pal = theme::current();
  QPainter p(this);
  p.setRenderHint(QPainter::Antialiasing);

  const QRectF plot(44, 8, width() - 52, height() - 30);
  if (plot.width() < 40 || plot.height() < 30) return;

  // y range: given maximum or a rounded-up data maximum
  double maxY = yMax_;
  if (maxY <= 0.0) {
    for (const auto& pt : points_) maxY = std::max(maxY, pt.y());
    maxY = std::max(1.0, std::ceil(maxY * 1.2 / 5.0) * 5.0);
  }

  // grid + y labels
  QFont small = font();
  small.setPointSizeF(small.pointSizeF() * 0.85);
  p.setFont(small);
  for (int i = 0; i <= 2; ++i) {
    const double y = plot.top() + plot.height() * i / 2.0;
    p.setPen(QPen(pal.line, 1));
    p.drawLine(QPointF(plot.left(), y), QPointF(plot.right(), y));
    p.setPen(pal.muted);
    const double value = maxY * (2 - i) / 2.0;
    p.drawText(QRectF(0, y - 8, plot.left() - 6, 16), Qt::AlignRight | Qt::AlignVCenter,
               QString::number(value, 'f', 0) + QStringLiteral(" ") + unit_);
  }

  if (points_.size() < 2) {
    p.setPen(pal.muted);
    p.drawText(plot, Qt::AlignCenter, QStringLiteral("Veri birikiyor..."));
    return;
  }

  const double x0 = points_.first().x();
  double x1 = points_.last().x();
  if (prediction_) x1 = std::max(x1, prediction_->x());
  const double spanX = std::max(1.0, x1 - x0);
  auto map = [&](const QPointF& pt) {
    const double x = plot.left() + (pt.x() - x0) / spanX * plot.width();
    const double y = plot.bottom() - std::clamp(pt.y() / maxY, 0.0, 1.0) * plot.height();
    return QPointF(x, y);
  };

  const QColor lineColor = tone_ == Tone::Green ? pal.greenText : pal.chartLine;
  QColor fill = tone_ == Tone::Green ? pal.green : pal.chartLine;
  fill.setAlpha(pal.dark ? 45 : 70);

  QPainterPath line;
  line.moveTo(map(points_.first()));
  for (int i = 1; i < points_.size(); ++i) line.lineTo(map(points_.at(i)));
  QPainterPath area = line;
  area.lineTo(QPointF(map(points_.last()).x(), plot.bottom()));
  area.lineTo(QPointF(map(points_.first()).x(), plot.bottom()));
  area.closeSubpath();
  p.fillPath(area, fill);
  p.setPen(QPen(lineColor, 2));
  p.setBrush(Qt::NoBrush);
  p.drawPath(line);

  if (prediction_) {
    QPen dashed(lineColor, 2, Qt::DashLine);
    QColor c = lineColor;
    c.setAlpha(150);
    dashed.setColor(c);
    p.setPen(dashed);
    p.drawLine(map(points_.last()), map(*prediction_));
  }

  // x labels: start and end time
  p.setPen(pal.muted);
  const auto label = [](double t) {
    return QDateTime::fromSecsSinceEpoch(static_cast<qint64>(t)).toString(QStringLiteral("HH:mm"));
  };
  p.drawText(QRectF(plot.left(), plot.bottom() + 4, 80, 16), Qt::AlignLeft, label(x0));
  p.drawText(QRectF(plot.right() - 80, plot.bottom() + 4, 80, 16), Qt::AlignRight,
             prediction_ ? QStringLiteral("tahmini bitiş ") + label(x1) : label(x1));
}

// ---------------------------------------------------------------- HourHistogram

HourHistogram::HourHistogram(QWidget* parent) : QWidget(parent) {
  setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
  setMouseTracking(true);
}

void HourHistogram::setBars(const QList<Bar>& bars) {
  bars_ = bars;
  update();
}

QRectF HourHistogram::plotRect() const {
  return QRectF(4, 6, width() - 8, height() - (compact_ ? 10 : 26));
}

int HourHistogram::barAt(const QPoint& pos) const {
  const QRectF plot = plotRect();
  if (bars_.isEmpty() || !plot.contains(pos)) return -1;
  const int index = static_cast<int>((pos.x() - plot.left()) / plot.width() * bars_.size());
  return std::clamp(index, 0, static_cast<int>(bars_.size()) - 1);
}

void HourHistogram::paintEvent(QPaintEvent*) {
  const auto& pal = theme::current();
  QPainter p(this);
  p.setRenderHint(QPainter::Antialiasing);
  const QRectF plot = plotRect();
  if (plot.height() < 20) return;

  double maxV = 0.0;
  for (const auto& b : bars_) maxV = std::max(maxV, b.ac + b.battery);

  p.setPen(QPen(pal.border, 1));
  p.drawLine(plot.bottomLeft(), plot.bottomRight());
  if (bars_.isEmpty() || maxV <= 0.0) {
    p.setPen(pal.muted);
    p.drawText(plot, Qt::AlignCenter, QStringLiteral("Henüz kayıtlı tüketim yok"));
    return;
  }

  const double slot = plot.width() / bars_.size();
  const double gap = std::min(5.0, slot * 0.25);
  p.setPen(Qt::NoPen);
  for (int i = 0; i < bars_.size(); ++i) {
    const auto& b = bars_.at(i);
    const double x = plot.left() + i * slot + gap / 2;
    const double w = slot - gap;
    const double hAc = b.ac / maxV * plot.height();
    const double hBat = b.battery / maxV * plot.height();
    // stacked: plugged-in energy at the bottom, battery energy on top
    if (hAc > 0) {
      p.setBrush(pal.histAc);
      p.drawRoundedRect(QRectF(x, plot.bottom() - hAc, w, hAc), 2, 2);
    }
    if (hBat > 0) {
      p.setBrush(pal.histBattery);
      p.drawRoundedRect(QRectF(x, plot.bottom() - hAc - hBat, w, hBat), 2, 2);
    }
  }

  if (!compact_) {
    QFont small = font();
    small.setPointSizeF(small.pointSizeF() * 0.85);
    p.setFont(small);
    p.setPen(pal.muted);
    for (int i = 0; i < bars_.size(); i += 4) {
      const QString text = QDateTime::fromSecsSinceEpoch(bars_.at(i).hourStart)
                               .toString(QStringLiteral("HH:00"));
      p.drawText(QRectF(plot.left() + i * slot - 10, plot.bottom() + 4, 60, 16), Qt::AlignLeft, text);
    }
  }
}

bool HourHistogram::event(QEvent* event) {
  if (event->type() == QEvent::ToolTip) {
    auto* help = static_cast<QHelpEvent*>(event);
    const int i = barAt(help->pos());
    if (i >= 0) {
      const auto& b = bars_.at(i);
      const QString hour = QDateTime::fromSecsSinceEpoch(b.hourStart).toString(QStringLiteral("HH:00"));
      QToolTip::showText(help->globalPos(),
                         QStringLiteral("%1 – %2\nPrizde: %3\nPilde: %4")
                             .arg(hour,
                                  QDateTime::fromSecsSinceEpoch(b.hourStart + 3600)
                                      .toString(QStringLiteral("HH:00")),
                                  formatEnergy(b.ac), formatEnergy(b.battery)),
                         this);
    } else {
      QToolTip::hideText();
    }
    return true;
  }
  return QWidget::event(event);
}

// ---------------------------------------------------------------- BatteryGauge

BatteryGauge::BatteryGauge(QSize size, QWidget* parent) : QWidget(parent), size_(size) {
  setFixedSize(size);
}

void BatteryGauge::setLevel(int percent, bool present) {
  percent_ = percent;
  present_ = present;
  update();
}

void BatteryGauge::paintEvent(QPaintEvent*) {
  const auto& pal = theme::current();
  QPainter p(this);
  p.setRenderHint(QPainter::Antialiasing);
  const double h = height();
  const double tipW = std::max(3.0, h * 0.12);
  const double border = std::max(1.5, h * 0.06);
  const QRectF body(border / 2, border / 2, width() - tipW - border, h - border);

  p.setPen(QPen(pal.muted, border));
  p.setBrush(Qt::NoBrush);
  p.drawRoundedRect(body, h * 0.16, h * 0.16);
  p.setPen(Qt::NoPen);
  p.setBrush(pal.muted);
  p.drawRoundedRect(QRectF(body.right() + border / 2, h * 0.32, tipW, h * 0.36), 2, 2);

  if (!present_ || percent_ < 0) {
    p.setPen(pal.muted);
    p.drawText(body, Qt::AlignCenter, QStringLiteral("–"));
    return;
  }

  // 10 cells for big gauges, one continuous bar for small ones
  const QRectF inner = body.adjusted(border + 1, border + 1, -border - 1, -border - 1);
  QColor fill = percent_ <= 20 ? QColor("#f59e0b") : pal.green;  // amber when low
  if (h >= 40) {
    const int cells = 10;
    const double gap = 4;
    const double cw = (inner.width() - gap * (cells - 1)) / cells;
    const int full = static_cast<int>(std::round(percent_ / 10.0));
    for (int i = 0; i < cells; ++i) {
      p.setBrush(i < full ? fill : pal.alt);
      p.drawRoundedRect(QRectF(inner.left() + i * (cw + gap), inner.top(), cw, inner.height()), 3, 3);
    }
  } else {
    p.setBrush(fill);
    p.drawRoundedRect(QRectF(inner.left(), inner.top(), inner.width() * percent_ / 100.0, inner.height()),
                      1.5, 1.5);
  }
}

// ---------------------------------------------------------------- BarList

BarList::BarList(QWidget* parent) : QWidget(parent) {
  setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
}

int BarList::rowHeight() const {
  const int lh = fontMetrics().height();
  return lh + 12 + (std::any_of(rows_.begin(), rows_.end(), [](const Row& r) { return !r.detail.isEmpty(); })
                        ? lh
                        : 0);
}

QSize BarList::sizeHint() const {
  return {300, std::max(60, static_cast<int>(rows_.size()) * rowHeight())};
}

void BarList::setRows(const QList<Row>& rows) {
  rows_ = rows;
  updateGeometry();
  update();
}

void BarList::paintEvent(QPaintEvent*) {
  const auto& pal = theme::current();
  QPainter p(this);
  p.setRenderHint(QPainter::Antialiasing);
  if (rows_.isEmpty()) {
    p.setPen(pal.muted);
    p.drawText(rect(), Qt::AlignCenter, emptyText_.isEmpty() ? QStringLiteral("Veri yok") : emptyText_);
    return;
  }
  const int lh = fontMetrics().height();
  const int rh = rowHeight();
  for (int i = 0; i < rows_.size(); ++i) {
    const auto& r = rows_.at(i);
    const int top = i * rh;
    if (top + rh > height() + 4) break;
    p.setPen(pal.text);
    p.drawText(QRect(0, top, width() * 2 / 3, lh), Qt::AlignLeft | Qt::AlignVCenter, r.name);
    p.setPen(pal.muted);
    p.drawText(QRect(width() / 3, top, width() * 2 / 3, lh), Qt::AlignRight | Qt::AlignVCenter, r.value);
    const QRectF track(0, top + lh + 4, width(), 6);
    p.setPen(Qt::NoPen);
    p.setBrush(pal.alt);
    p.drawRoundedRect(track, 3, 3);
    p.setBrush(r.color);
    p.drawRoundedRect(QRectF(track.left(), track.top(), track.width() * std::clamp(r.share, 0.0, 1.0),
                             track.height()),
                      3, 3);
    if (!r.detail.isEmpty()) {
      QFont small = font();
      small.setPointSizeF(small.pointSizeF() * 0.85);
      p.setFont(small);
      p.setPen(pal.muted);
      p.drawText(QRect(0, top + lh + 12, width(), lh), Qt::AlignLeft | Qt::AlignVCenter, r.detail);
      p.setFont(font());
    }
  }
}

// ---------------------------------------------------------------- ShareBarDelegate

void ShareBarDelegate::paint(QPainter* painter, const QStyleOptionViewItem& option,
                             const QModelIndex& index) const {
  // draw the normal cell background (selection, alternating rows) without text
  QStyleOptionViewItem opt(option);
  initStyleOption(&opt, index);
  const QString text = opt.text;
  opt.text.clear();
  const QWidget* widget = opt.widget;
  QStyle* style = widget ? widget->style() : QApplication::style();
  style->drawControl(QStyle::CE_ItemViewItem, &opt, painter, widget);

  const auto& pal = theme::current();
  const double share = std::clamp(index.data(Qt::UserRole).toDouble(), 0.0, 1.0);
  QColor color = index.data(Qt::UserRole + 1).value<QColor>();
  if (!color.isValid()) color = pal.chartLine;

  painter->save();
  painter->setRenderHint(QPainter::Antialiasing);
  const QRect r = option.rect.adjusted(6, 0, -6, 0);
  const int textW = 48;
  const QRectF track(r.left(), r.center().y() - 3, std::max(10, r.width() - textW - 6), 6);
  painter->setPen(Qt::NoPen);
  painter->setBrush(pal.alt.darker(pal.dark ? 80 : 104));
  painter->drawRoundedRect(track, 3, 3);
  painter->setBrush(color);
  painter->drawRoundedRect(QRectF(track.left(), track.top(), track.width() * share, track.height()), 3, 3);
  painter->setPen(pal.muted);
  painter->drawText(QRect(static_cast<int>(track.right()) + 6, r.top(), textW, r.height()),
                    Qt::AlignRight | Qt::AlignVCenter, text);
  painter->restore();
}
