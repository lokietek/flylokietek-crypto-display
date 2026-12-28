# FlyLokietek Crypto Display

Mały wyświetlacz krypto na module **ESP8266MOD (ESP-12F)** i kolorowym
ekranie **ST7735S 1,8" 128×160**. Dwa ekrany rotujące co 8 sekund,
konfiguracja przez panel WWW i aktualizacje OTA.

*A small crypto display built on an **ESP8266MOD (ESP-12F)** module and a
**1.8" 128×160 ST7735S** color TFT. Two screens rotating every 8 seconds,
web panel configuration and OTA updates.*

## Ekrany / Screens

- **FEAR/GREED** — Crypto Fear & Greed Index (alternative.me): klasyfikacja,
  gradientowy łuk czerwony→zielony z białym znacznikiem wartości, duża
  wartość 0–100 i aktualny kurs **BTC/USD** z Binance na dole.
  Indeks sprawdzany co 30 minut (sam indeks zmienia się raz na dobę),
  kurs BTC co minutę.
- **KRYPTO** — BTC i LTC z Binance ze zmianą 24 h (co minutę) oraz
  EUR/PLN i USD/PLN z NBP (co godzinę).

Ekran startowy pokazuje nazwę, status łączenia z Wi-Fi, nazwę sieci
i przydzielony adres IP. Orientacja pozioma i pionowa (też obrócone
o 180°) przełączana z panelu WWW; układy ekranów są osobne dla pionu
i poziomu. Opcjonalny przycisk na GPIO15 (zwierany do 3,3 V) przełącza
ekrany ręcznie.

## Sprzęt / Hardware

- Moduł ESP8266MOD (ESP-12F) na płytce breakout, 4 MB flash.
- Wyświetlacz ST7735S 1,8" 128×160, zasilanie 3,3 V (nie 5 V).

| Wyświetlacz | ESP8266MOD |
|---|---|
| SCL | GPIO14 |
| SDA | GPIO13 |
| RST | GPIO12 |
| DC | GPIO16 |
| CS | GPIO4 |
| BLK | GPIO5 (PWM, regulacja jasności) |
| VDD | 3,3 V |
| GND | GND |

Uwaga: na użytej płytce breakout dolny pin jest błędnie opisany „GPIO15” —
to GPIO16 i tam ma iść DC. BLK nie może iść na GPIO0, bo blokuje start
modułu.

## Pierwsze uruchomienie / First run

1. Wgraj firmware web flasherem pod adres `0x0` (GPIO0 do masy przy
   starcie) albo przez OTA, jeśli moduł ma już wcześniejsze firmware
   z obsługą `/update`.
2. Moduł utworzy sieć Wi-Fi **FlyLokietek-ESP8266**. Połącz się z nią
   i otwórz `http://192.168.4.1`.
3. Wpisz nazwę i hasło domowej sieci Wi-Fi. Po restarcie ekran startowy
   pokaże przydzielony adres IP; panel działa też pod
   `http://esp8266mod.local`.

Panel WWW pozwala zmienić sieć Wi-Fi, jasność podświetlenia, wariant
offsetu/kolorów wyświetlacza (m0–m5), orientację ekranu i bieżący
ekran. Aktualizacja firmware: `http://<ip>/update`.

UART 115200: logi startowe i komendy (`help`, `status`, `ip`,
`led on/off/auto`, `disp 0..5`, `bl 0..100`, `screen 0..1`,
`orient 0..3`, `forget`, `restart`).

## Kompilacja / Building

Arduino ESP8266 core 3.1.2, płytka Generic ESP8266 Module, flash 4 MB:

```text
arduino-cli compile -b esp8266:esp8266:generic:eesz=4M,led=2 flylokietek-crypto-display.ino
```

Gotowy plik `.bin` jest dołączony do Release na GitHubie.

## Źródła danych / Data sources

- Binance public API — kursy BTC/LTC (bez klucza).
- alternative.me — Crypto Fear & Greed Index (bez klucza).
- NBP — kursy EUR/PLN i USD/PLN (bez klucza).

## Autor i licencja / Author and license

Kod powstał przy pomocy AI (Muse); testy na sprzęcie i decyzje
projektowe: FlyLokietek.

*Code created with the help of AI (Muse); hardware testing and design
decisions: FlyLokietek.*

Licencja MIT — patrz [LICENSE](LICENSE). Czcionka `glcdfont.h` pochodzi
z biblioteki Adafruit GFX.
