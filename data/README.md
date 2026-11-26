# Sistem ve Yapılandırma Dosyaları (`data`)

Bu dizin, uygulamanın Linux/Pardus işletim sistemine entegrasyonu için gerekli olan servis ve yetkilendirme şablonlarını barındırır.

## Planlanan İçerik
* **`systemd` Servis Dosyası (`.service`):** Arka plan servisinin (`power-tracker-daemon`) sistem açılışında otomatik olarak başlatılmasını ve yönetilmesini sağlayan birim dosyası.
* **D-Bus Yapılandırması (`.conf`):** `root` yetkili servis ile standart kullanıcı oturumundaki Qt arayüzü arasındaki System D-Bus erişim izinlerini düzenleyen güvenlik politikası dosyası.
* **Masaüstü Entegrasyonu:** Uygulama menüsü için `.desktop` başlatıcı dosyası ve simgeler.
