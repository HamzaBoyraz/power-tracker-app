# Pardus PowerTracker

Pardus sistemler için geliştirilmiş, uygulama ve süreç bazlı güç ve pil tüketimi izleyicisi.

## Proje Mimarisi ve Dizin Yapısı

Proje, iki ana bileşen ve ortak arayüzlerden oluşur:

* **`src/daemon/`**: Root yetkisiyle çalışan arka plan servisi (`power-tracker-daemon`). Donanım sayaçlarını (RAPL/ACPI) ve `/proc` ağacını okuyarak SQLite veritabanına kaydeder.
* **`src/gui/`**: Kullanıcı oturumunda çalışan Qt6 masaüstü arayüzü (`power-tracker-gui`). Tüketim grafiklerini sunar ve süreçlere müdahale komutları (`SIGSTOP`, `renice`) gönderir.
* **`src/common/`**: Daemon ve GUI arasındaki D-Bus haberleşme sabitleri ve ortak veri yapıları.
* **`data/`**: Sistem kurulumu için `systemd` servis tanımları ve System D-Bus politika dosyaları.

## Gereksinimler ve Derleme

Proje **C++**, **Qt6**, **SQLite3**, **D-Bus** ve **Meson/Ninja** derleme sistemi kullanır.

### Bağımlılıkların Kurulumu (Pardus 25 / Debian / Ubuntu)
```bash

# Pardus 25 ortamı için:
sudo apt install meson ninja-build libqt6dbus6 libsqlite3-dev libsystemd-dev qtbase6-dev

# Ubuntu ortamı için:
qt6-base-dev
