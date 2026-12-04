#pragma once

// Small reusable widgets, drawn with QPainter in the current theme colors:
// line chart, 24-hour histogram, battery gauge, bar list, share-bar delegate.

#include <QColor>
#include <QIcon>
#include <QList>
#include <QPointF>
#include <QString>
#include <QStyledItemDelegate>
#include <QWidget>

#include <optional>

class QFrame;
class QLabel;

// ---- formatting helpers ----
QString formatEnergy(double joules);   // "12,4 Wh" / "350 mWh"
QString formatWatts(double watts);     // "3,12 W"
QString formatDuration(double seconds);  // "2 sa 15 dk"
QString formatHours(double hours);     // "3 sa 20 dk"
QString formatPercent(double value, int decimals = 0);  // "%25"
QString formatMemory(quint64 kib);     // "412 MB"

// card with a small title, a big value and an optional note line
struct Card {
  QFrame* frame = nullptr;
  QLabel* value = nullptr;
  QLabel* note = nullptr;
};
Card makeCard(const QString& title);

// rounded panel (QFrame#panel) with a vertical layout and an optional title
QFrame* makePanel(const QString& title = QString());

// Line chart over time. x = Unix time, y = value.
class LineChart : public QWidget {
 public:
  enum class Tone { Purple, Green };
  explicit LineChart(QWidget* parent = nullptr);

  void setData(const QList<QPointF>& points, const QString& unit, double yMax = 0.0);
  void setTone(Tone tone) { tone_ = tone; update(); }
  // dashed line from the last point to this one (e.g. battery prediction)
  void setPrediction(std::optional<QPointF> end) { prediction_ = end; update(); }

  QSize sizeHint() const override { return {560, 170}; }
  QSize minimumSizeHint() const override { return {240, 120}; }

 protected:
  void paintEvent(QPaintEvent* event) override;

 private:
  QList<QPointF> points_;
  QString unit_;
  double yMax_ = 0.0;
  Tone tone_ = Tone::Purple;
  std::optional<QPointF> prediction_;
};

// 24 bars, each split into "plugged in" and "on battery" energy
class HourHistogram : public QWidget {
 public:
  struct Bar {
    qint64 hourStart = 0;
    double ac = 0.0;
    double battery = 0.0;
  };
  explicit HourHistogram(QWidget* parent = nullptr);
  void setBars(const QList<Bar>& bars);
  void setCompact(bool compact) { compact_ = compact; update(); }

  QSize sizeHint() const override { return {560, compact_ ? 90 : 170}; }
  QSize minimumSizeHint() const override { return {200, 70}; }

 protected:
  void paintEvent(QPaintEvent* event) override;
  bool event(QEvent* event) override;  // tooltips per bar

 private:
  int barAt(const QPoint& pos) const;
  QRectF plotRect() const;

  QList<Bar> bars_;
  bool compact_ = false;
};

// battery shape with 10 cells; small version for the header and cards
class BatteryGauge : public QWidget {
 public:
  explicit BatteryGauge(QSize size, QWidget* parent = nullptr);
  void setLevel(int percent, bool present);
  QSize sizeHint() const override { return size_; }

 protected:
  void paintEvent(QPaintEvent* event) override;

 private:
  QSize size_;
  int percent_ = -1;
  bool present_ = false;
};

// vertical list of "name ...... value" rows with a bar under each
class BarList : public QWidget {
 public:
  struct Row {
    QString name;
    QString value;
    double share = 0.0;  // 0..1, bar length
    QColor color;
    QString detail;      // optional small grey line
  };
  explicit BarList(QWidget* parent = nullptr);
  void setRows(const QList<Row>& rows);
  void setEmptyText(const QString& text) { emptyText_ = text; update(); }
  QSize sizeHint() const override;

 protected:
  void paintEvent(QPaintEvent* event) override;

 private:
  int rowHeight() const;
  QList<Row> rows_;
  QString emptyText_;
};

// table cell showing a share as a small bar + percent text.
// data: Qt::UserRole = share (0..1), Qt::UserRole + 1 = bar color
class ShareBarDelegate : public QStyledItemDelegate {
 public:
  using QStyledItemDelegate::QStyledItemDelegate;
  void paint(QPainter* painter, const QStyleOptionViewItem& option,
             const QModelIndex& index) const override;
};

// colored rounded square with the app's first letter (list icon)
QIcon letterIcon(const QString& name, const QColor& color, int size = 22);
