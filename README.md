# TouhouPort

TouhouPort'un iOS uygulaması deneysel arşiv demosu yerine upstream TH06
oyun motorunu derler. Oyun sahneleri, menüler ve ses özgün PBG3 oyun
kaynaklarından gerçek zamanlı yüklenir.

## iOS'ta Touhou 6'yı çalıştırma

1. Yasal olarak sahibi olduğunuz Touhou 6 kurulumundan şu dosyaları bulun:
   `紅魔郷CM.DAT`, `紅魔郷ED.DAT`, `紅魔郷IN.DAT`, `紅魔郷MD.DAT`,
   `紅魔郷ST.DAT` ve `紅魔郷TL.DAT`.
2. iOS'taki **Dosyalar > iPhone'umda > Touhou 6** klasörüne kopyalayın.
   Uygulama bu adları doğrudan arar; arşivleri çıkarmanız gerekmez.
3. Uygulamayı yatay ekranda açın. TH06 başlık menüsü doğrudan görüntülenir.

Oyun verileri depoya dahil değildir; kullanıcı tarafından Files paylaşımıyla
uygulamanın Documents klasörüne aktarılır. TH06'nın metin çizimi için gereken
MS Gothic fontu lisansı ile birlikte uygulama paketine konur. Oyun varlıkları
uygulamanın Documents klasöründe, yazılabilir kayıtlar ise uygulama verisinde
tutulur.

## Kontroller

- Menülerde ekrana dokunun; TH06'nın yerel seçim ve gezinti menüleri kullanılır.
- Oyun sırasında bir parmağınızla sürükleyerek hareket edip ateş edin;
  ikinci parmağınızı basılı tutarak odaklanın.
- Bomb için oyun alanının siyah yan bandına veya sol alt köşesine dokunun.
- Önceki menüye dönmek için menüde iki parmakla dokunun; bu TH06'nın yerel
  **Return Menu** girdisidir. Bağlı klavyede oyun içi menü tuşunu kullanın.
- Uygulamadan çıkmak için iOS sistem hareketlerini kullanın.

## Kapsam ve derleme

iOS hedefi gerçek TH06 motorunu derler. Diğer oyunların upstream kaynakları
`third_party/eagler-touhou` içinde bulunsa da henüz bu iOS uygulamasına
bağlanmamıştır. Masaüstü varsayılan CMake hedefi arşiv/sprite inceleme
arayüzü olarak kalır.

GitHub Actions, imzasız `TouhouPort-TH06.ipa` artifact'ı üretir. Cihaza
kurulum için IPA'nın Apple hesabıyla imzalanması gerekir. Orijinal oyun
arşivleri, çalıştırılabilir dosyaları ve müzik depoya eklenmez.

Yerel iOS derlemesinde TH06 submodule'u, SDL/SDL_image/SDL_ttf alt
modüllerini ve SDL_ttf içindeki FreeType alt modülünü başlatın. Ardından
`cmake -P cmake/PrepareTh06IOS.cmake` ve workflow'daki CMake iOS
yapılandırmasını çalıştırın.
