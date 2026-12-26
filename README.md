# TouhouPort

Touhou 6–20 için **tek uygulamalı, tamamen native** iOS / masaüstü kütüphanesi.
WebKit yok, oyun başına ayrı IPA yok, URL şeması yok. Kütüphaneden oyunu seçersin
ve aynı uygulama içinde native motorla oynatırsın; hızlı iki-parmak dokunuşu
(veya F1 / gamepad Guide) ile kütüphaneye dönersin.

## Mimari

- `src/main.cpp` — SDL3 `SDL_AppInit/Iterate/Event/Quit` ana döngüsü. Kütüphane
  ile aktif oyun motoru arasında geçiş yapar; hata/ayıklama kaydı tutar.
- `src/library.cpp` — TH06–TH20 kataloğu, `Documents/th06`/`th07` taraması ve dosya durumu.
- `src/ui.cpp`, `src/overlay.cpp` — kütüphane arayüzü ve dokunmatik kontroller.
- `src/cores.hpp`, `src/cores.cpp` — motor arayüzü (`init`, `iterate`, `event`, `quit`)
  ve kayıt defteri.
- `tools/build_cores.py` — upstream [`eagler-touhou`](https://github.com/Ritosa2333/eagler-touhou)
  portlarını **her oyun için ayrı C++ namespace'ine** alıp izole statik kütüphaneye
  dönüştürür. Böylece farklı oyunların çakışan global sembolleri
  (`g_Supervisor`, `FileSystem`, `GameWindow`, `SDL_AppInit`, ...) tek binary'de
  birlikte bulunabilir.
- `ios/Info.plist` — tek iOS bundle; Dosyalar paylaşımı açık.

Motorlar sıfırdan yazılmadı: upstream [`eagler-touhou`](https://github.com/Ritosa2333/eagler-touhou)
ana dalında tersine mühendislikle çıkarılmış C++ / SDL3 kaynakları mevcut. Bu
proje o motorları tek uygulamada birleştirmek için gerekli izolasyon, kütüphane
ve iOS katmanıdır.

> Upstream'de TH08–TH20 için de yeniden-uygulama kaynakları var; çoğu `web/cpp`
> altında ve Emscripten/WebGL hedefiyle düzenlenmiş. TH09 ayrıca SDL3 tabanlı,
> Windows x64 masaüstü hedefi içeriyor. Bu kaynaklar mevcut iOS core callback
> arayüzüne doğrudan bağlanmıyor: ortak SDL3/native katmanına uyarlanmaları
> gerekiyor. Upstream ilerleme tablosunda TH13, TH18, TH19 ve TH20'nin bazı
> aşamaları hâlâ geliştirme durumunda.

### Şu an gerçekten derlenen motorlar

`tools/build_cores.py`, `ports/thXX/CMakeLists.txt` içindeki kaynak listesini ve
upstream SDL callback girişini kullanarak namespace-izoleli statik core üretir.
Uygulama şu anda doğrulanmış TH06 ve TH07 core’larını bağlar. Diğer oyunlar
katalogda görünür; ortak SDL3 callback arayüzüne uyarlanıp doğrulanana kadar
oynatılabilir core olarak eklenmez.

## Oyun dosyaları

Kendi orijinal Touhou dosyalarınızı arşivi açmadan şu klasörlere koyun:

```
Dosyalar > iPhone'umda > TouhouPort > th06/ (紅魔郷CM.DAT, 紅魔郷ED.DAT, ...)
                                     th07/ (th07.dat, thbgm.dat)
```

Kütüphane TH06 ve TH07 için `th06/` ve `th07/` klasörlerini tarar. Her iki
arşiv de tam olmalıdır; eksik dosyalar varsa motor başlatılmaz.
`SDL_GetUserFolder(SDL_FOLDER_DOCUMENTS)` iOS'te uygulamanın Documents klasörünü,
masaüstünde platform belgeler dizinini verir.

## Kontroller

- Kütüphane: dokunma / fare tekerleği / yukarı-aşağı / D-Pad ile gezinme;
  dokunma, Enter, Space, Z veya gamepad `A` ile oyunu başlatma.
- Oyun içi: aktif upstream motorun kendi dokunmatik ve gamepad eşlemesi
  (joystick/D-Pad, focus, bomb, manuel/otomatik ateş).
- Kütüphaneye dönüş: **500 ms içindeki iki-parmak dokunuşu**, `F1` veya gamepad **Guide**.

## Log ve debug

`Documents/debug.log` ve `Documents/error.log` zaman damgalı olarak tutulur;
`SDL_Log` çıktısı da aynı akışa gider. Başlatma, motor yükleme, dosya bulunamama
ve motor hataları kayda geçer.

## Üçüncü taraf bildirimleri

TH06/TH07 motorları, SDL kütüphaneleri, FreeType ve paketlenen UmeFont yazı tipi
için lisans metinleri ve telif bildirimleri [`THIRD_PARTY_NOTICES.md`](THIRD_PARTY_NOTICES.md)
dosyasındadır. Kaynak dağıtımı ve uygulama paketleriyle birlikte bu bildirimleri
koruyun.

## Derleme

### iOS (macOS + Xcode)
```bash
cmake -S . -B build -G Xcode -DCMAKE_SYSTEM_NAME=iOS \
  -DCMAKE_OSX_SYSROOT=iphoneos -DCMAKE_OSX_ARCHITECTURES=arm64 \
  -DBUILD_SHARED_LIBS=OFF
cmake --build build --config Release --target TouhouPort -- \
  CODE_SIGNING_ALLOWED=NO CODE_SIGNING_REQUIRED=NO CODE_SIGN_IDENTITY=""
```
`.github/workflows/build-ios.yml` aynı adımlarla **tek** `TouhouPort.ipa` üretir.
İmzasız IPA'yı cihaza yüklemek için kendi Apple hesabınla yeniden imzalaman
gerekir (AltStore / Sideloadly vb.).

### Masaüstü
```bash
cmake -S . -B build
cmake --build build --target TouhouPort
./build/TouhouPort
```
SDL3, SDL3_image, SDL3_ttf ve FreeType kaynakları `vendor/` altında bulunur;
ayrıca Python 3 gerekir.
