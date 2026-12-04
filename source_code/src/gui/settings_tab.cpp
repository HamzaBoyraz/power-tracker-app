#include "settings_tab.hpp"

#include <QButtonGroup>
#include <QCheckBox>
#include <QFileDialog>
#include <QMessageBox>
#include <QSpinBox>
#include <QStandardPaths>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QPixmap>
#include <QPushButton>
#include <QToolButton>
#include <QVBoxLayout>

#include "csv_export.hpp"
#include "notifier.hpp"
#include "theme.hpp"
#include "tracker_client.hpp"
#include "widgets.hpp"

namespace {

// small drawing of the window in a palette, used as the theme card picture.
// "System" is drawn half dark, half light.
QPixmap themePreview(const theme::Palette& left, const theme::Palette& right) {
  const int w = 150, h = 84;
  QPixmap pix(w, h);
  pix.fill(Qt::transparent);
  QPainter p(&pix);
  p.setRenderHint(QPainter::Antialiasing);
  for (int half = 0; half < 2; ++half) {
    const theme::Palette& pal = half == 0 ? left : right;
    p.save();
    p.setClipRect(QRect(half * w / 2, 0, w / 2 + 1, h));
    p.setPen(QPen(pal.border, 1));
    p.setBrush(pal.bg);
    p.drawRoundedRect(QRectF(0.5, 0.5, w - 1, h - 1), 7, 7);
    p.setPen(Qt::NoPen);
    p.setBrush(pal.accent);
    p.drawRoundedRect(QRectF(8, 8, 30, 8), 3, 3);
    p.setBrush(pal.border);
    p.drawRoundedRect(QRectF(42, 8, 24, 8), 3, 3);
    p.drawRoundedRect(QRectF(70, 8, 24, 8), 3, 3);
    p.setBrush(pal.surface);
    p.drawRoundedRect(QRectF(8, 22, w - 16, h - 30), 5, 5);
    const double heights[] = {0.4, 0.75, 0.55, 0.9, 0.6, 0.8};
    for (int i = 0; i < 6; ++i) {
      const double bh = (h - 42) * heights[i];
      p.setBrush(i % 3 == 2 ? pal.histBattery : (i % 2 ? pal.series.at(1) : pal.series.at(0)));
      p.drawRoundedRect(QRectF(16 + i * 20, h - 14 - bh, 14, bh), 2, 2);
    }
    p.restore();
  }
  return pix;
}

QFrame* section(const QString& title, const QString& subtitle, QVBoxLayout*& body) {
  QFrame* panel = makePanel(title);
  body = static_cast<QVBoxLayout*>(panel->layout());
  if (!subtitle.isEmpty()) {
    auto* sub = new QLabel(subtitle);
    sub->setObjectName(QStringLiteral("muted"));
    sub->setWordWrap(true);
    body->addWidget(sub);
  }
  return panel;
}

QWidget* infoRow(const QString& name, const QString& value) {
  auto* w = new QWidget;
  auto* l = new QHBoxLayout(w);
  l->setContentsMargins(0, 2, 0, 2);
  l->addWidget(new QLabel(name));
  l->addStretch();
  auto* v = new QLabel(value);
  v->setObjectName(QStringLiteral("muted"));
  l->addWidget(v);
  return w;
}

}  // namespace

