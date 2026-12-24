# TouhouPort

TouhouPort, upstream Touhou oyun motorlarını iOS için paketler. Sabitlenmiş
upstream sürümünde şu anda yerel iOS hedefi bulunan oyunlar Touhou 6 ve
Touhou 7'dir; her biri ayrı bir uygulama olarak derlenir.

## iOS kurulumu

Sahibi olduğunuz oyunun imzasız IPA dosyasını yükleyin ve özgün oyun
dosyalarını **Dosyalar > iPhone'umda > Touhou 6** veya **Touhou 7**
klasörüne kopyalayın:

- Touhou 6: `紅魔郷CM.DAT`, `紅魔郷ED.DAT`, `紅魔郷IN.DAT`,
  `紅魔郷MD.DAT`, `紅魔郷ST.DAT` ve `紅魔郷TL.DAT`.
- Touhou 7: `th07.dat` ve `thbgm.dat`.

Arşivleri çıkarmayın. Her uygulama dosyalarını kendi Documents alt
klasöründen okur, oyunun yerel yatay menüsünü açar ve oyun verilerinin yanına
`debug.log` ile `error.log` yazar. Documents klasörüne Dosyalar uygulamasından
erişilebilir. Özgün oyun dosyaları depoya eklenmez.

Dokunmatik kontroller oyunun kendi girişini kullanır: menülerde dokunun;
hareket edip ateş etmek için sürükleyin; odaklanmak için ikinci parmağınızı
kullanın. Oyunların özgün müzik çalma desteği bulunur. Japonca metinler için
MS Gothic fontu ve lisans bilgisi uygulama paketine eklenir.

## Kapsam ve derleme

iOS derlemesi şu anda yalnızca TH06 ve TH07'yi destekler. Sabitlenmiş
upstream sürümünde istenen diğer ana seri oyunları için yerel iOS hedefi
yoktur: TH09'un yerel hedefi Windows'a özeldir, diğer portlar iOS uygulaması
olarak kullanılamaz. Bu proje TH06-TH20'nin tamamını desteklediğini iddia
etmez.

GitHub Actions ayrı imzasız `TouhouPort-TH06.ipa` ve
`TouhouPort-TH07.ipa` artifact'ları üretir. Cihaza yüklemek için Apple
geliştirici hesabıyla imzalamak gerekir. Masaüstündeki varsayılan CMake hedefi
arşiv/sprite inceleme uygulaması olarak kalır.

Yerel iOS derlemesi için `third_party/eagler-touhou` alt modülünü ve iki
oyunun SDL, SDL_image, SDL_ttf ve FreeType alt modüllerini başlatın. Ardından
`.github/workflows/build-ios.yml` içindeki uyumluluk ve CMake komutlarını
çalıştırın. iOS derlemesi macOS, Xcode ve iOS SDK gerektirir.
