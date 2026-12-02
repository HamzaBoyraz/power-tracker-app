# Pardus PowerTracker

Pardus sistemler için geliştirilmiş, uygulama ve süreç bazlı güç ve pil tüketimi izleyicisi.

> Bu README geliştirme sürecinde güncellenmektedir. Tam kurulum ve kullanım talimatları
> paketleme aşamasında tamamlanacaktır.

## Teslim Klasörü Yapısı

```
.
├── source_code/          Uygulamanın tüm kaynak kodu
│   ├── meson.build       Ana derleme dosyası
│   ├── meson.options     Derleme seçenekleri (ör. build_gui)
│   ├── src/
│   │   ├── daemon/       Root yetkili arka plan servisi (power-tracker-daemon)
│   │   ├── gui/          Qt6 masaüstü arayüzü (power-tracker-gui)
│   │   └── common/       Daemon ve arayüzün ortak veri yapıları ve D-Bus sabitleri
│   ├── data/             systemd servis dosyası, D-Bus politikası, .desktop başlatıcısı
│   └── docs/             Geliştirme sürecindeki ara dokümanlar
├── README.md             Bu dosya: kurulum ve çalıştırma talimatları
├── technical_report.pdf  Teknik rapor (teslimden önce eklenecek)
└── VIDEO_LINK.txt        Demo videosunun bağlantısı
```

## Mimari

* **`source_code/src/daemon/`**: Root yetkisiyle çalışan arka plan servisi (`power-tracker-daemon`). Donanım sayaçlarını (RAPL/ACPI) ve `/proc` ağacını okuyarak SQLite veritabanına kaydeder.
* **`source_code/src/gui/`**: Kullanıcı oturumunda çalışan Qt6 masaüstü arayüzü (`power-tracker-gui`). Tüketim grafiklerini sunar ve süreçlere müdahale komutları (`SIGSTOP`, `renice`) gönderir.
* **`source_code/src/common/`**: Daemon ve GUI arasındaki D-Bus haberleşme sabitleri ve ortak veri yapıları.
* **`source_code/data/`**: Sistem kurulumu için `systemd` servis tanımı, System D-Bus politika dosyası ve uygulama menüsü başlatıcısı.

## Gereksinimler

* Hedef sistem: **Pardus 25** (Debian 13 tabanlı diğer dağıtımlarda da çalışması beklenir)
* C++20 derleyici, Meson, Ninja, Qt6 (Widgets, DBus, Charts), SQLite3, libsystemd

### Bağımlılıkların Kurulumu (Pardus 25)

```bash
sudo apt update
sudo apt install g++ pkg-config meson ninja-build libsqlite3-dev sqlite3 \
                 libsystemd-dev qt6-base-dev qt6-charts-dev
```

Test için ek araç:

```bash
sudo apt install stress-ng
```

## Derleme

```bash
cd source_code
meson setup build                 # yalnızca daemon
# veya arayüz ile birlikte:
meson setup build -Dbuild_gui=true
meson compile -C build
```

## Çalıştırma (geliştirme sırasında)

```bash
# Daemon (RAPL sayaçlarını okuyabilmek için root gerekir)
sudo ./build/src/daemon/power-tracker-daemon --db /tmp/power.db

# Arayüz
./build/src/gui/power-tracker-gui
```
