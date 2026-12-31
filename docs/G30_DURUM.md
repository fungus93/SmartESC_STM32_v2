# G30: nerede kaldık

> **Not (31.12):** Yazılım orijinal haline döndürüldü. Aşağıda "yapıldı" denen G30 düzeltmeleri şu an kodda yok, git geçmişinde duruyor (`45c69ed` ve öncesi).

Son güncelleme: 30.12.2026. Dal: `claude/friendly-brown-cpifpf`

**Durum: beklemede.** Yazılım derleniyor, gerçek kartta denenmedi. Analog gaz/fren G30'da yok, çünkü hangi pinlerin kullanılabileceği doğrulanmadı.

## Yapılanlar

- Ninebot/Xiaomi protokolleri, güç düğmesi davranışları ve arka lamba kaldırıldı (iki kartta da).
- G30 açılışı düzeltildi: görevler ve FreeRTOS zamanlayıcısı hiç başlatılmıyordu (`g30p/Src/main.c`, commit `81efb5c`).
- Sıcaklık sınırlaması düzeltildi (ortak kod). G30'da etkisi yok, aşağıya bak.
- Analog gaz/fren kodu yazıldı, şu an yalnızca M365'te açık (commit `1ede091`).

G30'da gaz ve fren şimdilik UART üzerinden VESC paketleriyle (örneğin ESP32) gönderilir.

## Devam etmek için gerekenler

1. İşlemcinin üzerindeki yazı. Yazılım STM32F103 için; ikinci nesil G30 kartlarında AT32 olduğu yazıyor.
2. Kartın iki yüzünün net fotoğrafı.
3. Direnç ölçümleri. Akü sökülü olmalı, kondansatörlerin boşaldığı voltmetreyle kontrol edilmeli.

| İşlemci bacağı | A fazı | B fazı | C fazı | Akü + | GND | 3,3V |
|---|---|---|---|---|---|---|
| 16 (PA6) | | | | | | |
| 17 (PA7) | | | | | | |
| 19 (PB1) | | | | | | |

**Ölçmeden bu pinlere hiçbir şey bağlama.**

## Pinler

Yazılımın G30 için kullandığı pinler (`g30p/g30p.ioc`):

| Pin | Görev |
|---|---|
| PA0 | Ana akım |
| PA1 | Akü voltajı |
| PA2 | Tek telli UART2 (ekran kablosu), aynı zamanda ADC kanal 2 |
| PA3, PA4, PA5 | Faz akımları |
| PB6, PB7 | UART1 (VESC Tool) |
| PB10, PB11 | UART3 (kullanılmıyor) |
| PA11 | Güç tutma |
| PA15 | Durum LED'i |
| PB9 | Arka lamba (kapalı tutuluyor) |
| PB12 | Motor koruma girişi (BKIN) |
| PC14 | Güç düğmesi (artık okunmuyor) |
| PA6, PA7, PB1 | Yazılımda atanmamış, kartta nereye gittiği bilinmiyor |

PA2 yedek seçenek: ekran UART'ından vazgeçilirse tek bir analog giriş olabilir. Kart üzerindeki devresi doğrulanmadı.

İncelenen kaynak: <https://github.com/Vicy-DE/Ninebot-G30-Custom> (`boards/esc-motor/PINOUT.md`). Güvenilir bulunmadı: PA0 ve PB12 için bizim yazılımla çelişiyor, içindeki şema da M365 şemasının aynısı. PA6 ve PA7'yi akü voltajı ölçümü olarak gösteriyor; doğruysa bu pinler boş değil.

## Pinler belli olunca yapılacaklar

1. `common_files/inc/product.h` içindeki G30 bölümüne `THROTTLE_ADC_CHANNEL`, `BRAKE_ADC_CHANNEL`, `ANALOG_IN_MIN_V`, `ANALOG_IN_MAX_V` ekle (M365 bölümü örnek).
2. Pinleri `g30p` projesinde ve `.ioc` dosyasında analog giriş yap.
3. RAM'de yer aç. G30'da boş RAM neredeyse yok; M365'te bu özellik statik RAM'i 72 bayt artırdı.
4. İki kartı da derle, README'ye G30 bağlantısını ekle.
5. İlk denemeyi tekerlek havada ve düşük akım sınırıyla yap.

## Bilinen açık konular

- **Aşırı sıcaklık koruması yok:** G30'da sıcaklık sabit 25 °C kabul ediliyor.
- `CURR_Init`, PA0'dan sıfırdan farklı bir değer okuyana kadar bekliyor. Akım ölçümü 0 verirse kart açılışta takılabilir.
- VESC Tool'da timeout değeri 0 yapılmamalı.
