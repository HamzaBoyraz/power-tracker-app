#include "theme.hpp"

#include <QApplication>
#include <QSettings>
#include <QStyleHints>
#include <QWidget>

#include <utility>
#include <vector>

namespace theme {

namespace {

Palette makeDark() {
  Palette p;
  p.dark = true;
  p.bg = QColor("#1b1c2b");
  p.surface = QColor("#252738");
  p.alt = QColor("#2e3147");
  p.border = QColor("#3b3f5c");
  p.line = QColor("#2e3147");
  p.text = QColor("#e4e5f1");
  p.muted = QColor("#9a9cb8");
  p.head = QColor("#c4b5fd");
  p.accent = QColor("#7c5cf0");
  p.accentText = QColor("#ffffff");
  p.softBg = QColor("#33295e");
  p.softText = QColor("#ddd6fe");
  p.primary = QColor("#7c5cf0");
  p.primaryHover = QColor("#8f74f3");
  p.primaryText = QColor("#ffffff");
  p.okBg = QColor("#1f3b36");
  p.okText = QColor("#6ee7b7");
  p.errBg = QColor("#3f2430");
  p.errText = QColor("#f87171");
  p.chipPurpleBg = QColor("#3b2d6b");
  p.chipPurpleText = QColor("#c4b5fd");
  p.chipBlueBg = QColor("#1e3a5f");
  p.chipBlueText = QColor("#93c5fd");
  p.chartLine = QColor("#a78bfa");
  p.chartFill = QColor(124, 92, 240, 50);
  p.green = QColor("#6ee7b7");
  p.greenText = QColor("#6ee7b7");
  p.blueText = QColor("#60a5fa");
  p.histAc = QColor("#7c5cf0");
  p.histBattery = QColor("#6ee7b7");
  p.tile = QColor("#7c5cf0");
  p.selection = QColor("#33295e");
  p.series = {QColor("#a78bfa"), QColor("#60a5fa"), QColor("#c4b5fd"), QColor("#93c5fd"),
              QColor("#6ee7b7"), QColor("#a5b4fc"), QColor("#94a3b8"), QColor("#64748b")};
  return p;
}

Palette makeLight() {
  Palette p;
  p.dark = false;
  p.bg = QColor("#eef0f5");
  p.surface = QColor("#ffffff");
  p.alt = QColor("#f4f5fa");
  p.border = QColor("#dcdfea");
  p.line = QColor("#e6e8f0");
  p.text = QColor("#1f2133");
  p.muted = QColor("#5f6380");
  p.head = QColor("#5b3fd6");
  p.accent = QColor("#e9e3ff");
  p.accentText = QColor("#4c35c9");
  p.softBg = QColor("#ede9fe");
  p.softText = QColor("#4c35c9");
  p.primary = QColor("#e9e3ff");
  p.primaryHover = QColor("#ddd3ff");
  p.primaryText = QColor("#4c35c9");
  p.okBg = QColor("#dcfce7");
  p.okText = QColor("#166534");
  p.errBg = QColor("#fee2e2");
  p.errText = QColor("#b91c1c");
  p.chipPurpleBg = QColor("#ede9fe");
  p.chipPurpleText = QColor("#5b21b6");
  p.chipBlueBg = QColor("#dbeafe");
  p.chipBlueText = QColor("#1e40af");
  p.chartLine = QColor("#8b72f5");
  p.chartFill = QColor(196, 181, 253, 90);
  p.green = QColor("#86efac");
  p.greenText = QColor("#15803d");
  p.blueText = QColor("#1d4ed8");
  p.histAc = QColor("#c4b5fd");
  p.histBattery = QColor("#a7f3d0");
  p.tile = QColor("#9d85f7");
  p.selection = QColor("#ede9fe");
  p.series = {QColor("#b5a3fa"), QColor("#93c5fd"), QColor("#c4b5fd"), QColor("#bfdbfe"),
              QColor("#86efac"), QColor("#c7d2fe"), QColor("#cbd5e1"), QColor("#94a3b8")};
  return p;
}

Mode g_mode = Mode::Dark;
std::vector<std::function<void()>> g_callbacks;

bool systemPrefersDark() {
#if QT_VERSION >= QT_VERSION_CHECK(6, 5, 0)
  // Qt 6.5+ reports the desktop's light/dark preference
  return QGuiApplication::styleHints()->colorScheme() != Qt::ColorScheme::Light;
#else
  return true;
#endif
}

QString n(const QColor& c) { return c.name(QColor::HexRgb); }

QString buildStyleSheet(const Palette& p) {
  QString css = QString::fromUtf8(R"CSS(
    QWidget { background: @bg; color: @text; font-size: 10pt; }
    QLabel, QCheckBox, QRadioButton { background: transparent; }
    QLabel#title { font-size: 15pt; font-weight: 600; }
    QLabel#subtitle, QLabel#muted { color: @muted; }
    QLabel#hint { color: @muted; font-size: 9pt; }
    QLabel#section { font-size: 11pt; font-weight: 600; color: @head; }
    QLabel#bigValue { font-size: 20pt; font-weight: 600; }
    QLabel#hugeValue { font-size: 30pt; font-weight: 700; }
    QLabel#cardTitle { color: @muted; font-size: 9pt; }
    QLabel#cardValue { font-size: 18pt; font-weight: 600; }
    QLabel#cardNote { font-size: 9pt; color: @head; }
    QLabel#good { color: @greenText; font-weight: 600; }

    QFrame#card, QFrame#panel { background: @surface; border: 1px solid @border; border-radius: 10px; }
    QFrame#card QLabel, QFrame#panel QLabel { background: transparent; }
    QFrame#stat { background: @alt; border-radius: 8px; }

    QLabel#statusOk, QLabel#statusError { border-radius: 9px; padding: 3px 10px; font-size: 9pt; font-weight: 600; }
    QLabel#statusOk { background: @okBg; color: @okText; }
    QLabel#statusError { background: @errBg; color: @errText; }

    QTabWidget::pane { border: none; border-top: 1px solid @line; top: -1px; }
    QTabBar::tab { background: transparent; color: @muted; padding: 8px 16px; margin-right: 2px;
                   border-top-left-radius: 8px; border-top-right-radius: 8px; }
    QTabBar::tab:selected { background: @accent; color: @accentText; font-weight: 600; }
    QTabBar::tab:hover:!selected { background: @alt; color: @text; }

    QTableWidget, QTreeWidget, QListWidget {
      background: @surface; alternate-background-color: @alt; border: 1px solid @border;
      border-radius: 8px; gridline-color: @line; selection-background-color: @selection;
      selection-color: @text; outline: none; }
    QTreeWidget::item, QTableWidget::item { padding: 3px; }
    QHeaderView::section { background: @alt; color: @head; padding: 6px; border: none;
                           border-bottom: 1px solid @border; font-weight: 600; }
    QHeaderView { background: @alt; }

    QPushButton { background: @primary; color: @primaryText; border: none; border-radius: 7px;
                  padding: 7px 14px; font-weight: 600; }
    QPushButton:hover { background: @primaryHover; }
    QPushButton:disabled { background: @alt; color: @muted; }
    QPushButton#soft { background: @softBg; color: @softText; }
    QPushButton#segment { background: transparent; color: @muted; font-weight: 500; padding: 6px 14px; }
    QPushButton#segment:checked { background: @accent; color: @accentText; font-weight: 600; }
    QPushButton#segment:hover:!checked { background: @alt; }
    QFrame#segmentBar { background: @surface; border: 1px solid @border; border-radius: 9px; }

    QToolButton#themeCard { background: @surface; border: 2px solid @border; border-radius: 10px;
                            padding: 8px; color: @text; font-weight: 600; }
    QToolButton#themeCard:checked { border-color: @chartLine; background: @alt; }

    QLineEdit { background: @surface; border: 1px solid @border; border-radius: 8px; padding: 6px 10px;
                color: @text; selection-background-color: @selection; }
    QCheckBox::indicator { width: 16px; height: 16px; }

    QProgressBar { background: @alt; border: none; border-radius: 6px; height: 12px; text-align: center; color: @text; }
    QProgressBar::chunk { background: @green; border-radius: 6px; }

    QStatusBar { background: @surface; color: @muted; border-top: 1px solid @line; }
    QStatusBar QLabel { color: @muted; }
    QMenu { background: @surface; border: 1px solid @border; border-radius: 8px; padding: 5px; }
    QMenu::item { padding: 6px 22px 6px 12px; border-radius: 5px; }
    QMenu::item:selected { background: @accent; color: @accentText; }
    QMenu::item:disabled { color: @muted; }
    QMenu::separator { height: 1px; background: @line; margin: 4px 6px; }
    QToolTip { background: @surface; color: @text; border: 1px solid @chartLine; padding: 4px; }
    QScrollBar:vertical { background: transparent; width: 10px; }
    QScrollBar::handle:vertical { background: @border; border-radius: 5px; min-height: 24px; }
    QScrollBar::add-line, QScrollBar::sub-line { height: 0; width: 0; }
  )CSS");
  const std::pair<const char*, QColor> vars[] = {
      {"@bg", p.bg}, {"@surface", p.surface}, {"@alt", p.alt}, {"@border", p.border},
      {"@line", p.line}, {"@text", p.text}, {"@muted", p.muted}, {"@head", p.head},
      {"@accentText", p.accentText}, {"@accent", p.accent}, {"@softBg", p.softBg},
      {"@softText", p.softText}, {"@primaryHover", p.primaryHover},
      {"@primaryText", p.primaryText}, {"@primary", p.primary}, {"@okBg", p.okBg},
      {"@okText", p.okText}, {"@errBg", p.errBg}, {"@errText", p.errText},
      {"@chartLine", p.chartLine}, {"@greenText", p.greenText}, {"@green", p.green},
      {"@selection", p.selection}};
  // longer names first in the list above, so "@accentText" is replaced before "@accent"
  for (const auto& [name, color] : vars) {
    css.replace(QLatin1String(name), n(color));
  }
  return css;
}

}  // namespace

