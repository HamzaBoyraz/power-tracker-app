#include "csv_export.hpp"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTextStream>

#include <functional>

#include "dbus_names.hpp"
#include "tracker_client.hpp"

namespace {

// numbers with a dot as decimal separator, so every spreadsheet reads them
QString n(double v, int decimals = 3) { return QString::number(v, 'f', decimals); }

QString when(qint64 t) {
  return QDateTime::fromSecsSinceEpoch(t).toString(QStringLiteral("yyyy-MM-dd HH:mm:ss"));
}

// a text cell: quoted, inner quotes doubled (CSV rule)
QString text(const QString& s) {
  QString q = s;
  q.replace(QLatin1Char('"'), QStringLiteral("\"\""));
  return QLatin1Char('"') + q + QLatin1Char('"');
}

bool writeFile(const QString& path, const std::function<void(QTextStream&)>& body) {
  QFile file(path);
  if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) return false;
  QTextStream out(&file);
  out.setEncoding(QStringConverter::Utf8);
  body(out);
  return out.status() == QTextStream::Ok;
}

}  // namespace

bool exportCsv(TrackerClient& client, const QString& directory, QString& message) {
  const QDir dir(directory);
  QStringList written;
  QStringList failed;

  if (const auto rows = client.systemMinutes()) {
    const QString path = dir.filePath(QStringLiteral("powertracker_sistem_dakikalik.csv"));
    const bool ok = writeFile(path, [&](QTextStream& out) {
      out << "dakika,cpu_watt_ort,pil_desarj_watt_ort,pil_yuzde_ort,ornek_sayisi\n";
      for (const auto& r : *rows) {
        out << when(r.minute) << ',' << n(r.cpuWatts) << ','
            << (r.batteryWatts >= 0 ? n(r.batteryWatts) : QString()) << ','
            << (r.batteryPercent >= 0 ? n(r.batteryPercent, 1) : QString()) << ',' << r.samples << '\n';
      }
    });
    (ok ? written : failed) << QFileInfo(path).fileName();
  }

  if (const auto buckets = client.hourlyEnergy(QString())) {
    const QString path = dir.filePath(QStringLiteral("powertracker_saatlik.csv"));
    const bool ok = writeFile(path, [&](QTextStream& out) {
      out << "saat_baslangic,prizde_joule,pilde_joule,toplam_wh\n";
      for (const auto& b : *buckets) {
        out << when(b.hourStart) << ',' << n(b.acJoules) << ',' << n(b.batteryJoules) << ','
            << n((b.acJoules + b.batteryJoules) / 3600.0, 4) << '\n';
      }
    });
    (ok ? written : failed) << QFileInfo(path).fileName();
  }

  if (const auto apps = client.appUsage(QString::fromLatin1(powertracker::dbus::kRangeWeek))) {
    const QString path = dir.filePath(QStringLiteral("powertracker_uygulamalar_7gun.csv"));
    const bool ok = writeFile(path, [&](QTextStream& out) {
      out << "uygulama,enerji_joule,enerji_wh,aktif_saniye\n";
      for (const auto& a : *apps) {
        out << text(a.name) << ',' << n(a.energyJoules) << ',' << n(a.energyJoules / 3600.0, 4) << ','
            << n(a.activeSeconds, 0) << '\n';
      }
    });
    (ok ? written : failed) << QFileInfo(path).fileName();
  }

  if (const auto procs = client.processes()) {
    const QString path = dir.filePath(QStringLiteral("powertracker_surecler_anlik.csv"));
    const bool ok = writeFile(path, [&](QTextStream& out) {
      out << "zaman,pid,ppid,surec,uygulama,uid,durum,nice,is_parcacigi,cpu_yuzde,watt,enerji_joule,bellek_kib\n";
      const QString now = when(QDateTime::currentSecsSinceEpoch());
      for (const auto& p : *procs) {
        out << now << ',' << p.pid << ',' << p.ppid << ',' << text(p.name) << ',' << text(p.app) << ','
            << p.uid << ',' << p.state << ',' << p.nice << ',' << p.threads << ',' << n(p.cpuPercent, 2)
            << ',' << n(p.watts, 4) << ',' << n(p.energyJoules, 2) << ',' << p.rssKib << '\n';
      }
    });
    (ok ? written : failed) << QFileInfo(path).fileName();
  }

  if (written.isEmpty()) {
    message = QStringLiteral("Dışa aktarma başarısız: ") +
              (failed.isEmpty() ? client.lastError() : QStringLiteral("dosyalar yazılamadı (%1)").arg(directory));
    return false;
  }
  message = QStringLiteral("%1 dosya kaydedildi: %2").arg(written.size()).arg(directory);
  if (!failed.isEmpty()) message += QStringLiteral(" (yazılamayanlar: %1)").arg(failed.join(QStringLiteral(", ")));
  return true;
}
