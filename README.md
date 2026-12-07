# Pardus PowerTracker

Pardus için uygulama ve süreç bazlı **güç ve pil tüketimi izleyicisi**.
Hangi uygulamanın işlemciyi ne kadar kullandığını ve pili ne kadar tükettiğini ölçer, geçmişi saklar,
grafiklerle gösterir ve kullanıcının gereksiz tüketimi durdurmasına izin verir.

BİL461 İşletim Sistemleri dersi projesi · Muhammed Mustafa Tekin, Hamza Boyraz

---

## Özellikler

- **Süreç bazlı güç ölçümü:** Toplam CPU gücü Intel/AMD **RAPL** donanım sayacından okunur. RAPL yoksa (örneğin sanal makinelerde) bir tahmin modeli kullanılır. Bu güç, `/proc` üzerinden okunan CPU sürelerine göre süreçlere paylaştırılır.
- **Uygulama gruplaması:** Süreçler **PID ağacı** ile uygulamalara bağlanır. Örneğin Firefox'un "Isolated Web Co" gibi alt süreçleri **firefox** uygulamasının altında toplanır.
- **Geçmiş:** Son 24 saat, son şarjdan beri ve son 7 gün için uygulama bazlı enerji tüketimi ve saatlik histogram.
- **Pil:** Doluluk, deşarj gücü, tahmini kalan süre, pil seviyesi grafiği, batarya sağlığı (SOH) ve yalnızca pilde harcanan enerjiyi gösteren uygulama bazlı pil kullanımı.
- **Süreç müdahalesi** (sağ tık menüsü):
  - Dondur (`SIGSTOP`)
  - Devam ettir (`SIGCONT`)
  - Öncelik (`renice`: nice 0 / 5 / 10 / 19)
