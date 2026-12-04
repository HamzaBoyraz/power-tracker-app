#pragma once

// A donut-shaped pie chart drawn with QPainter (no QtCharts dependency).
// The legend is the table next to it, which uses the same colors.

#include <QColor>
#include <QList>
#include <QString>
#include <QWidget>

class PieChart : public QWidget {
 public:
  struct Slice {
    QString label;
    double value = 0.0;
    QColor color;
  };

  explicit PieChart(QWidget* parent = nullptr);

  // centerText is shown in the middle of the donut (e.g. total energy)
  void setData(const QList<Slice>& slices, const QString& centerText,
               const QString& centerSubText);

  QSize sizeHint() const override { return {320, 320}; }
  QSize minimumSizeHint() const override { return {220, 220}; }

 protected:
  void paintEvent(QPaintEvent* event) override;

 private:
  QList<Slice> slices_;
  QString centerText_;
  QString centerSubText_;
};
