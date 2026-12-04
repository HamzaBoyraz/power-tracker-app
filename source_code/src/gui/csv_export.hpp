#pragma once

// Writes the collected data as CSV files (for the technical report and tests):
//   powertracker_sistem_dakikalik.csv   last 24 h, one row per minute
//   powertracker_saatlik.csv            last 24 h, energy per hour (plugged in / battery)
//   powertracker_uygulamalar_7gun.csv   energy per application, last 7 days
//   powertracker_surecler_anlik.csv     every process right now
// CSV = comma separated values; opens in LibreOffice Calc / Excel.

#include <QString>

class TrackerClient;

// returns true on success; message says what was written (or what failed)
bool exportCsv(TrackerClient& client, const QString& directory, QString& message);
