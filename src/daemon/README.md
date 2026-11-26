# Arka Plan Servisi (`power-tracker-daemon`)

Bu dizin, sistemde `root` yetkisiyle arka planda çalışan veri toplama ve özetleme servisinin kaynak kodlarını ile kendi `meson.build` yapılandırmasını içerir.

## Temel Sorumluluklar
* **Donanım ve Çekirdek Okuma:** `/sys/class/power_supply` (ACPI/RAPL) üzerinden anlık sistem güç tüketimini ve `/proc/[pid]` dizininden süreçlerin CPU çalışma zamanlarını okur.
* **Çoklu Süreç Gruplama:** Tarayıcılar gibi çoklu süreç mimarisine sahip uygulamaların alt süreçlerini tek çatı altında birleştirir.
* **Veri Yönetimi (SQLite):** Ham zaman serisi verilerini `/var/lib/powertracker/power.db` veritabanına yazar; gün sonunda veya cihaz şarja takıldığında özetleme işlemini yürütür.
* **IPC Yayını:** Toplanan istatistikleri System D-Bus üzerinden kullanıcı arayüzüne aktarır ve gelen süreç müdahale taleplerini (`SIGSTOP`, `renice`) işler.