const Palette& dark() {
  static const Palette p = makeDark();
  return p;
}

const Palette& light() {
  static const Palette p = makeLight();
  return p;
}

const Palette& current() {
  if (g_mode == Mode::Light) return light();
  if (g_mode == Mode::System) return systemPrefersDark() ? dark() : light();
  return dark();
}

Mode mode() { return g_mode; }

QString modeName(Mode m) {
  switch (m) {
    case Mode::Dark: return QStringLiteral("dark");
    case Mode::Light: return QStringLiteral("light");
    case Mode::System: return QStringLiteral("system");
  }
  return QStringLiteral("dark");
}

void apply() {
  qApp->setStyleSheet(buildStyleSheet(current()));
  for (const auto& cb : g_callbacks) cb();
  for (QWidget* w : QApplication::allWidgets()) w->update();
}

void init() {
  QSettings settings(QStringLiteral("Pardus"), QStringLiteral("PowerTracker"));
  const QString saved = settings.value(QStringLiteral("theme"), QStringLiteral("dark")).toString();
  if (saved == QLatin1String("light")) g_mode = Mode::Light;
  else if (saved == QLatin1String("system")) g_mode = Mode::System;
  else g_mode = Mode::Dark;

#if QT_VERSION >= QT_VERSION_CHECK(6, 5, 0)
  // follow the desktop when it switches between light and dark
  QObject::connect(QGuiApplication::styleHints(), &QStyleHints::colorSchemeChanged, qApp,
                   [](Qt::ColorScheme) {
                     if (g_mode == Mode::System) apply();
                   });
#endif
  apply();
}

void setMode(Mode m) {
  g_mode = m;
  QSettings settings(QStringLiteral("Pardus"), QStringLiteral("PowerTracker"));
  settings.setValue(QStringLiteral("theme"), modeName(m));
  apply();
}

void onChanged(std::function<void()> callback) { g_callbacks.push_back(std::move(callback)); }

QColor seriesColor(int index) {
  const auto& s = current().series;
  if (index < 0 || index >= s.size()) return s.last();
  return s.at(index);
}

}  // namespace theme
