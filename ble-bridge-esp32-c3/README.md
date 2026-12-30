# VESC Tool için BLE köprüsü (ESP32-C3 Super Mini)

Telefondaki VESC Tool'u SmartESC'e Bluetooth (BLE) ile bağlar.

## Bağlantı (M365)

| ESP32-C3 | Kart |
|---|---|
| GPIO3 (RX) | BMS konnektörü T (PB10) |
| GPIO4 (TX) | BMS konnektörü R (PB11) |
| G | GND |
| 5V | +5V (ekran konnektörü) |

- BMS'i ve USB-seri adaptörü bu hattan ayır.
- **USB takılıyken karttan 5V verme.** 5V pini çoğu Super Mini'de USB beslemesine doğrudan bağlıdır.
- Önce 5V hattını ve GND'yi multimetreyle doğrula.

## Yükleme

Hazır `SmartESC_BLE_C3_SuperMini.bin` dosyasını `0x0` adresine yaz:

```bash
esptool --chip esp32c3 write_flash 0x0 SmartESC_BLE_C3_SuperMini.bin
```

Port bulunamazsa BOOT düğmesini basılı tutarak USB'yi tak.

Kaynaktan derlemek için PlatformIO'da bu klasörü aç. Derleme `get_metavar` hatası verirse PlatformIO'nun Python ortamında `click` sürümünü 8.2'nin altına indir.

## LED

| LED | Anlamı |
|---|---|
| Hızlı yanıp sönme | Karttan cevap yok: TX/RX, GND ve beslemeyi kontrol et |
| Yavaş yanıp sönme | Kart cevap veriyor, telefon bekleniyor |
| Sürekli yanıyor | Telefon bağlı |

VESC Tool'da "SmartESC BLE" adıyla görünür. Bağlantı şifresizdir: yakındaki herkes bağlanabilir.
