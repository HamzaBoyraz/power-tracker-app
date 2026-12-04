#pragma once

// Color themes of the GUI (dark and light) and the stylesheet built from them.
// Every color of the application lives in this file and theme.cpp.
//
// Widgets that paint themselves (charts, battery gauge) read theme::current()
// in paintEvent, so a theme switch only needs a repaint (theme::apply()).

#include <QColor>
#include <QList>
#include <QString>

#include <functional>

namespace theme {

struct Palette {
  bool dark = true;
  QColor bg, surface, alt, border, line;   // backgrounds and lines
  QColor text, muted, head;                // text: normal, secondary, headings
  QColor accent, accentText;               // selected tab / segment
  QColor softBg, softText;                 // soft buttons
  QColor primary, primaryHover, primaryText;  // strong buttons
  QColor okBg, okText, errBg, errText;     // status pill
  QColor chipPurpleBg, chipPurpleText, chipBlueBg, chipBlueText;
  QColor chartLine, chartFill, green, greenText, blueText;
  QColor histAc, histBattery;              // histogram: plugged in / on battery
  QColor tile;                             // app icon tile
  QColor selection;
  QList<QColor> series;                    // colors for apps in lists and bars
};

enum class Mode { Dark, Light, System };

const Palette& dark();
const Palette& light();

// the palette in use right now
const Palette& current();

Mode mode();
QString modeName(Mode mode);

// loads the saved choice (QSettings) and applies it; call once at startup
void init();

// changes and saves the theme, re-styles the app and repaints every widget
void setMode(Mode mode);

// re-applies the current palette (e.g. when the system theme changed)
void apply();

// called after every theme change (e.g. to refresh colored table cells)
void onChanged(std::function<void()> callback);

// color for the n-th application in a list ("Diğer" uses the last one)
QColor seriesColor(int index);

}  // namespace theme
