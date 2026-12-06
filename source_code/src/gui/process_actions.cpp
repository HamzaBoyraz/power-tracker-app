#include "process_actions.hpp"

#include <QAction>
#include <QMenu>
#include <QMessageBox>
#include <QWidget>

#include <algorithm>

#include "tracker_client.hpp"

namespace {

// runs one request per PID and summarizes the result
struct BatchResult {
  int ok = 0;
  int failed = 0;
  qint64 totalMs = 0;
  qint64 maxMs = 0;
  QString lastMessage;
  QString firstError;
};

template <typename Fn>
BatchResult runBatch(const QList<int>& pids, Fn&& request) {
  BatchResult r;
  for (const int pid : pids) {
    const ControlReply reply = request(pid);
    r.totalMs += reply.elapsedMs;
    r.maxMs = std::max(r.maxMs, reply.elapsedMs);
    if (reply.ok) {
      ++r.ok;
      r.lastMessage = reply.message;
    } else {
      ++r.failed;
      if (r.firstError.isEmpty()) r.firstError = reply.message;
    }
  }
  return r;
}

}  // namespace

ProcessActions::ProcessActions(TrackerClient& client, QWidget* dialogParent, Report report)
    : client_(client), dialogParent_(dialogParent), report_(std::move(report)) {}

void ProcessActions::freeze(const QList<int>& pids, const QString& label) {
  if (pids.isEmpty()) return;
  const auto answer = QMessageBox::question(
      dialogParent_, QStringLiteral("Dondur"),
      QStringLiteral("<b>%1</b> dondurulacak.<br><br>"
                     "• Süreç <b>kapatılmaz</b>; işlemci kullanımı durur, güç tüketimi düşer.<br>"
                     "• Penceresi varsa siz devam ettirene kadar yanıt vermez.<br>"
                     "• Kaydedilmemiş veri kaybolmaz.<br><br>"
                     "Geri almak için: sağ tık → <b>Devam Ettir</b>.<br><br>Devam edilsin mi?")
          .arg(label.toHtmlEscaped()),
      QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
  if (answer != QMessageBox::Yes) return;

  const BatchResult r = runBatch(pids, [this](int pid) { return client_.freeze(pid); });
  if (pids.size() == 1) {
    report_(QStringLiteral("%1  (toplam yanıt süresi: %2 ms)")
                .arg(r.ok ? r.lastMessage : r.firstError)
                .arg(r.totalMs));
  } else {
    report_(QStringLiteral("%1: %2/%3 süreç donduruldu  (en uzun yanıt: %4 ms)")
                .arg(label)
                .arg(r.ok)
                .arg(pids.size())
                .arg(r.maxMs));
  }
  if (r.failed > 0 && r.ok == 0) {
    QMessageBox::warning(dialogParent_, QStringLiteral("İşlem yapılamadı"), r.firstError);
  }
}

void ProcessActions::resume(const QList<int>& pids, const QString& label) {
  if (pids.isEmpty()) return;
  const BatchResult r = runBatch(pids, [this](int pid) { return client_.resume(pid); });
  if (pids.size() == 1) {
    report_(QStringLiteral("%1  (toplam yanıt süresi: %2 ms)")
                .arg(r.ok ? r.lastMessage : r.firstError)
                .arg(r.totalMs));
  } else {
    report_(QStringLiteral("%1: %2/%3 süreç yeniden çalışıyor").arg(label).arg(r.ok).arg(pids.size()));
  }
  if (r.failed > 0 && r.ok == 0) {
    QMessageBox::warning(dialogParent_, QStringLiteral("İşlem yapılamadı"), r.firstError);
  }
}

void ProcessActions::setNice(const QList<int>& pids, int niceValue, const QString& label) {
  if (pids.isEmpty()) return;
  const BatchResult r =
      runBatch(pids, [this, niceValue](int pid) { return client_.setPriority(pid, niceValue); });
  if (pids.size() == 1) {
    report_(QStringLiteral("%1  (toplam yanıt süresi: %2 ms)")
                .arg(r.ok ? r.lastMessage : r.firstError)
                .arg(r.totalMs));
  } else {
    report_(QStringLiteral("%1: %2/%3 sürecin önceliği nice %4 yapıldı")
                .arg(label)
                .arg(r.ok)
                .arg(pids.size())
                .arg(niceValue));
  }
  if (r.failed > 0 && r.ok == 0) {
    QMessageBox::warning(dialogParent_, QStringLiteral("İşlem yapılamadı"), r.firstError);
  }
}

void ProcessActions::addToMenu(QMenu* menu, const QList<int>& pids, const QString& label,
                               bool anyStopped, bool anyRunning) {
  QAction* freezeAction = menu->addAction(QStringLiteral("Dondur  (SIGSTOP)"));
  freezeAction->setEnabled(anyRunning);
  QObject::connect(freezeAction, &QAction::triggered, menu, [this, pids, label] { freeze(pids, label); });

  QAction* resumeAction = menu->addAction(QStringLiteral("Devam Ettir  (SIGCONT)"));
  resumeAction->setEnabled(anyStopped);
  QObject::connect(resumeAction, &QAction::triggered, menu, [this, pids, label] { resume(pids, label); });

  menu->addSeparator();
  QMenu* nice = menu->addMenu(QStringLiteral("Önceliği düşür (renice)"));
  const struct { const char* text; int value; } levels[] = {
      {"Normal  (nice 0)", 0}, {"Biraz düşük  (nice 5)", 5}, {"Düşük  (nice 10)", 10}, {"En düşük  (nice 19)", 19}};
  for (const auto& level : levels) {
    QAction* a = nice->addAction(QString::fromUtf8(level.text));
    const int value = level.value;
    QObject::connect(a, &QAction::triggered, menu,
                     [this, pids, label, value] { setNice(pids, value, label); });
  }
}
