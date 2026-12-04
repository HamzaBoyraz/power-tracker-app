#pragma once

// Color theme of the GUI: tones of purple, blue and grey on a dark background.
// All colors live here so the look can be changed from a single file.

#include <QColor>
#include <QList>
#include <QString>

namespace theme {

inline const QColor kBackground("#1b1c2b");   // window background (dark grey-blue)
inline const QColor kSurface("#252738");      // cards, tables
inline const QColor kSurfaceAlt("#2e3147");   // alternating rows, hover
inline const QColor kBorder("#3b3f5c");
inline const QColor kText("#e4e5f1");
inline const QColor kTextMuted("#9a9cb8");
inline const QColor kPurple("#8b5cf6");
inline const QColor kPurpleLight("#a78bfa");
inline const QColor kBlue("#3b82f6");
inline const QColor kBlueLight("#60a5fa");
inline const QColor kDanger("#f87171");     // only for errors
inline const QColor kSuccess("#34d399");    // only for "connected"

// pie chart slices: purple -> blue -> grey; the last one is used for "Diğer"
inline QList<QColor> chartColors() {
  return {QColor("#8b5cf6"), QColor("#3b82f6"), QColor("#a78bfa"), QColor("#60a5fa"),
          QColor("#6366f1"), QColor("#93c5fd"), QColor("#c4b5fd"), QColor("#64748b")};
}

inline QString styleSheet() {
  return QString::fromUtf8(R"CSS(
    QWidget { background: #1b1c2b; color: #e4e5f1; font-size: 10pt; }
    QLabel { background: transparent; }
    QLabel#title { font-size: 16pt; font-weight: 600; color: #e4e5f1; }
    QLabel#subtitle { color: #9a9cb8; }
    QLabel#hint { color: #9a9cb8; font-size: 9pt; }
    QLabel#sectionTitle { font-size: 11pt; font-weight: 600; color: #a78bfa; }

    QFrame#card { background: #252738; border: 1px solid #3b3f5c; border-radius: 10px; }
    QLabel#cardTitle { color: #9a9cb8; font-size: 9pt; }
    QLabel#cardValue { color: #e4e5f1; font-size: 18pt; font-weight: 600; }

    QLabel#statusOk, QLabel#statusError {
      border-radius: 9px; padding: 3px 10px; font-size: 9pt; font-weight: 600; }
    QLabel#statusOk { background: #1f3b36; color: #34d399; }
    QLabel#statusError { background: #3f2430; color: #f87171; }

    QTabWidget::pane { border: 1px solid #3b3f5c; border-radius: 8px; top: -1px; }
    QTabBar::tab { background: #252738; color: #9a9cb8; padding: 8px 16px;
                   border: 1px solid #3b3f5c; border-bottom: none;
                   border-top-left-radius: 8px; border-top-right-radius: 8px; margin-right: 2px; }
    QTabBar::tab:selected { background: #8b5cf6; color: white; border-color: #8b5cf6; }
    QTabBar::tab:hover:!selected { background: #2e3147; color: #e4e5f1; }

    QTableWidget { background: #252738; alternate-background-color: #2a2d42;
                   border: 1px solid #3b3f5c; border-radius: 8px; gridline-color: #3b3f5c;
                   selection-background-color: #4c3d8f; selection-color: white; }
    QHeaderView::section { background: #2e3147; color: #a78bfa; padding: 6px;
                           border: none; border-bottom: 1px solid #3b3f5c; font-weight: 600; }

    QPushButton { background: #3b82f6; color: white; border: none; border-radius: 7px;
                  padding: 7px 14px; font-weight: 600; }
    QPushButton:hover { background: #60a5fa; }
    QPushButton:disabled { background: #3b3f5c; color: #7c7f9c; }
    QPushButton#primary { background: #8b5cf6; }
    QPushButton#primary:hover { background: #a78bfa; }
    QPushButton#secondary { background: #3b3f5c; }
    QPushButton#secondary:hover { background: #4a4f72; }

    QProgressBar { background: #2e3147; border: 1px solid #3b3f5c; border-radius: 8px;
                   height: 22px; text-align: center; color: white; }
    QProgressBar::chunk { border-radius: 7px;
                          background: qlineargradient(x1:0, y1:0, x2:1, y2:0,
                                                      stop:0 #8b5cf6, stop:1 #3b82f6); }

    QStatusBar { background: #252738; color: #9a9cb8; border-top: 1px solid #3b3f5c; }
    QMessageBox { background: #252738; }
    QMenu { background: #252738; border: 1px solid #3b3f5c; }
    QMenu::item:selected { background: #8b5cf6; }
    QToolTip { background: #2e3147; color: #e4e5f1; border: 1px solid #8b5cf6; }
  )CSS");
}

}  // namespace theme
