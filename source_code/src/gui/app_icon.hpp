#pragma once

// Draws the application icon in code (purple-blue tile with a battery and a
// lightning bolt), so no image file has to be installed.

#include <QIcon>
#include <QLinearGradient>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
#include <QPolygonF>

#include <algorithm>

inline QIcon makeAppIcon() {
  QIcon icon;
  for (const int size : {16, 22, 24, 32, 48, 64, 128}) {
    QPixmap pix(size, size);
    pix.fill(Qt::transparent);
    QPainter p(&pix);
    p.setRenderHint(QPainter::Antialiasing);
    const double s = size;

    // rounded tile with purple -> blue gradient
    QLinearGradient grad(0, 0, s, s);
    grad.setColorAt(0.0, QColor("#8b5cf6"));
    grad.setColorAt(1.0, QColor("#3b82f6"));
    p.setPen(Qt::NoPen);
    p.setBrush(grad);
    p.drawRoundedRect(QRectF(0, 0, s, s), s * 0.22, s * 0.22);

    // battery outline
    const QRectF body(s * 0.18, s * 0.30, s * 0.58, s * 0.40);
    p.setPen(QPen(Qt::white, std::max(1.0, s * 0.06)));
    p.setBrush(Qt::NoBrush);
    p.drawRoundedRect(body, s * 0.06, s * 0.06);
    p.setPen(Qt::NoPen);
    p.setBrush(Qt::white);
    p.drawRect(QRectF(s * 0.77, s * 0.42, s * 0.06, s * 0.16));  // battery tip

    // lightning bolt
    QPolygonF bolt;
    bolt << QPointF(s * 0.50, s * 0.33) << QPointF(s * 0.36, s * 0.52)
         << QPointF(s * 0.46, s * 0.52) << QPointF(s * 0.42, s * 0.67)
         << QPointF(s * 0.58, s * 0.47) << QPointF(s * 0.48, s * 0.47);
    p.drawPolygon(bolt);
    p.end();
    icon.addPixmap(pix);
  }
  return icon;
}