- **Pil kısıtlamaları** (Android'deki gibi). Sadece cihaz pille çalışırken uygulanır:
  - **Sınırsız:** müdahale yok
  - **Optimize:** nice 10
  - **Kısıtlı:** nice 19 ve **cgroup v2** ile tek çekirdeğin en fazla %25'i
- **Bildirimler:**
  - Bir uygulama uzun süre yüksek güç harcarsa
  - Pil %20'nin altına inerse
- **Sistem tepsisi:** Pencere kapatılınca uygulama tepside çalışmaya devam eder; menüden tekrar açıldığında ikinci bir pencere açmak yerine mevcut pencereyi öne getirir.
- **Koyu ve açık tema:** Sistemin temasını izleme seçeneği de var.
- **CSV dışa aktarma:** Ölçümler rapor ve testler için CSV olarak kaydedilebilir.

## Sistem Gereksinimleri

- **Hedef işletim sistemi:** Pardus 25 (Debian 13 tabanlı, 64-bit). Diğer güncel Debian dağıtımlarında da kaynak koddan derlenebilir.
- **Çekirdek ve altyapı:** Linux çekirdeği **5.10+**, `systemd` ve `D-Bus` (CPU kısıtlaması için `cgroup v2`, Pardus 25'te varsayılan).
- **Donanım:** Gerçek güç ölçümü için Intel/AMD RAPL desteği ve dizüstü bilgisayarlarda ACPI pil arayüzü (`/sys/class/power_supply/BAT*`). Bunların bulunmadığı sistemlerde (ör. sanal makineler) <burada tahminin nasıl yapıldığını yaz>.

## Kurulum (önerilen: .deb paketi)

### 1. Derleme araçlarını ve kütüphaneleri kurun

```bash
sudo apt update
sudo apt install g++ pkg-config meson ninja-build dpkg-dev libsqlite3-dev libsystemd-dev qt6-base-dev
```

### 2. Paketi oluşturun ve kurun

```bash
# git clone https://github.com/HamzaBoyraz/power-tracker-app.git

cd source_code
./packaging/build-deb.sh
sudo apt install ./pardus-powertracker_*.deb
```

Kurulumdan sonra:
- Arka plan servisi (`power-tracker-daemon`) **otomatik başlar** ve açılışta kendiliğinden çalışır.
- **Pardus PowerTracker** uygulaması, kendi simgesiyle **uygulama menüsünde** (Sistem / İzleme) görünür. Simgeye tıklayınca pencere açılır.
- Masaüstüne kısayol koymak için: uygulama menüsünde simgeye sağ tıklayıp **"Masaüstüne ekle"** seçin
  ya da `cp /usr/share/applications/pardus-powertracker.desktop ~/Masaüstü/ && chmod +x ~/Masaüstü/pardus-powertracker.desktop`.

### Kaldırma

```bash
sudo apt remove pardus-powertracker    # programı kaldırır
sudo apt purge pardus-powertracker     # toplanan verileri de siler (/var/lib/powertracker)
```

## Kaynak koddan derleme (geliştirme)

```bash
cd source_code
meson setup build -Dbuild_gui=true
meson compile -C build

# Sisteme kurulum (servis, D-Bus izinleri, menü simgesi dahil)
sudo meson install -C build
sudo systemctl daemon-reload && sudo systemctl reload dbus
sudo systemctl enable --now power-tracker-daemon

# Arayüz
power-tracker-gui
```

Kurulum yapmadan denemek için (root gerektirmez, oturum veri yolunu kullanır):

```bash
./build/src/daemon/power-tracker-daemon --session-bus --db /tmp/power.db
./build/src/gui/power-tracker-gui --session-bus
```

| Daemon seçeneği | Anlamı |
|---|---|
| `--db <dosya>` | SQLite veritabanı (servis: `/var/lib/powertracker/power.db`) |
| `--sample-interval <sn>` | Ölçüm aralığı (varsayılan 1 sn) |
| `--flush-interval <sn>` | Diske yazma aralığı (varsayılan 30 sn) |
| `--session-bus` | Sistem yerine kullanıcı oturumu veri yolu (test) |
| `--no-dbus` | D-Bus olmadan yalnızca ölç ve kaydet |
| `--quiet` | Her ölçümde terminale tablo yazma |

| Arayüz seçeneği | Anlamı |
|---|---|
| `--hidden` | Pencere açmadan tepside başla |
| `--session-bus` | `--session-bus` ile çalışan daemon'a bağlan |

## Kullanım

| Sekme | İçerik |
|---|---|
| **Genel Bakış** | Anlık güç, CPU, pil ve kalan süre kartları; son 10 dakikanın güç grafiği; son 24 saatte en çok tüketenler; saatlik enerji histogramı (prizde / pilde) |
| **Uygulamalar** | PID ağacına göre gruplanmış uygulamalar. **Şimdi / Son 24 saat / Son şarjdan beri / Son 7 gün** seçicisi. Seçili uygulamanın histogramı, süreçleri ve **pil kısıtlaması**. Sağ tıkla bütün süreçlerine müdahale edilebilir. |
| **Süreçler** | Bütün süreçler (PID, uygulama, kullanıcı, durum, nice, CPU, güç, enerji, bellek); arama ve ağaç görünümü. **Sağ tık:** Dondur, Devam Ettir, Öncelik (renice). |
| **Pil** | Pil göstergesi, deşarj gücü, kalan süre, pil seviyesi grafiği ve tahmini, sağlık (SOH), yalnızca pilde harcanan uygulama bazlı pil kullanımı |
| **Ayarlar** | Tema (Koyu / Açık / Sistemi izle), bildirimler, oturumda başlatma, CSV dışa aktarma |

Bir süreci dondurmadan önce onay istenir. Dondurulan süreç kapatılmaz ve veri kaybı olmaz. Sağ tık menüsündeki **Devam Ettir** ile kaldığı yerden devam eder.

## Örnek Kullanım ve Test Senaryosu

Uygulamanın temel işlevlerini (anlık güç tespiti, süreç müdahalesi, geri alma ve PowerTOP karşılaştırması) aşağıdaki adımlarla doğrulayabilirsiniz:

### 1. Yapay Yük Oluşturma ve Süreç Müdahalesi
1. Uçbirimde yapay işlemci yükü başlatın (`sudo apt install stress-ng`):
   ```bash
   stress-ng --cpu 2 --timeout 120 &
   ```
2. **Pardus PowerTracker** arayüzünde **Uygulamalar → Şimdi** (veya **Süreçler**) sekmesini açın.
   - *Beklenen sonuç:* `stress-ng` uygulaması yüksek Watt değeri ile üst sıraya çıkar.
3. `stress-ng` satırına sağ tıklayıp **Dondur (SIGSTOP)** seçeneğine basın ve onaylayın.
   - *Beklenen sonuç:* 1 saniyenin altında yanıt süresiyle süreç durumu **Donduruldu** olur ve güç tüketimi `0,00 W` seviyesine iner.
4. Tekrar sağ tıklayıp **Devam Ettir (SIGCONT)** ile süreci geri alın.
   - *Beklenen sonuç:* Süreç kaldığı yerden devam eder ve güç tüketimi yeniden yükselir.
5. Aynı menüden **Öncelik (renice)** ile `nice 10` uygulayıp **Süreçler** sekmesindeki `Nice` sütununun güncellendiğini, ardından `Normal (nice 0)` ile eski haline döndüğünü doğrulayın.

### 2. Ölçüm Doğruluğu (PowerTOP Karşılaştırması) ve Servis Yükü

Cihaz pilde çalışırken aynı 20 saniyelik aralıkta `powertop` ve `power-tracker-daemon` ölçümleri karşılaştırılır:

```bash
sudo ./test_powertop_compare.sh --stress
```

*Ölçüm sonuçları (cihaz pilde, 20 sn, `stress-ng --cpu 2`):*
- **Toplam Pil Deşarj Gücü:** PowerTOP: `78,00` W | PowerTracker: `80,96` W (Sapma: `%3,8`)
- **En Çok Tüketen Süreç:** PowerTOP: `stress-ng` W | PowerTracker: `stress-ng`

Servis loglarını ve kendi kaynak tüketimini izlemek için:
```bash
journalctl -u power-tracker-daemon -f       # servis logları
top -p $(pgrep power-tracker-d)             # daemon'un kendi CPU / RAM kullanımı
```

Arayüzde **Ayarlar → CSV kaydet** ile ölçümler dışa aktarılabilir.

## Mimari

```
┌──────────────────────────────┐      D-Bus (sistem veri yolu)     ┌──────────────────────────────┐
│ power-tracker-daemon (root)  │ ◄──────────────────────────────► │ power-tracker-gui (kullanıcı)│
│                              │   org.pardus.PowerTracker         │  Qt6 Widgets + QtDBus        │
│ • RAPL / tahmin modeli       │   /org/pardus/PowerTracker        │  • sekmeler, grafikler       │
│ • /proc okuma, PID ağacı     │                                   │  • sağ tık menüsü            │
│ • pil (/sys/class/power_*)   │                                   │  • tepsi, bildirimler        │
│ • SQLite kayıt + özetler     │                                   └──────────────────────────────┘
│ • SIGSTOP/SIGCONT/renice     │
│ • pil kuralları (cgroup v2)  │
└──────────────────────────────┘
```

- Daemon root yetkisiyle çalışır, çünkü RAPL sayacı ve başka kullanıcıların süreçleri yalnızca root tarafından okunabilir. Arayüz normal kullanıcı olarak çalışır ve donanıma hiç dokunmaz.
- Daemon tek bir iş parçacığında (thread) çalışır. İki ölçüm arasında D-Bus isteklerini cevaplar, bu yüzden kilit (lock) gerekmez.
- Ham veriler bugünden önceye ve kapalı oturuma ait olana dek saklanır; günlük ve pil oturumu özetleri ise kullanıcı temizleyene kadar süresiz saklanır.

### Güvenlik

- D-Bus izin dosyası (`org.pardus.PowerTracker.conf`) servis adını yalnızca root'un almasına izin verir.
- Her müdahale isteğinde istek gönderen kullanıcının kimliği (uid) D-Bus üzerinden öğrenilir. Bu bilgi çekirdekten gelir, taklit edilemez.
- Normal kullanıcı yalnızca **kendi süreçlerine** müdahale edebilir; negatif öncelik veremez ancak önceliğini düşürdüğü süreci tekrar normal (`nice 0`) seviyesine döndürebilir.
- PID 1, çekirdek iş parçacıkları ve masaüstünü dondurabilecek kritik süreçler (Xorg, xfwm4 vb.) korunur.
- Pil kuralları yalnızca kuralı koyan kullanıcının süreçlerine uygulanır.

### D-Bus arayüzü

Tam liste ve parametreler: `source_code/src/common/dbus_names.hpp`.

| Metot | Açıklama |
|---|---|
| `GetSnapshot()` | Anlık güç, CPU, pil, en çok tüketen 15 süreç |
| `GetProcesses()` | Bütün süreçler ve uygulama adları |
| `GetAppUsage(s aralık)` | `24h` / `battery_24h` / `session` / `week` uygulama bazlı enerji |
| `GetHourlyEnergy(s uygulama)` | Son 24 saatin saatlik enerjisi (prizde / pilde) |
| `GetPowerHistory()` | Son 10 dakikanın güç ölçümleri |
| `GetBatteryDetails()` / `GetBatteryHistory()` | Pil enerjisi, kalan süre, seviye geçmişi |
| `GetSessionInfo()` | Son pil oturumu |
| `GetSystemMinutes()` | Son 24 saat, dakikalık ölçümler (CSV) |
| `FreezeProcess(i)` / `ResumeProcess(i)` / `SetProcessPriority(ii)` | Süreç müdahalesi |
| `GetAppPolicies()` / `SetAppPolicy(si)` | Pil kuralları |

Terminalden deneme:

```bash
B="busctl --system call org.pardus.PowerTracker /org/pardus/PowerTracker org.pardus.PowerTracker1"
$B GetSnapshot
$B GetAppUsage s 24h
$B FreezeProcess i <PID>
```

## Bilinen kısıtlar

- **Sanal makineler** (VirtualBox vb.) çoğunlukla gerçek bir RAPL sayacı ve pil sunmaz. Bu durumda tahmin modeli kullanılır ve pil özellikleri gösterilemez. Doğru ölçüm için Pardus doğrudan donanım üzerinde çalışmalıdır.
- Ölçülen enerji yalnızca **işlemci paketinin** enerjisidir. Ekran, disk ve kablosuz ağ gibi bileşenlerin tüketimi süreç bazlı dağılıma dahil değildir (toplam sistem tüketimi pildeyken ACPI üzerinden görünür).
- "Kısıtlı" seviyesindeki CPU sınırı **cgroup v2** gerektirir (Pardus 25'te varsayılan). Desteklenmeyen sistemlerde yalnızca öncelik düşürülür.

## Klasör yapısı

```
.
├── source_code/
│   ├── meson.build, meson.options
│   ├── src/daemon/      Arka plan servisi (ölçüm, kayıt, D-Bus, müdahale, pil kuralları)
│   ├── src/gui/         Qt6 arayüzü
│   ├── src/common/      Ortak veri yapıları ve D-Bus adları
│   ├── data/            systemd servisi, D-Bus politikası, .desktop, simge
│   ├── packaging/       build-deb.sh (Debian paketi oluşturma)
│   └── docs/            Ara raporlar ve dokümanlar
├── README.md            Bu dosya
├── technical_report.pdf Teknik rapor
└── VIDEO_LINK.txt       Demo videosu bağlantısı
```