SettingsTab::SettingsTab(TrackerClient& client, QWidget* parent) : QWidget(parent), client_(client) {
  auto* root = new QHBoxLayout(this);
  root->setContentsMargins(16, 16, 16, 12);
  root->setSpacing(14);

  auto* left = new QVBoxLayout;
  QVBoxLayout* appearance = nullptr;
  left->addWidget(section(QStringLiteral("Görünüm"),
                          QStringLiteral("Tema anında değişir ve bir sonraki açılışta da hatırlanır."),
                          appearance));
  auto* cards = new QHBoxLayout;
  cards->setSpacing(10);
  themeGroup_ = new QButtonGroup(this);
  const struct {
    theme::Mode mode;
    const char* label;
    const char* note;
  } options[] = {
      {theme::Mode::Dark, "Koyu", "Gri-lacivert zemin, canlı mor ve mavi"},
      {theme::Mode::Light, "Açık", "Açık gri zemin, yumuşak pastel tonlar"},
      {theme::Mode::System, "Sistemi izle", "Pardus'un açık/koyu tema ayarına uyar"},
  };
  for (const auto& o : options) {
    auto* card = new QToolButton;
    card->setObjectName(QStringLiteral("themeCard"));
    card->setCheckable(true);
    card->setToolButtonStyle(Qt::ToolButtonTextUnderIcon);
    card->setText(QString::fromUtf8(o.label) + QStringLiteral("\n") + QString::fromUtf8(o.note));
    const bool system = o.mode == theme::Mode::System;
    const auto& a = o.mode == theme::Mode::Light ? theme::light() : theme::dark();
    const auto& b = system ? theme::light() : a;
    card->setIcon(QIcon(themePreview(a, b)));
    card->setIconSize(QSize(150, 84));
    card->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    card->setCursor(Qt::PointingHandCursor);
    themeGroup_->addButton(card, static_cast<int>(o.mode));
    cards->addWidget(card);
  }
  appearance->addLayout(cards);

  auto* quickRow = new QHBoxLayout;
  auto* quickText = new QVBoxLayout;
  quickText->addWidget(new QLabel(QStringLiteral("Hızlı geçiş")));
  auto* quickNote = new QLabel(QStringLiteral("Sistem tepsisi menüsünde de aynı seçenek bulunur"));
  quickNote->setObjectName(QStringLiteral("muted"));
  quickText->addWidget(quickNote);
  quickRow->addLayout(quickText);
  quickRow->addStretch();
  quickToggle_ = new QPushButton;
  quickToggle_->setObjectName(QStringLiteral("soft"));
  quickToggle_->setCursor(Qt::PointingHandCursor);
  quickRow->addWidget(quickToggle_);
  appearance->addLayout(quickRow);

  // notifications
  QVBoxLayout* notify = nullptr;
  left->addWidget(section(QStringLiteral("Bildirimler"),
                          QStringLiteral("Bildirimler sistem tepsisinden gösterilir; tıklayınca ilgili uygulama açılır."),
                          notify));
  const NotifySettings ns = NotifySettings::load();
  auto* enabled = new QCheckBox(QStringLiteral("Bildirimleri göster"));
  QFont bold = enabled->font();
  bold.setBold(true);
  enabled->setFont(bold);
  enabled->setChecked(ns.enabled);
  notify->addWidget(enabled);
  auto* notifyOptions = new QWidget;  // the detailed options, greyed out when switched off
  auto* optionsLayout = new QVBoxLayout(notifyOptions);
  optionsLayout->setContentsMargins(22, 0, 0, 0);
  auto* highRow = new QHBoxLayout;
  auto* high = new QCheckBox(QStringLiteral("Yüksek tüketim bildirimi: bir uygulama 5 dakika boyunca ortalama"));
  high->setChecked(ns.highUsage);
  auto* threshold = new QSpinBox;
  threshold->setRange(2, 100);
  threshold->setSuffix(QStringLiteral(" W"));
  threshold->setValue(ns.thresholdWatts);
  highRow->addWidget(high);
  highRow->addWidget(threshold);
  highRow->addWidget(new QLabel(QStringLiteral("üzerinde harcarsa")));
  highRow->addStretch();
  optionsLayout->addLayout(highRow);
  auto* low = new QCheckBox(QStringLiteral("Pil %20'nin altına inince uyar ve en çok tüketen 3 uygulamayı göster"));
  low->setChecked(ns.lowBattery);
  optionsLayout->addWidget(low);
  notify->addWidget(notifyOptions);
  notifyOptions->setEnabled(ns.enabled);
  auto saveNotify = [enabled, high, threshold, low] {
    NotifySettings s;
    s.enabled = enabled->isChecked();
    s.highUsage = high->isChecked();
    s.thresholdWatts = threshold->value();
    s.lowBattery = low->isChecked();
    s.save();
  };
  connect(enabled, &QCheckBox::toggled, this, [notifyOptions, saveNotify](bool on) {
    notifyOptions->setEnabled(on);
    saveNotify();
  });
  connect(high, &QCheckBox::toggled, this, saveNotify);
  connect(low, &QCheckBox::toggled, this, saveNotify);
  connect(threshold, &QSpinBox::valueChanged, this, saveNotify);

  // start at login
  QVBoxLayout* startup = nullptr;
  left->addWidget(section(QStringLiteral("Başlangıç"), QString(), startup));
  auto* autoStart = new QCheckBox(QStringLiteral("Oturum açılınca sistem tepsisinde başlat (pencere açılmadan)"));
  autoStart->setChecked(autostart::isEnabled());
  startup->addWidget(autoStart);
  connect(autoStart, &QCheckBox::toggled, this, [this, autoStart](bool on) {
    if (!autostart::setEnabled(on)) {
      QMessageBox::warning(this, QStringLiteral("Başlangıç ayarı"),
                           QStringLiteral("~/.config/autostart klasörüne yazılamadı."));
      autoStart->setChecked(autostart::isEnabled());
    }
  });
  left->addStretch();
  root->addLayout(left, 6);

  auto* right = new QVBoxLayout;
  QVBoxLayout* data = nullptr;
  right->addWidget(section(QStringLiteral("Veri"), QString(), data));
  data->addWidget(infoRow(QStringLiteral("Ölçüm aralığı"), QStringLiteral("1 saniye")));
  data->addWidget(infoRow(QStringLiteral("Arayüz yenileme"), QStringLiteral("2 saniye")));
  data->addWidget(infoRow(QStringLiteral("Ham veri saklama"), QStringLiteral("24 saat")));
  data->addWidget(infoRow(QStringLiteral("Günlük özetler"), QStringLiteral("süresiz")));
  data->addWidget(infoRow(QStringLiteral("Veritabanı"), QStringLiteral("/var/lib/powertracker/power.db")));
  auto* csvRow = new QHBoxLayout;
  auto* csvText = new QLabel(QStringLiteral("Ölçümleri CSV olarak kaydet\n(rapor ve testler için)"));
  csvRow->addWidget(csvText);
  csvRow->addStretch();
  auto* csv = new QPushButton(QStringLiteral("CSV kaydet"));
  csv->setObjectName(QStringLiteral("soft"));
  csv->setCursor(Qt::PointingHandCursor);
  csvRow->addWidget(csv);
  data->addLayout(csvRow);
  connect(csv, &QPushButton::clicked, this, [this] {
    const QString dir = QFileDialog::getExistingDirectory(
        this, QStringLiteral("CSV dosyalarının kaydedileceği klasör"),
        QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation));
    if (dir.isEmpty()) return;
    QString message;
    if (exportCsv(client_, dir, message)) {
      QMessageBox::information(this, QStringLiteral("Dışa aktarıldı"), message);
    } else {
      QMessageBox::warning(this, QStringLiteral("Dışa aktarılamadı"), message);
    }
  });

  QVBoxLayout* about = nullptr;
  right->addWidget(section(QStringLiteral("Hakkında"),
                           QStringLiteral("Pardus PowerTracker · BİL461 İşletim Sistemleri projesi.\n"
                                          "Arka plan servisi (root) ölçer ve kaydeder; bu arayüz verileri "
                                          "D-Bus üzerinden alır."),
                           about));
  right->addStretch();
  root->addLayout(right, 4);

  connect(themeGroup_, &QButtonGroup::idClicked, this, [](int id) {
    theme::setMode(static_cast<theme::Mode>(id));
  });
  connect(quickToggle_, &QPushButton::clicked, this, [] {
    theme::setMode(theme::current().dark ? theme::Mode::Light : theme::Mode::Dark);
  });
  theme::onChanged([this] { syncFromTheme(); });
  syncFromTheme();
}

void SettingsTab::syncFromTheme() {
  if (auto* b = themeGroup_->button(static_cast<int>(theme::mode()))) b->setChecked(true);
  quickToggle_->setText(theme::current().dark ? QStringLiteral("Açık temaya geç")
                                              : QStringLiteral("Koyu temaya geç"));
}
