#include "processes_tab.hpp"

#include <pwd.h>     // getpwuid: uid -> user name
#include <unistd.h>  // getuid

#include <QApplication>
#include <QCheckBox>
#include <QClipboard>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QScrollBar>
#include <QSignalBlocker>
#include <QTreeWidget>
#include <QVBoxLayout>

#include <algorithm>

#include "process_actions.hpp"
#include "theme.hpp"
#include "widgets.hpp"

namespace {

enum Column { kPid, kName, kApp, kUser, kState, kNice, kCpu, kWatts, kEnergy, kMemory, kColumns };

QString stateText(QChar s) {
  switch (s.unicode()) {
    case 'R': return QStringLiteral("Çalışıyor");
    case 'S': return QStringLiteral("Uyuyor");
    case 'D': return QStringLiteral("G/Ç bekliyor");
    case 'T': case 't': return QStringLiteral("Donduruldu");
    case 'Z': return QStringLiteral("Zombi");
    case 'I': return QStringLiteral("Boşta");
    default: return QString(s);
  }
}

bool isStopped(QChar s) { return s == QChar('T') || s == QChar('t'); }

}  // namespace

ProcessesTab::ProcessesTab(ProcessActions& actions, QWidget* parent)
    : QWidget(parent), actions_(actions) {
  auto* root = new QVBoxLayout(this);
  root->setContentsMargins(16, 14, 16, 12);
  root->setSpacing(10);

  auto* toolbar = new QHBoxLayout;
  search_ = new QLineEdit;
  search_->setPlaceholderText(QStringLiteral("Süreç adı, uygulama veya PID ara"));
  search_->setClearButtonEnabled(true);
  search_->setMaximumWidth(320);
  onlyMine_ = new QCheckBox(QStringLiteral("Yalnızca benim süreçlerim"));
  onlyMine_->setChecked(true);
  treeView_ = new QCheckBox(QStringLiteral("Ağaç görünümü (üst–alt süreç)"));
  countLabel_ = new QLabel;
  countLabel_->setObjectName(QStringLiteral("muted"));
  toolbar->addWidget(search_);
  toolbar->addWidget(onlyMine_);
  toolbar->addWidget(treeView_);
  toolbar->addStretch();
  toolbar->addWidget(countLabel_);
  root->addLayout(toolbar);

  tree_ = new QTreeWidget;
  tree_->setColumnCount(kColumns);
  tree_->setHeaderLabels({QStringLiteral("PID"), QStringLiteral("Süreç"), QStringLiteral("Uygulama"),
                          QStringLiteral("Kullanıcı"), QStringLiteral("Durum"), QStringLiteral("Nice"),
                          QStringLiteral("CPU"), QStringLiteral("Güç"), QStringLiteral("Enerji"),
                          QStringLiteral("Bellek")});
  tree_->setRootIsDecorated(false);
  tree_->setAlternatingRowColors(true);
  tree_->setUniformRowHeights(true);
  tree_->setSelectionMode(QAbstractItemView::SingleSelection);
  tree_->setContextMenuPolicy(Qt::CustomContextMenu);
  tree_->header()->setStretchLastSection(false);
  tree_->header()->setSectionResizeMode(QHeaderView::ResizeToContents);
  tree_->header()->setSectionResizeMode(kName, QHeaderView::Stretch);
  root->addWidget(tree_, 1);

  auto* hint = new QLabel(QStringLiteral(
      "Sağ tık: dondur, devam ettir, önceliği düşür. Güç, işlemcinin harcadığı enerjinin "
      "süreçlerin CPU payına göre paylaştırılmasıyla bulunur."));
  hint->setObjectName(QStringLiteral("hint"));
  hint->setWordWrap(true);
  root->addWidget(hint);

  connect(search_, &QLineEdit::textChanged, this, [this] { rebuild(); });
  connect(onlyMine_, &QCheckBox::toggled, this, [this] { rebuild(); });
  connect(treeView_, &QCheckBox::toggled, this, [this](bool on) {
    tree_->setRootIsDecorated(on);
    rebuild();
  });
  connect(tree_, &QTreeWidget::customContextMenuRequested, this,
          [this](const QPoint& pos) { showContextMenu(pos); });
  connect(tree_, &QTreeWidget::itemCollapsed, this, [this](QTreeWidgetItem* item) {
    collapsed_.insert(item->data(kPid, Qt::UserRole).toInt());
  });
  connect(tree_, &QTreeWidget::itemExpanded, this, [this](QTreeWidgetItem* item) {
    collapsed_.remove(item->data(kPid, Qt::UserRole).toInt());
  });
  theme::onChanged([this] { rebuild(); });
}

QString ProcessesTab::userName(uint uid) {
  static QHash<uint, QString> cache;
  auto it = cache.find(uid);
  if (it != cache.end()) return it.value();
  const passwd* pw = getpwuid(uid);
  const QString name = pw ? QString::fromLocal8Bit(pw->pw_name) : QString::number(uid);
  cache.insert(uid, name);
  return name;
}

void ProcessesTab::setProcesses(const QList<ProcessInfo>& processes) {
  processes_ = processes;
  // don't rebuild while the user looks at the menu or the tab is hidden
  if (!menuOpen_ && isVisible()) rebuild();
}

