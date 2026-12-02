# Grafik Kullanıcı Arayüzü (`power-tracker-gui`)

Bu dizin, kullanıcı oturumu yetkileriyle çalışan **Qt6 / Qt Widgets** tabanlı masaüstü uygulamasının kaynak kodlarını ve kendi `meson.build` dosyasını barındırır.

## Temel Sorumluluklar
* **Veri Görselleştirme:** Arka plan servisinden D-Bus aracılığıyla çekilen verilerle anlık güç tüketimi, son şarjdan bu yana uygulama bazlı pil dağılımı ve geçmiş kullanım analizlerini sunar.
* **Donanım Sağlığı:** Batarya yıpranma oranı (State of Health - SOH) ile işlemci C-State / termal durum istatistiklerini gösterir.
* **Sistem Tepsisi (Tray Icon):** Arka planda hızlı durum bilgisi ve bildirimler sağlar.
* **Süreç Kontrolü:** Yüksek güç tüketen veya takılı kalan süreçleri dondurma (`SIGSTOP`) veya önceliğini düşürme (`renice`) isteklerini D-Bus üzerinden daemon'a iletir.
