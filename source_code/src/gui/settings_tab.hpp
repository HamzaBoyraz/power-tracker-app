#pragma once

// "Ayarlar" tab: theme selection (Koyu / Açık / Sistemi izle) with a quick
// toggle button, and information about how data is collected.

#include <QWidget>

class QButtonGroup;
class QPushButton;
class TrackerClient;

class SettingsTab : public QWidget {
 public:
  explicit SettingsTab(TrackerClient& client, QWidget* parent = nullptr);

 private:
  void syncFromTheme();

  QButtonGroup* themeGroup_ = nullptr;
  QPushButton* quickToggle_ = nullptr;
  TrackerClient& client_;
};