QTreeWidgetItem* ProcessesTab::makeItem(const ProcessInfo& p) {
  const auto& pal = theme::current();
  auto* item = new QTreeWidgetItem;
  item->setData(kPid, Qt::UserRole, p.pid);
  item->setText(kPid, QString::number(p.pid));
  item->setText(kName, p.name);
  item->setText(kApp, p.app);
  item->setText(kUser, userName(p.uid));
  item->setText(kState, stateText(p.state));
  item->setText(kNice, QString::number(p.nice));
  item->setText(kCpu, formatPercent(p.cpuPercent, 1));
  item->setText(kWatts, formatWatts(p.watts));
  item->setText(kEnergy, p.energyJoules >= 1000 ? QString::number(p.energyJoules / 1000.0, 'f', 1)
                                                         .replace('.', ',') + QStringLiteral(" kJ")
                                                : QString::number(p.energyJoules, 'f', 0) +
                                                      QStringLiteral(" J"));
  item->setText(kMemory, formatMemory(p.rssKib));
  for (int c : {kPid, kNice, kCpu, kWatts, kEnergy, kMemory}) {
    item->setTextAlignment(c, Qt::AlignRight | Qt::AlignVCenter);
  }
  item->setForeground(kPid, pal.muted);
  item->setForeground(kUser, pal.muted);
  if (isStopped(p.state)) {
    item->setForeground(kState, pal.chipPurpleText);
    QFont f = item->font(kState);
    f.setBold(true);
    item->setFont(kState, f);
  } else {
    item->setForeground(kState, p.state == QChar('R') ? pal.blueText : pal.muted);
  }
  if (p.watts <= 0.0) item->setForeground(kWatts, pal.muted);
  return item;
}

void ProcessesTab::rebuild() {
  const uint me = getuid();
  const QString filter = search_->text().trimmed();

  QList<const ProcessInfo*> shown;
  for (const auto& p : processes_) {
    if (onlyMine_->isChecked() && p.uid != me) continue;
    if (!filter.isEmpty() && !p.name.contains(filter, Qt::CaseInsensitive) &&
        !p.app.contains(filter, Qt::CaseInsensitive) && QString::number(p.pid) != filter) {
      continue;
    }
    shown.append(&p);
  }
  // biggest consumers first (also the order of children in tree view)
  std::stable_sort(shown.begin(), shown.end(), [](const ProcessInfo* a, const ProcessInfo* b) {
    if (a->watts != b->watts) return a->watts > b->watts;
    return a->pid < b->pid;
  });

  int stopped = 0;
  for (const auto* p : shown) stopped += isStopped(p->state) ? 1 : 0;
  countLabel_->setText(QStringLiteral("%1 süreç · %2 donduruldu").arg(shown.size()).arg(stopped));

  // remember selection and scroll position, then rebuild
  int selectedPid = -1;
  if (auto* cur = tree_->currentItem()) selectedPid = cur->data(kPid, Qt::UserRole).toInt();
  const int scroll = tree_->verticalScrollBar()->value();

  const QSignalBlocker blocker(tree_);  // no itemCollapsed/Expanded while rebuilding
  tree_->setUpdatesEnabled(false);
  tree_->clear();

  QHash<int, QTreeWidgetItem*> items;
  for (const auto* p : shown) items.insert(p->pid, makeItem(*p));

  QTreeWidgetItem* toSelect = nullptr;
  for (const auto* p : shown) {
    QTreeWidgetItem* item = items.value(p->pid);
    QTreeWidgetItem* parentItem = treeView_->isChecked() ? items.value(p->ppid, nullptr) : nullptr;
    if (parentItem != nullptr) parentItem->addChild(item);
    else tree_->addTopLevelItem(item);
    if (p->pid == selectedPid) toSelect = item;
  }
  if (treeView_->isChecked()) {
    tree_->expandAll();
    for (auto it = items.cbegin(); it != items.cend(); ++it) {
      if (collapsed_.contains(it.key())) it.value()->setExpanded(false);
    }
  }
  if (toSelect) tree_->setCurrentItem(toSelect);
  tree_->setUpdatesEnabled(true);
  tree_->verticalScrollBar()->setValue(scroll);
}

void ProcessesTab::showContextMenu(const QPoint& pos) {
  QTreeWidgetItem* item = tree_->itemAt(pos);
  if (item == nullptr) return;
  tree_->setCurrentItem(item);
  const int pid = item->data(kPid, Qt::UserRole).toInt();
  const ProcessInfo* proc = nullptr;
  for (const auto& p : processes_) {
    if (p.pid == pid) proc = &p;
  }
  if (proc == nullptr) return;
  const ProcessInfo info = *proc;  // copy: the list may change while the menu is open
  const QString label = QStringLiteral("%1 (PID %2)").arg(info.name).arg(info.pid);

  QMenu menu(this);
  QAction* title = menu.addAction(label);
  title->setEnabled(false);
  menu.addSeparator();
  actions_.addToMenu(&menu, {info.pid}, label, isStopped(info.state), !isStopped(info.state));
  menu.addSeparator();
  QAction* showApp = menu.addAction(QStringLiteral("Uygulamasını göster (%1)").arg(info.app));
  connect(showApp, &QAction::triggered, this, [this, info] {
    if (showApp_) showApp_(info.app);
  });
  QAction* copy = menu.addAction(QStringLiteral("PID'yi kopyala"));
  connect(copy, &QAction::triggered, this,
          [info] { QGuiApplication::clipboard()->setText(QString::number(info.pid)); });

  menuOpen_ = true;
  menu.exec(tree_->viewport()->mapToGlobal(pos));
  menuOpen_ = false;
  rebuild();  // show the new state right away
}
