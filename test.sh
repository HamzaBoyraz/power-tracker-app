#!/usr/bin/env bash
# Pardus PowerTracker vs PowerTOP — Kısa Pilde Güç Karşılaştırma Testi
# Kullanım:
#   sudo ./test.sh           (mevcut açık uygulamaları ölçer)
#   sudo ./test.sh --stress  (20 sn stress-ng yükü ile ölçer)

set -euo pipefail

DURATION=20
USE_STRESS=false
if [[ "${1:-}" == "--stress" ]]; then
  USE_STRESS=true
fi

if [[ "$EUID" -ne 0 ]]; then
  echo "Hata: RAPL ve powertop için root yetkisi gerekir. Kullanım: sudo $0 [--stress]"
  exit 1
fi

ON_BATTERY=false
for bat in /sys/class/power_supply/BAT*/status; do
  if [[ -f "$bat" ]] && [[ "$(cat "$bat")" == "Discharging" ]]; then
    ON_BATTERY=true
    break
  fi
done
if [[ "$ON_BATTERY" == false ]]; then
  echo "Hata: Cihaz şu an pilde değil. Testi çalıştırmak için şarj kablosunu çıkarın."
  exit 1
fi

for cmd in powertop sqlite3 awk; do
  if ! command -v "$cmd" >/dev/null 2>&1; then
    echo "Hata: '$cmd' kurulu değil (sudo apt install $cmd)."
    exit 1
  fi
done

DAEMON_BIN=""
for candidate in "./build/src/daemon/power-tracker-daemon" \
                 "./source_code/build/src/daemon/power-tracker-daemon" \
                 "$(command -v power-tracker-daemon || true)"; do
  if [[ -n "$candidate" && -x "$candidate" ]]; then
    DAEMON_BIN="$candidate"
    break
  fi
done
if [[ -z "$DAEMON_BIN" ]]; then
  echo "Hata: power-tracker-daemon bulunamadı."
  exit 1
fi

TMP_DB="$(mktemp /tmp/pt_test_XXXX.db)"
TMP_CSV="$(mktemp /tmp/pt_powertop_XXXX.csv)"
DAEMON_PID=""
STRESS_PID=""

cleanup() {
  [[ -n "$STRESS_PID" ]] && kill "$STRESS_PID" 2>/dev/null || true
  [[ -n "$DAEMON_PID" ]] && kill -INT "$DAEMON_PID" 2>/dev/null || true
  rm -f "$TMP_DB" "${TMP_DB}-wal" "${TMP_DB}-shm" "$TMP_CSV"
}
trap cleanup EXIT

if [[ "$USE_STRESS" == true ]]; then
  if ! command -v stress-ng >/dev/null 2>&1; then
    echo "Hata: --stress için 'stress-ng' kurulu olmalı (sudo apt install stress-ng)."
    exit 1
  fi
  stress-ng --cpu 2 --timeout "$((DURATION + 5))s" --quiet &
  STRESS_PID=$!
  sleep 1
fi

echo ">> Ölçüm başladı ($DURATION saniye, pilde)... Lütfen bekleyin."

"$DAEMON_BIN" --no-dbus --quiet --sample-interval 1 --flush-interval 5 --db "$TMP_DB" >/dev/null 2>&1 &
DAEMON_PID=$!

env LANGUAGE=C LANG=C LC_ALL=C powertop --csv="$TMP_CSV" --time="$DURATION" >/dev/null 2>&1

kill -INT "$DAEMON_PID" 2>/dev/null || true
wait "$DAEMON_PID" 2>/dev/null || true
DAEMON_PID=""

PT_BAT_W="$(sqlite3 "$TMP_DB" "SELECT COALESCE(printf('%.2f', AVG(battery_watts)), '0.00') FROM raw_system_samples WHERE battery_watts IS NOT NULL;")"
PT_TOP_APP="$(sqlite3 "$TMP_DB" "SELECT app_name FROM raw_process_samples GROUP BY app_name ORDER BY SUM(energy_joules) DESC LIMIT 1;")"

PTOP_BAT_W="$(awk '
  /discharge rate of/ {
    for (i = 1; i <= NF; i++) {
      if ($i ~ /^of:?$/ && (i+2) <= NF) {
        s = $(i+1); gsub(/,/, ".", s);
        val = s + 0; unit = $(i+2); gsub(/;/, "", unit);
        if (tolower(unit) ~ /^mw/) val /= 1000.0;
        printf "%.2f", val; exit;
      }
    }
  }' "$TMP_CSV")"

PTOP_TOP_APP="$(awk -F';' '
  /Overview of Software Power Consumers/ { in_tbl = 1; next }
  in_tbl && $6 ~ /Process/ {
    desc = $7; gsub(/^[ \t]+|[ \t]+$/, "", desc);
    print desc;
    exit;
  }' "$TMP_CSV")"

BAT_ERR="$(awk -v a="${PT_BAT_W:-0}" -v b="${PTOP_BAT_W:-0}" 'BEGIN {
  if (b > 0) printf "%.1f", ((a - b) < 0 ? (b - a) : (a - b)) / b * 100;
  else print "–";
}')"

echo
echo "=== Pardus PowerTracker vs PowerTOP Karşılaştırma Testi ($DURATION sn, Pilde) ==="
echo
echo "1) Toplam Pil Deşarj Gücü (Tüm Sistem):"
echo "   PowerTOP      : ${PTOP_BAT_W:-–} W"
echo "   PowerTracker  : ${PT_BAT_W:-–} W  (Sapma: %${BAT_ERR})"
echo
echo "2) En Çok Güç Tüketen Süreç / Uygulama:"
echo "   PowerTOP      : ${PTOP_TOP_APP:-–}"
echo "   PowerTracker  : ${PT_TOP_APP:-–}"
echo
