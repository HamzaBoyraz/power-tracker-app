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
meson setup build                    # yalnızca daemon
meson setup build -Dbuild_gui=true   # veya arayüz ile birlikte
meson compile -C build
```

## Daemon'u Çalıştırma

### a) Kurulum yapmadan (geliştirme sırasında)

```bash
# Kendi oturum veri yolunda yayınlar, root gerektirmez (RAPL yerine tahmin modu kullanılabilir)
./build/src/daemon/power-tracker-daemon --session-bus --db /tmp/power.db
```

### b) Sistem servisi olarak kurulum

```bash
sudo meson install -C build
sudo systemctl daemon-reload
sudo systemctl reload dbus
sudo systemctl enable --now power-tracker-daemon
systemctl status power-tracker-daemon
journalctl -u power-tracker-daemon -f      # servis logları
```

`meson install` şu dosyaları kurar:

| Dosya | Yer |
|---|---|
| `power-tracker-daemon` | `/usr/bin/` |
| `power-tracker-daemon.service` | `/usr/lib/systemd/system/` |
| `org.pardus.PowerTracker.conf` (D-Bus izinleri) | `/usr/share/dbus-1/system.d/` |
| Veritabanı | `/var/lib/powertracker/power.db` (servis ilk açılışta oluşturur) |

Kaldırmak için: `sudo systemctl disable --now power-tracker-daemon` ve ardından `sudo ninja -C build uninstall`.

## D-Bus Arayüzü

Daemon, sistem veri yolunda `org.pardus.PowerTracker` adıyla yayın yapar
(nesne: `/org/pardus/PowerTracker`, arayüz: `org.pardus.PowerTracker1`).
Metotların tam listesi `source_code/src/common/dbus_names.hpp` dosyasındadır.

Terminalden deneme (`--session-bus` ile çalıştırdıysanız `--system` yerine `--user` yazın):

```bash
B="busctl --system call org.pardus.PowerTracker /org/pardus/PowerTracker org.pardus.PowerTracker1"

busctl --system introspect org.pardus.PowerTracker /org/pardus/PowerTracker   # metot listesi
$B GetSnapshot                 # anlık güç ve en çok tüketen 15 süreç
$B GetAppUsage s 24h           # son 24 saat (uygulama, joule, saniye)
$B GetAppUsage s session       # son şarjdan beri
$B GetAppUsage s week          # son 7 gün
$B GetSessionInfo              # pil oturumu bilgisi
$B FreezeProcess i <PID>       # SIGSTOP
$B ResumeProcess i <PID>       # SIGCONT
$B SetProcessPriority ii <PID> 10   # renice
```

Güvenlik kuralları: Normal kullanıcı yalnızca kendi süreçlerine müdahale edebilir ve
önceliği yalnızca düşürebilir (nice değerini artırabilir). PID 1, çekirdek iş parçacıkları,
masaüstünü dondurabilecek kritik süreçler (Xorg, xfwm4 vb.) ve servisin kendisi korunur.
