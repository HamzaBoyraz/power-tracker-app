#include "pie_chart.hpp"

#include <QPainter>
#include <QPainterPath>

#include <algorithm>

#include "theme.hpp"

PieChart::PieChart(QWidget* parent) : QWidget(parent) {
  setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
}

void PieChart::setData(const QList<Slice>& slices, const QString& centerText,
                       const QString& centerSubText) {
  slices_ = slices;
  centerText_ = centerText;
  centerSubText_ = centerSubText;
  update();  // schedules a repaint
}

void PieChart::paintEvent(QPaintEvent* /*event*/) {
  QPainter p(this);
  p.setRenderHint(QPainter::Antialiasing);

  // largest square that fits, centered, with a small margin
  const int side = std::min(width(), height()) - 16;
  if (side <= 40) {
    return;
  }
  const QRectF outer((width() - side) / 2.0, (height() - side) / 2.0, side, side);
  const double ringWidth = side * 0.22;
  const QRectF inner = outer.adjusted(ringWidth, ringWidth, -ringWidth, -ringWidth);

  double total = 0.0;
  for (const auto& s : slices_) {
    total += std::max(0.0, s.value);
  }

  if (total <= 0.0) {
    // empty state: grey ring
    QPainterPath ring;
    ring.addEllipse(outer);
    ring.addEllipse(inner);
    p.fillPath(ring, theme::kSurfaceAlt);
  } else {
    // Qt angles: 1/16 degree, 0 = 3 o'clock, positive = counter-clockwise.
    // We start at 12 o'clock and go clockwise (negative spans).
    double start = 90.0;
    p.setPen(QPen(theme::kBackground, 2));  // thin gaps between slices
    for (const auto& s : slices_) {
      const double span = 360.0 * std::max(0.0, s.value) / total;
      if (span <= 0.0) continue;
      p.setBrush(s.color);
      p.drawPie(outer, static_cast<int>(start * 16), static_cast<int>(-span * 16));
      start -= span;
    }
    // punch the hole to turn the pie into a donut
    p.setPen(Qt::NoPen);
    p.setBrush(theme::kBackground);
    p.drawEllipse(inner);
  }

  // center labels
  p.setPen(theme::kText);
  QFont big = font();
  big.setPointSizeF(big.pointSizeF() * 1.6);
  big.setBold(true);
  p.setFont(big);
  const QRectF upper(inner.left(), inner.top(), inner.width(), inner.height() * 0.58);
  p.drawText(upper, Qt::AlignHCenter | Qt::AlignBottom,
             total > 0.0 ? centerText_ : QStringLiteral("Veri yok"));

  QFont small = font();
  p.setFont(small);
  p.setPen(theme::kTextMuted);
  const QRectF lower(inner.left(), upper.bottom() + 4, inner.width(), inner.height() * 0.4);
  p.drawText(lower, Qt::AlignHCenter | Qt::AlignTop,
             total > 0.0 ? centerSubText_ : QStringLiteral("Henüz ölçüm birikmedi"));
}
