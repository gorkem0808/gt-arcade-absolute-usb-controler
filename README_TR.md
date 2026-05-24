# GT ARCADE ABSOLUTE USB CONTROLER

Bu paket adı: GT ARCADE ABSOLUTE USB CONTROLER.

Bu sürüm PC programı kullanmaz. Kalibrasyon, buton testi ve titreşim azaltma ayarı Pico üzerindeki I2C LCD ekran menüsünden yapılır.

## Önemli düzeltmeler

- TinyUSB HID Absolute Mouse descriptor eklendi.
- Cihaz Windows'ta "Absolute HID Mouse" mantığında 0-32767 X/Y gönderir.
- Klavye ve mouse raporları ayrı Report ID ile gönderilir.
- GP20 pasifken Pico mouse/klavye göndermez; normal PC mouse serbest kalır.
- GP20 aktifken potans X/Y absolute mouse raporu gönderir.
- GP7, GP8, GP17, GP18, GP19 ve yedek A-K pinleri klavye tuşu gönderir.
- LCD menüde Kalibrasyon, Buton Testi, Nişangah Testi ve Titreşim Azalt bulunur.

## Çıkacak UF2 dosyaları

- gt_arcade_absolute_usb_controler_p1.uf2
- gt_arcade_absolute_usb_controler_p2.uf2

## LCD ana ekran

Player 1:
GT ARCADE
PLAYER 1

Player 2:
GT ARCADE
PLAYER 2

## Menüye giriş

GP20 basılı değilken GP6 tuşunu 3 saniye basılı tut.

## Menü tuşları

- GP2 = Yukarı
- GP3 = Aşağı
- GP4 = Sol / azalt
- GP5 = Sağ / artır
- GP6 = Seç / kaydet
- GP8 = Geri / iptal

## Pin listesi

LCD:
- GP0 = SDA
- GP1 = SCL

Potans:
- GP26 = X potans
- GP27 = Y potans

Sistem:
- GP20 = sistem aktif / pasif

Klavye:
- GP2 = 1
- GP3 = 2
- GP4 = 3
- GP5 = 4
- GP6 = 5
- GP7 = 6
- GP8 = 7
- GP17 = 8
- GP18 = 9
- GP19 = 0
- GP9 = A
- GP10 = B
- GP11 = C
- GP12 = D
- GP13 = E
- GP14 = F
- GP15 = G
- GP16 = H
- GP21 = I
- GP22 = J
- GP28 = K

## Notepad testi

Notepad'de tuş yazması için GP20 basılı olmalıdır.

Örnek:
- GP20 basılı tut + GP7 bas = 6 yazar
- GP20 basılı tut + GP8 bas = 7 yazar
- GP20 basılı tut + GP17 bas = 8 yazar
- GP20 basılı tut + GP18 bas = 9 yazar


## GP20 Normal Mouse Düzeltmesi

GP20 basılı değilken Pico USB HID mouse/klavye raporu göndermez ve USB HID bağlantısını pasife alır. Böylece normal PC mouse serbest kalır. GP20 basılı tutulunca Pico tekrar aktif olur ve TinyUSB HID Absolute Mouse olarak çalışır.

Kullanım: GP20 basılı tut, 1-2 saniye cihazın aktif olmasını bekle, sonra potans ve oyun tuşlarını kullan. GP20 bırakılınca normal mouse serbest kalır.


## FIX4 NOTU
Bu pakette TinyUSB `CFG_TUSB_OS` ve `CFG_TUSB_MCU` tekrar tanimlama hatasi giderildi. `tusb_config.h` icinde korumali `#ifndef` kullanildi.
