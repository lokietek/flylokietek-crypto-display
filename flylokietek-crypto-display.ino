// Kod powstal przy pomocy AI (Muse); testy na sprzecie i decyzje projektowe: FlyLokietek
// ESP8266MOD (ESP-12F) na plytce breakout - Crypto + Fear & Greed v0.4.0
// test2: usunieta konsola UART z panelu WWW, orientacja ekranu poziom/pion
// test3: poprawka pionu po zdjeciach Martina - lustrzane odbicie (bit MX)
// i resztki poprzedniego ekranu na dole (zakres czyszczenia GRAM w pionie).
// test4: parsowanie JSON ze spacja po dwukropku (alternative.me zwraca
// "value": "13" - stary parser dawal 0 i wskazowka stala na zerze).
// test5: wartosc indeksu nizej i cienszy luk, zeby czarne tlo liczby
// nie wycinalo brzydkiego wciecia w skale (zdjecie Martina z test4).
// test6: Martin wybral bialy znacznik na skali zamiast dlugiej
// wskazowki maskowanej liczba (test5 pomijamy, nie byl wgrywany).
// test7: ekran startowy z nazwa, statusem laczenia Wi-Fi i adresem IP
// (prosba Martina); wyswietlacz inicjalizowany przed laczeniem z siecia.
// test8: po test7 Martin widzial tylko bialy ekran - wczesna inicjalizacja
// ST7735S nie lapie (znany problem z v0.2.0-test4), wiec splash powtarza
// inicjalizacje co 2 s podczas laczenia i jeszcze raz przed adresem IP.
// test9: adres IP na splash wyrazniejszy - kropki waskie, cyfry bez
// nachodzenia (scisniety odstep z test8 zlewal cyfry, zdjecie Martina).
// (0=poziom, 2=pion 128x160, 1/3 = te same obrocone o 180 stopni).
// Wariant po dashboardzie v0.3.0-test7: zostaje obsluga wyswietlacza i OTA,
// ekrany tylko KRYPTO (jak w dashboardzie) oraz FEAR/GREED z kursem BTC/USD.
// Sprzet: ESP8266EX, 4 MB flash (potwierdzone odczytem 27.12.2026).
// Funkcje testu:
//   - miganie wbudowana niebieska dioda LED na GPIO2 (aktywna LOW):
//       tryb konfiguracji (AP)  = szybkie miganie co 250 ms
//       polaczony z Wi-Fi (STA) = podwojny blysk co 2 s
//   - komunikacja UART TX/RX, 115200 baud: logi + komendy (wpisz "help")
//   - test wyswietlacza TFT ST7735S 128x160 SPI (v0.2.0-test):
//       SCL=GPIO14, SDA=GPIO13, CS=GPIO4, RST=GPIO12,
//       DC=GPIO16 (dolny pin breakout opisany blednie "GPIO15")
//       VDD do 3,3 V, GND do GND (NIE 5 V!)
//     Podswietlenie BLK=GPIO5, PWM 1 kHz, logika aktywna wysoka
//     (BLK na GPIO0 blokowalo start modulu - pull-up za slaby,
//      test2 nie wstawal; GPIO5/GPIO16 nie sa pinami strapujacymi.
//      Suwak jasnosci w panelu WWW, komenda UART "bl 0..100")
//     Warianty offsetu/kolorow do przelaczania w panelu WWW (/disp?m=0..5)
//     albo komenda UART "disp 0".."disp 5", az ramka bedzie pelna,
//     a pasek czerwony naprawde czerwony.
//   - konfiguracja Wi-Fi: AP "FlyLokietek-ESP8266" -> http://192.168.4.1
//   - aktualizacja przez Wi-Fi (OTA): http://<ip>/update
//     (dziala zarowno w trybie AP, jak i po polaczeniu z domowa siecia,
//      wiec kolejne wersje nie wymagaja podlaczania przez UART)
// Wgrywanie pierwszego firmware: web flasher, adres 0x0 (GPIO0 do masy przy starcie).

#include <ESP8266WiFi.h>
#include <ESP8266WebServer.h>
#include <ESP8266HTTPUpdateServer.h>
#include <ESP8266mDNS.h>
#include <EEPROM.h>
#include <SPI.h>
#include <WiFiClientSecure.h>
#include <ESP8266HTTPClient.h>
#include <time.h>
#include "glcdfont.h"

#define FW_VERSION "v0.4.0"
#define PIN_LED 2            // wbudowana niebieska LED modulu ESP-12F, aktywna LOW
#define AP_NAME "FlyLokietek-ESP8266"
#define HOSTNAME "esp8266mod"

// ---------- konfiguracja Wi-Fi w EEPROM ----------
struct Config {
  char ssid[33];
  char pass[65];
  uint32_t magic;
  uint8_t blBright;   // jasnosc podswietlenia 0..100
  uint8_t dispVar;    // wariant wyswietlacza m0..m5
  char city[41];      // miasto OpenWeatherMap
  char owmKey[41];    // klucz OpenWeatherMap (wpisywany w portalu)
  char tt[31];        // konto TikTok bez @
  char ig[31];        // konto Instagram bez @
  char ytId[25];      // ID kanalu YouTube (UC...)
  uint8_t dispFlip;   // orientacja: 0=poziom, 1=poziom 180, 2=pion, 3=pion 180
};
static Config cfg;
static const uint32_t CFG_MAGIC = 0xE8266001;

static bool loadCfg() {
  EEPROM.begin(512);
  EEPROM.get(0, cfg);
  if (cfg.magic != CFG_MAGIC || cfg.ssid[0] == 0 || cfg.ssid[0] == (char)0xFF) {
    cfg.ssid[0] = 0;
    cfg.pass[0] = 0;
    cfg.blBright = 100;
    cfg.dispVar = 0;
    strcpy(cfg.city, "Kolobrzeg,PL");
    cfg.owmKey[0] = 0;
    strcpy(cfg.tt, "flylokietek");
    strcpy(cfg.ig, "flylokietek");
    strcpy(cfg.ytId, "UCkxQh1qfzDwXY2D-0nYECsA");
    cfg.dispFlip = 0;
    return false;
  }
  cfg.ssid[32] = 0;
  cfg.pass[64] = 0;
  if (cfg.blBright > 100) cfg.blBright = 100;
  if (cfg.dispVar > 5) cfg.dispVar = 0;
  auto saneField = [](char *f, int n, const char *def) {
    f[n] = 0;
    bool ok = f[0] != 0;
    for (int i = 0; i < n && f[i]; i++)
      if ((uint8_t)f[i] < 32 || (uint8_t)f[i] == 127) ok = false;
    if (!ok) strncpy(f, def, n);
  };
  saneField(cfg.city, 40, "Kolobrzeg,PL");
  saneField(cfg.owmKey, 40, "");
  saneField(cfg.tt, 30, "flylokietek");
  saneField(cfg.ig, 30, "flylokietek");
  saneField(cfg.ytId, 24, "UCkxQh1qfzDwXY2D-0nYECsA");
  if (cfg.dispFlip > 3) cfg.dispFlip = 0;
  return true;
}

static void saveCfg() {
  cfg.magic = CFG_MAGIC;
  EEPROM.begin(512);
  EEPROM.put(0, cfg);
  EEPROM.commit();
}

static void forgetCfg() {
  cfg.ssid[0] = 0;
  cfg.pass[0] = 0;
  cfg.magic = 0;
  EEPROM.begin(512);
  EEPROM.put(0, cfg);
  EEPROM.commit();
}

// ---------- stan ----------
static ESP8266WebServer server(80);
static ESP8266HTTPUpdateServer updater;
static bool apMode = false;
enum LedMode { LED_AUTO, LED_ON, LED_OFF };
static LedMode ledMode = LED_AUTO;

static void ledWrite(bool on) { digitalWrite(PIN_LED, on ? LOW : HIGH); }

static void ledUpdate() {
  if (ledMode == LED_ON)  { ledWrite(true);  return; }
  if (ledMode == LED_OFF) { ledWrite(false); return; }
  unsigned long t = millis();
  if (apMode) {
    ledWrite((t / 250) % 2 == 0);              // szybkie miganie: czekam na konfiguracje
  } else {
    unsigned long ph = t % 2000;               // podwojny blysk co 2 s: polaczony
    ledWrite(ph < 80 || (ph >= 180 && ph < 260));
  }
}

static String ipStr() {
  return apMode ? WiFi.softAPIP().toString() : WiFi.localIP().toString();
}

static void printStatus() {
  Serial.println(F("--- STATUS ---"));
  Serial.printf("Firmware : ESP8266MOD test %s\n", FW_VERSION);
  Serial.printf("Chip ID  : %06X\n", ESP.getChipId());
  Serial.printf("Flash    : %u MB (real), %u MB (skompilowane)\n",
                ESP.getFlashChipRealSize() / (1024 * 1024),
                ESP.getFlashChipSize() / (1024 * 1024));
  Serial.printf("MAC      : %s\n", WiFi.macAddress().c_str());
  if (apMode) {
    Serial.printf("Tryb     : AP \"%s\" -> http://%s\n", AP_NAME, ipStr().c_str());
  } else {
    Serial.printf("Tryb     : STA, siec \"%s\", RSSI %d dBm\n", WiFi.SSID().c_str(), WiFi.RSSI());
    Serial.printf("IP       : http://%s  (http://%s.local)\n", ipStr().c_str(), HOSTNAME);
  }
  Serial.printf("OTA      : http://%s/update\n", ipStr().c_str());
  Serial.printf("Uptime   : %lu s, wolny heap: %u B\n", millis() / 1000, ESP.getFreeHeap());
  Serial.println(F("--------------"));
}


// ---------- wyswietlacz ST7735S 160x128 (poziom) ----------
#define PIN_TFT_CS 4
#define PIN_TFT_DC 16
#define PIN_TFT_RST 12
#define PIN_TFT_BLK 5
static int tftW = 160, tftH = 128;  // poziom 160x128, pion 128x160
static bool dispPortrait() { return cfg.dispFlip >= 2; }
static int dispVariant = 0;
static int dispCol = 0, dispRow = 0;
static uint8_t dispMadctl = 0xC8;
static bool dispInv = false;

static void applyBacklight() {
  float f = cfg.blBright / 100.0f;
  int duty = (int)(1023.0f * f * f);  // gamma, aktywne wysokie
  analogWriteFreq(1000);
  analogWriteRange(1023);
  analogWrite(PIN_TFT_BLK, duty);
}

static void tftCmd(uint8_t c) {
  digitalWrite(PIN_TFT_DC, LOW);
  SPI.transfer(c);
}
static void tftDat(uint8_t d) {
  digitalWrite(PIN_TFT_DC, HIGH);
  SPI.transfer(d);
}
static void tftDat16(uint16_t d) { tftDat(d >> 8); tftDat(d & 0xFF); }

static void dispApplyVariant(int m) {
  dispVariant = m;
  switch (m) {
    case 1: dispCol = 2; dispRow = 1; dispMadctl = 0xC8; dispInv = false; break;
    case 2: dispCol = 0; dispRow = 0; dispMadctl = 0xC0; dispInv = true;  break;
    case 3: dispCol = 2; dispRow = 1; dispMadctl = 0xC0; dispInv = true;  break;
    case 4: dispCol = 0; dispRow = 0; dispMadctl = 0xC8; dispInv = true;  break;
    case 5: dispCol = 1; dispRow = 2; dispMadctl = 0xC8; dispInv = false; break;
    default: dispVariant = 0; dispCol = 0; dispRow = 0; dispMadctl = 0xC8; dispInv = false; break;
  }
}

static void tftInit() {
  tftW = dispPortrait() ? 128 : 160;
  tftH = dispPortrait() ? 160 : 128;
  pinMode(PIN_TFT_CS, OUTPUT);
  pinMode(PIN_TFT_DC, OUTPUT);
  pinMode(PIN_TFT_RST, OUTPUT);
  digitalWrite(PIN_TFT_CS, LOW);  // jedyne urzadzenie na SPI, CS na stale aktywne
  SPI.begin();
  SPI.beginTransaction(SPISettings(10000000, MSBFIRST, SPI_MODE0));
  digitalWrite(PIN_TFT_RST, HIGH); delay(10);
  digitalWrite(PIN_TFT_RST, LOW);  delay(50);
  digitalWrite(PIN_TFT_RST, HIGH); delay(200);
  tftCmd(0x01); delay(200);                    // SWRESET
  tftCmd(0x11); delay(300);                    // SLPOUT
  tftCmd(0xB1); tftDat(0x01); tftDat(0x2C); tftDat(0x2D);   // FRMCTR1
  tftCmd(0xB2); tftDat(0x01); tftDat(0x2C); tftDat(0x2D);   // FRMCTR2
  tftCmd(0xB3); tftDat(0x01); tftDat(0x2C); tftDat(0x2D);
                tftDat(0x01); tftDat(0x2C); tftDat(0x2D);   // FRMCTR3
  tftCmd(0xB4); tftDat(0x07);                  // INVCTR
  tftCmd(0xC0); tftDat(0xA2); tftDat(0x02); tftDat(0x84);   // PWCTR1
  tftCmd(0xC1); tftDat(0xC5);                  // PWCTR2
  tftCmd(0xC2); tftDat(0x0A); tftDat(0x00);     // PWCTR3
  tftCmd(0xC3); tftDat(0x8A); tftDat(0x2A);     // PWCTR4
  tftCmd(0xC4); tftDat(0x8A); tftDat(0xEE);     // PWCTR5
  tftCmd(0xC5); tftDat(0x0E);                  // VMCTR1
  tftCmd(dispInv ? 0x21 : 0x20);               // INVON / INVOFF
  // Poziom: MV + tylko jeden z bitow MX/MY. Z oboma (jak w test2)
  // obraz wychodzi lustrzany. Flip zamienia MX<->MY (obrot o 180).
  uint8_t madctl = (dispMadctl & ~0x80) | 0x20;
  madctl ^= 0x08;  // zdjecia test3: kanaly R/B zamienione (zolty->niebieski)
  // Pion: zdjecie tylko MV dawalo lustrzane odbicie (test2) - trzeba
  // zgasic tez MX, inaczej tekst czyta sie od prawej do lewej.
  if (dispPortrait()) madctl ^= 0x60;       // pion: bez MV i bez MX
  if (cfg.dispFlip % 2) madctl ^= 0xC0;     // warianty 1 i 3: obrot o 180
  tftCmd(0x36); tftDat(madctl);                // MADCTL
  tftCmd(0x3A); tftDat(0x05);                  // COLMOD 16-bit
  static const uint8_t g1[16] = {0x02,0x1C,0x07,0x12,0x37,0x32,0x29,0x2D,0x29,0x25,0x2B,0x39,0x00,0x01,0x03,0x10};
  static const uint8_t g2[16] = {0x03,0x1D,0x07,0x06,0x2E,0x2C,0x29,0x2D,0x2E,0x2E,0x37,0x3F,0x00,0x00,0x02,0x10};
  tftCmd(0xE0); for (int i = 0; i < 16; i++) tftDat(g1[i]);  // GMCTRP1
  tftCmd(0xE1); for (int i = 0; i < 16; i++) tftDat(g2[i]);  // GMCTRN1
  tftCmd(0x13); delay(10);                     // NORON
  tftCmd(0x29); delay(100);                    // DISPON
}

#define C_BLACK 0x0000
#define C_WHITE 0xFFFF
#define C_RED   0xF800
#define C_GREEN 0x07E0
#define C_BLUE  0x001F
#define C_CYAN  0x07FF
#define C_MAGENTA 0xF81F
#define C_YELLOW 0xFFE0
#define C_GRAY  0x8410

static void tftFillRect(int x, int y, int w, int h, uint16_t col) {
  if (x < 0) { w += x; x = 0; }
  if (y < 0) { h += y; y = 0; }
  if (x + w > tftW) w = tftW - x;
  if (y + h > tftH) h = tftH - y;
  if (w <= 0 || h <= 0) return;
  if (dispPortrait()) {
    tftCmd(0x2A); tftDat16(x + dispCol); tftDat16(x + dispCol + w - 1);
    tftCmd(0x2B); tftDat16(y + dispRow + 1); tftDat16(y + dispRow + h);
  } else {
    // w poziomie offsety kolumn/wierszy zamieniaja sie miejscami
    tftCmd(0x2A); tftDat16(x + dispRow + 1); tftDat16(x + dispRow + w);
    tftCmd(0x2B); tftDat16(y + dispCol); tftDat16(y + dispCol + h - 1);
  }
  tftCmd(0x2C);
  digitalWrite(PIN_TFT_DC, HIGH);
  static uint8_t buf[512];
  for (int i = 0; i < 256; i++) { buf[2*i] = col >> 8; buf[2*i+1] = col & 0xFF; }
  long total = (long)w * h;
  while (total > 0) {
    int chunk = total > 256 ? 256 : (int)total;
    SPI.writeBytes(buf, chunk * 2);
    total -= chunk;
  }
}

static void tftText(int x, int y, const char *txt, uint16_t col, int scale) {
  for (const char *p = txt; *p; p++) {
    char ch = (*p < 32 || *p > 127) ? '?' : *p;
    for (int i = 0; i < 5; i++) {
      uint8_t line = pgm_read_byte(&glcd_font[ch * 5 + i]);
      for (int j = 0; j < 8; j++)
        if (line & (1 << j))
          tftFillRect(x + i * scale, y + j * scale, scale, scale, col);
    }
    x += 6 * scale;
  }
}

static void tftCenter(int y, const char *txt, uint16_t col, int scale) {
  int w = (int)strlen(txt) * 6 * scale - scale;
  tftText((tftW - w) / 2, y, txt, col, scale);
}
static void tftClearGram();  // definicja nizej, przy drawScreen
// Jak tftCenter, ale odstep znakow sciska sie, zeby tekst zmiescil sie
// w szerokosci ekranu (np. "FlyLokietek" i adres IP w pionie 128 px).
static void tftCenterFit(int y, const char *txt, uint16_t col, int scale) {
  int len = (int)strlen(txt);
  if (!len) return;
  float adv = 6.0f * scale;
  float maxAdv = (float)(tftW - 4 - 5 * scale) / (len > 1 ? len - 1 : 1);
  if (adv > maxAdv) adv = maxAdv;
  int w = (int)((len - 1) * adv) + 5 * scale;
  int x0 = (tftW - w) / 2;
  for (int i = 0; i < len; i++) {
    char b[2] = {txt[i], 0};
    tftText(x0 + (int)(i * adv), y, b, col, scale);
  }
}
// Adres IP w skali 2, ale kropki waskie (5 px), a cyfry z odstepem 11 px,
// zeby sie nie zlewaly jak przy rownym scisnieciu calego napisu.
static void tftCenterIp(int y, const char *ip, uint16_t col) {
  int len = (int)strlen(ip);
  for (int tier = 0; tier < 2; tier++) {
    int advD = tier == 0 ? 11 : 10, advDot = tier == 0 ? 5 : 4;
    int w = 10;
    for (int i = 0; i < len - 1; i++) w += ip[i] == '.' ? advDot : advD;
    if (w > tftW - 4) continue;
    int x = (tftW - w) / 2;
    for (int i = 0; i < len; i++) {
      char b[2] = {ip[i], 0};
      // kropka w foncie siedzi po prawej stronie znaku - przesuwamy ja
      // w lewo, inaczej chowa sie pod nastepna cyfra
      tftText(ip[i] == '.' ? x - 4 : x, y, b, col, 2);
      x += ip[i] == '.' ? advDot : advD;
    }
    return;
  }
  tftCenter(y + 4, ip, col, 1);  // bardzo dlugi adres: mala, ale czytelna skala
}
// Ekran startowy: nazwa, status laczenia z Wi-Fi, siec i adres IP.
static void drawSplash(const char *status, uint16_t statusCol,
                       const char *detail, const char *ip, const char *footer) {
  tftClearGram();
  bool por = dispPortrait();
  tftCenterFit(por ? 16 : 12, "FlyLokietek", C_WHITE, 2);
  tftCenter(por ? 38 : 34, "CRYPTO", C_CYAN, 2);
  tftCenter(por ? 58 : 52, FW_VERSION, C_YELLOW, 1);
  tftFillRect(10, por ? 70 : 62, tftW - 20, 1, C_GRAY);
  tftCenter(por ? 82 : 72, status, statusCol, 1);
  String d = detail;
  int maxChars = tftW / 6 - 1;
  if ((int)d.length() > maxChars) d = d.substring(0, maxChars);
  tftCenter(por ? 96 : 84, d.c_str(), C_GRAY, 1);
  tftCenter(por ? 116 : 96, "ADRES IP", C_GRAY, 1);
  tftCenterIp(por ? 128 : 108, ip, C_GREEN);
  if (footer && footer[0]) tftCenter(por ? 148 : 122, footer, C_GRAY, 1);
}

static void drawTestScreen() {
  tftFillRect(0, 0, tftW, tftH, C_BLACK);
  // ramka na samych krawedziach - widac przesuniecie offsetu
  tftFillRect(0, 0, tftW, 1, C_WHITE);
  tftFillRect(0, tftH - 1, tftW, 1, C_WHITE);
  tftFillRect(0, 0, 1, tftH, C_WHITE);
  tftFillRect(tftW - 1, 0, 1, tftH, C_WHITE);
  // pasy kolorow: czerwony ma byc czerwony, niebieski niebieski
  static const uint16_t bars[7] = {C_RED, C_GREEN, C_BLUE, C_CYAN, C_MAGENTA, C_YELLOW, C_WHITE};
  for (int i = 0; i < 7; i++)
    tftFillRect(2 + i * 18, 3, 17, 16, bars[i]);
  tftCenter(26, "ESP8266MOD", C_WHITE, 2);
  tftCenter(46, "ST7735S 160x128", C_CYAN, 1);
  tftCenter(60, FW_VERSION, C_YELLOW, 2);
  String ip = "IP " + ipStr();
  tftCenter(84, ip.c_str(), C_GREEN, 1);
  String net = apMode ? String("AP ") + AP_NAME : WiFi.SSID();
  if (net.length() > 21) net = net.substring(0, 21);
  tftCenter(96, net.c_str(), C_GRAY, 1);
  char var[24];
  snprintf(var, sizeof(var), "WARIANT m%d", dispVariant);
  tftCenter(118, var, C_MAGENTA, 2);
  tftCenter(140, "panel WWW: /disp", C_GRAY, 1);
  tftCenter(150, "UART: disp 0..5", C_GRAY, 1);
}



// ---------- dashboard: dane ----------
static String lastErr = "";
struct Weather {
  bool ok = false, fcOk = false;
  float temp = 0, wind = 0, gust = -1;
  int windDeg = 0, clouds = 0, humidity = 0, pressure = 0;
  long sunrise = 0, sunset = 0;
  String icon, desc;
  float fcTemp = 0, fcMin = 0, fcMax = 0, fcWind = 0, fcGust = -1, fcPop = 0;
  int fcDeg = 0, fcClouds = 0;
  String fcIcon;
  float hourWind[8] = {0}, hourGust[8] = {0};
  int hourLabel[8] = {0}, hourCount = 0;
};
static Weather wx;
struct Stats { long long ytSubs = -1, ytViews = -1, ttFans = -1, ttLikes = -1, igFans = -1; };
static Stats st, stBoot;
static float btcPrice = 0, btcChange = 0, ltcPrice = 0, ltcChange = 0, eurPln = 0, usdPln = 0;
static int fngValue = -1;              // Fear & Greed Index 0..100, -1 = brak danych
static String fngClass = "";           // np. "EXTREME FEAR" (z API, wielkimi literami)
static long fngTs = 0;                 // timestamp odczytu indeksu z API

// Parser toleruje spacje po dwukropku: alternative.me zwraca
// "value": "13", Binance/NBP/OWM bez spacji - obie formy maja dzialac.
static int jsonValuePos(const String &s, const char *key, int from) {
  int i = s.indexOf(String("\"") + key + "\"", from);
  if (i < 0) return -1;
  int c = s.indexOf(':', i + strlen(key) + 2);
  if (c < 0) return -1;
  int a = c + 1;
  while (a < (int)s.length() && (s[a] == ' ' || s[a] == '\t')) a++;
  return a;
}
static float jsonNum(const String &s, const char *key, int from = 0) {
  int a = jsonValuePos(s, key, from);
  if (a < 0) return NAN;
  String v = s.substring(a);
  if (v.startsWith("\"")) v = v.substring(1);
  return v.toFloat();
}
static String jsonStr(const String &s, const char *key, int from = 0) {
  int a = jsonValuePos(s, key, from);
  if (a < 0 || s[a] != '"') return "";
  int b = s.indexOf('"', a + 1);
  return b > a + 1 ? s.substring(a + 1, b) : "";
}
static String httpGet(const String &url) {
  WiFiClientSecure client;
  client.setInsecure();
  client.setBufferSizes(4096, 1024);
  HTTPClient http;
  if (!http.begin(client, url)) { lastErr = "begin"; return ""; }
  http.setTimeout(15000);
  int code = http.GET();
  if (code != 200) { lastErr = "HTTP " + String(code); http.end(); return ""; }
  String body = http.getString();
  http.end();
  return body;
}
static String urlEncode(const char *s) {
  String out = "";
  for (; *s; s++) {
    if (isalnum(*s) || *s == ',' || *s == '-' || *s == '_' || *s == '.') out += *s;
    else { char b[4]; snprintf(b, 4, "%%%02X", (uint8_t)*s); out += b; }
  }
  return out;
}
static void fetchWeather() {
  if (!cfg.owmKey[0]) { lastErr = "brak klucza OWM"; return; }
  String base = "https://api.openweathermap.org/data/2.5/";
  String q = "?q=" + urlEncode(cfg.city) + "&units=metric&lang=pl&appid=" + cfg.owmKey;
  String cur = httpGet(base + "weather" + q);
  if (cur.length()) {
    wx.temp = jsonNum(cur, "temp");
    wx.humidity = (int)jsonNum(cur, "humidity");
    wx.pressure = (int)jsonNum(cur, "pressure");
    wx.wind = jsonNum(cur, "speed");
    wx.gust = jsonNum(cur, "gust");
    wx.windDeg = (int)jsonNum(cur, "deg");
    int ci = cur.indexOf("\"clouds\"");
    wx.clouds = (int)jsonNum(cur, "all", ci < 0 ? 0 : ci);
    wx.icon = jsonStr(cur, "icon");
    wx.desc = jsonStr(cur, "description");
    wx.sunrise = (long)jsonNum(cur, "sunrise");
    wx.sunset = (long)jsonNum(cur, "sunset");
    wx.ok = !isnan(wx.temp);
    if (wx.ok) lastErr = "";
  }
  String fc = httpGet(base + "forecast" + q + "&cnt=16");
  if (fc.length()) {
    time_t now = time(nullptr);
    struct tm lt; localtime_r(&now, &lt);
    int tomorrowYday = (lt.tm_yday + 1) % 366;
    wx.fcMin = 99; wx.fcMax = -99; wx.fcOk = false; wx.hourCount = 0;
    int pos = 0; float bestDiff = 99;
    while (true) {
      int i = fc.indexOf("\"dt\":", pos);
      if (i < 0) break;
      long dt = fc.substring(i + 5).toInt();
      int next = fc.indexOf("\"dt\":", i + 5);
      String entry = fc.substring(i, next < 0 ? fc.length() : next);
      time_t t = dt; struct tm et; localtime_r(&t, &et);
      if (et.tm_yday == tomorrowYday) {
        if (wx.hourCount < 8) {
          int hi = wx.hourCount++;
          wx.hourLabel[hi] = et.tm_hour;
          wx.hourWind[hi] = jsonNum(entry, "speed");
          float g = jsonNum(entry, "gust");
          wx.hourGust[hi] = isnan(g) ? wx.hourWind[hi] : g;
        }
        float temp = jsonNum(entry, "temp");
        if (!isnan(temp)) {
          if (temp < wx.fcMin) wx.fcMin = temp;
          if (temp > wx.fcMax) wx.fcMax = temp;
          float diff = fabs(et.tm_hour + et.tm_min / 60.0 - 12.0);
          if (diff < bestDiff) {
            bestDiff = diff; wx.fcOk = true; wx.fcTemp = temp;
            wx.fcWind = jsonNum(entry, "speed");
            wx.fcGust = jsonNum(entry, "gust");
            wx.fcPop = jsonNum(entry, "pop");
            if (isnan(wx.fcPop)) wx.fcPop = 0;
            wx.fcDeg = (int)jsonNum(entry, "deg");
            int ci = entry.indexOf("\"clouds\"");
            wx.fcClouds = (int)jsonNum(entry, "all", ci < 0 ? 0 : ci);
            wx.fcIcon = jsonStr(entry, "icon");
          }
        }
      }
      pos = i + 5;
    }
  }
  Serial.printf("[WX] ok=%d temp=%.1f wind=%.1f fc=%d err=%s\n",
                wx.ok, wx.temp, wx.wind, wx.fcOk, lastErr.c_str());
}
static const char *flyVerdict() {
  bool rain = wx.fcPop >= 0.3 || wx.fcIcon.startsWith("09") || wx.fcIcon.startsWith("10")
              || wx.fcIcon.startsWith("11") || wx.fcIcon.startsWith("13");
  float g = wx.fcGust > 0 ? wx.fcGust : wx.fcWind;
  if (!rain && wx.fcWind <= 3.0 && g <= 6.0) return "DA SIE LATAC";
  if (!rain && wx.fcWind <= 4.5 && g <= 9.0) return "GRANICZNIE";
  return rain ? "DESZCZ" : "ZA SILNY WIATR";
}
static void fetchCrypto() {
  String r = httpGet("https://api.binance.com/api/v3/ticker/24hr?symbol=BTCUSDT");
  if (r.length()) {
    float p = jsonNum(r, "lastPrice");
    if (!isnan(p) && p > 0) { btcPrice = p; btcChange = jsonNum(r, "priceChangePercent"); }
  }
  r = httpGet("https://api.binance.com/api/v3/ticker/24hr?symbol=LTCUSDT");
  if (r.length()) {
    float p = jsonNum(r, "lastPrice");
    if (!isnan(p) && p > 0) { ltcPrice = p; ltcChange = jsonNum(r, "priceChangePercent"); }
  }
}
// Fear & Greed Index (alternative.me) - darmowe API bez klucza,
// indeks aktualizowany raz na dobe, wiec odswiezamy co 30 min.
static bool fetchFearGreed() {
  String r = httpGet("https://api.alternative.me/fng/?limit=1");
  if (!r.length()) return false;
  float v = jsonNum(r, "value");
  if (isnan(v) || v < 0 || v > 100) { lastErr = "F&G zle dane"; return false; }
  fngValue = (int)(v + 0.5f);
  fngClass = jsonStr(r, "value_classification");
  fngClass.toUpperCase();
  if (!fngClass.length()) {
    fngClass = fngValue <= 25 ? "EXTREME FEAR" : fngValue <= 46 ? "FEAR"
               : fngValue <= 54 ? "NEUTRAL" : fngValue <= 75 ? "GREED" : "EXTREME GREED";
  }
  float ts = jsonNum(r, "timestamp");
  if (!isnan(ts)) fngTs = (long)ts;
  Serial.printf("[F&G] %d %s\n", fngValue, fngClass.c_str());
  return true;
}
static void fetchFx() {
  String r = httpGet("https://api.nbp.pl/api/exchangerates/rates/a/eur/?format=json");
  if (r.length()) { float p = jsonNum(r, "mid"); if (!isnan(p) && p > 0) eurPln = p; }
  r = httpGet("https://api.nbp.pl/api/exchangerates/rates/a/usd/?format=json");
  if (r.length()) { float p = jsonNum(r, "mid"); if (!isnan(p) && p > 0) usdPln = p; }
}
// Szybki skan strumienia w kawalkach (strona TikToka ma ~400 KB,
// liczniki sa przy koncu) - z projektu FlyLokietek Counter.
static bool scanKeys(WiFiClient *stream, const char *keys[], long long results[], int nKeys, bool igStyle) {
  char buf[1200]; int carry = 0; unsigned long t0 = millis();
  int found = 0;
  while (found < nKeys && millis() - t0 < 45000) {
    int avail = stream->available();
    if (avail <= 0) { if (!stream->connected()) break; delay(2); continue; }
    int want = min(avail, (int)sizeof(buf) - carry - 1);
    int got = stream->read((uint8_t *)buf + carry, want);
    if (got <= 0) { delay(2); continue; }
    int len = carry + got; buf[len] = 0;
    for (int k = 0; k < nKeys; k++) {
      if (results[k] >= 0) continue;
      if (igStyle) {
        char *hit = strstr(buf, " Followers");
        if (hit) {
          char *p = hit - 1; long long v = 0, mult = 1; bool any = false;
          while (p >= buf && (isdigit(*p) || *p == ',' || *p == '.')) {
            if (isdigit(*p)) { v += (*p - '0') * mult; mult *= 10; any = true; }
            p--;
          }
          if (any) { results[k] = v; found++; }
        }
      } else {
        char needle[40]; snprintf(needle, sizeof needle, "\"%s\"", keys[k]);
        char *hit = strstr(buf, needle);
        if (hit) {
          char *p = hit + strlen(needle);
          while (*p && *p != ':' && p < buf + len) p++;
          if (*p == ':') {
            p++; while (*p == ' ' || *p == '"') p++;
            if (isdigit(*p)) { results[k] = strtoll(p, nullptr, 10); found++; }
          }
        }
      }
    }
    carry = min(len, 200);
    memmove(buf, buf + len - carry, carry);
  }
  return found == nKeys;
}
static bool fetchKeys(const char *host, const char *path, const char *keys[],
                      long long results[], int nKeys, bool igStyle = false) {
  WiFiClientSecure client;
  client.setInsecure();
  client.setBufferSizes(8192, 1024);
  HTTPClient http;
  String url = String("https://") + host + path;
  if (!http.begin(client, url)) { lastErr = String(host) + " begin"; return false; }
  http.setUserAgent("Mozilla/5.0 (Windows NT 10.0; Win64; x64)");
  http.addHeader("x-ig-app-id", "936619743392459");
  http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
  http.setTimeout(20000);
  int code = http.GET();
  if (code != 200) { lastErr = String(host) + " HTTP " + code; http.end(); return false; }
  bool ok = scanKeys(http.getStreamPtr(), keys, results, nKeys, igStyle);
  http.end();
  if (!ok) lastErr = String(host) + " brak danych";
  return ok;
}
static int socialStep = 0;
static void fetchSocialStep() {
  if (socialStep == 0) {
    const char *keys[1] = {"subscriberCount"}; long long res[1] = {-1};
    fetchKeys("api.socialcounts.org",
              (String("/youtube-live-subscriber-count/") + cfg.ytId).c_str(), keys, res, 1);
    if (res[0] > 0) st.ytSubs = res[0];
  } else if (socialStep == 1) {
    const char *keys[2] = {"followerCount", "heartCount"}; long long res[2] = {-1, -1};
    fetchKeys("www.tiktok.com", (String("/@") + cfg.tt).c_str(), keys, res, 2);
    if (res[0] > 0) st.ttFans = res[0];
    if (res[1] > 0) st.ttLikes = res[1];
  } else {
    const char *keys[1] = {""}; long long res[1] = {-1};
    fetchKeys("www.instagram.com", (String("/") + cfg.ig + "/").c_str(), keys, res, 1, true);
    if (res[0] > 0) st.igFans = res[0];
  }
  socialStep = (socialStep + 1) % 3;
  if (stBoot.ytSubs < 0 && st.ytSubs > 0) stBoot = st;
  Serial.printf("[SOC] YT %lld TT %lld IG %lld\n", st.ytSubs, st.ttFans, st.igFans);
}

// ---------- dashboard: ekrany ----------
#define C_ORANGE 0xFD20
#define C_NAVY 0x000F
static int screen = 1;  // start od nowego ekranu FEAR/GREED
static const int SCREENS = 2;
static const char *screenNames[2] = {"KRYPTO", "FEAR/GREED"};

static String clockStr(bool seconds = false) {
  time_t now = time(nullptr);
  if (now < 100000) return "--:--";
  struct tm lt; localtime_r(&now, &lt);
  char b[12];
  if (seconds) snprintf(b, sizeof(b), "%02d:%02d:%02d", lt.tm_hour, lt.tm_min, lt.tm_sec);
  else snprintf(b, sizeof(b), "%02d:%02d", lt.tm_hour, lt.tm_min);
  return b;
}
static void drawHeader() {
  tftFillRect(0, 0, tftW, 14, C_NAVY);
  tftText(3, 3, clockStr().c_str(), C_WHITE, 1);
  const char *nm = (dispPortrait() && screen == 1) ? "F&G" : screenNames[screen];
  int w = (int)strlen(nm) * 6 - 1;
  tftText(tftW - w - 6, 3, nm, C_CYAN, 1);
  // kropki ekranow w srodku paska naglowka
  for (int i = 0; i < SCREENS; i++)
    tftFillRect(tftW / 2 - (SCREENS * 7 - 3) / 2 + i * 7, 5, 4, 4,
                i == screen ? C_YELLOW : C_GRAY);
}
static String fmtNum(long long n) {
  if (n < 0) return "--";
  String s = String((long)n), out = "";
  int c = 0;
  for (int i = s.length() - 1; i >= 0; i--) {
    out = s[i] + out;
    if (++c % 3 == 0 && i > 0) out = " " + out;
  }
  return out;
}
static const char *compass(int deg) {
  static const char *d[8] = {"N", "NE", "E", "SE", "S", "SW", "W", "NW"};
  return d[((deg + 22) % 360) / 45];
}
static void screenPpg() {
  if (!cfg.owmKey[0]) {
    tftCenter(34, "BRAK KLUCZA OWM", C_RED, 2);
    tftCenter(52, "ustaw w panelu WWW:", C_GRAY, 1);
    tftCenter(68, ipStr().c_str(), C_CYAN, 2);
    return;
  }
  if (!wx.fcOk) {
    tftCenter(44, "POBIERAM...", C_YELLOW, 2);
    if (lastErr.length()) tftCenter(74, lastErr.c_str(), C_RED, 1);
    return;
  }
  const char *v = flyVerdict();
  uint16_t vc = !strcmp(v, "DA SIE LATAC") ? C_GREEN
                : !strcmp(v, "GRANICZNIE") ? C_YELLOW : C_RED;
  if (!strcmp(v, "DA SIE LATAC")) {
    tftCenter(18, "DA SIE LATAC!", vc, 2);
  } else if (!strcmp(v, "ZA SILNY WIATR")) {
    tftCenter(18, "SILNY WIATR", vc, 2);
  } else {
    tftCenter(18, v, vc, 2);
  }
  char b[48];
  float g = wx.fcGust > 0 ? wx.fcGust : wx.fcWind;
  snprintf(b, sizeof(b), "%.1f/%.1f m/s", wx.fcWind, g);
  tftCenter(40, b, C_WHITE, 2);
  snprintf(b, sizeof(b), "%.0f..%.0fC deszcz %d%% %s",
           wx.fcMin, wx.fcMax, (int)(wx.fcPop * 100), compass(wx.fcDeg));
  tftCenter(60, b, C_CYAN, 1);
  // wykres wiatru co 3 h: porywy pomaranczowe, wiatr staly zolty
  int base = 112, maxH = 36;
  for (int i = 0; i < wx.hourCount && i < 8; i++) {
    int x = 8 + i * 19;
    int hg = (int)(min(wx.hourGust[i], 18.0f) / 18.0f * maxH);
    int hw = (int)(min(wx.hourWind[i], 18.0f) / 18.0f * maxH);
    tftFillRect(x, base - hg, 15, hg, C_ORANGE);
    tftFillRect(x, base - hw, 15, hw, C_YELLOW);
    char hb[4]; snprintf(hb, sizeof(hb), "%d", wx.hourLabel[i]);
    tftText(x + 2, base + 3, hb, C_GRAY, 1);
  }
}
static void screenNow() {
  if (!wx.ok) {
    tftCenter(50, cfg.owmKey[0] ? "POBIERAM..." : "BRAK KLUCZA OWM", C_YELLOW, 2);
    return;
  }
  char b[48];
  snprintf(b, sizeof(b), "%.1fC", wx.temp);
  tftText(8, 26, b, C_WHITE, 3);
  String city = cfg.city;
  int comma = city.indexOf(',');
  if (comma > 0) city = city.substring(0, comma);
  tftText(10, 54, city.c_str(), C_CYAN, 1);
  float g = wx.gust > 0 ? wx.gust : wx.wind;
  snprintf(b, sizeof(b), "%.1f/%.1f", wx.wind, g);
  tftText(8, 76, b, C_YELLOW, 2);
  snprintf(b, sizeof(b), "m/s porywy %s", compass(wx.windDeg));
  tftText(10, 96, b, C_GRAY, 1);
  snprintf(b, sizeof(b), "chm. %d%%", wx.clouds);
  tftText(102, 30, b, C_WHITE, 1);
  snprintf(b, sizeof(b), "wilg. %d%%", wx.humidity);
  tftText(102, 44, b, C_WHITE, 1);
  snprintf(b, sizeof(b), "%d hPa", wx.pressure);
  tftText(102, 58, b, C_WHITE, 1);
  if (wx.sunrise && wx.sunset) {
    time_t sr = wx.sunrise, ss = wx.sunset;
    struct tm a, c; localtime_r(&sr, &a); localtime_r(&ss, &c);
    tftText(118, 74, "wschod", C_ORANGE, 1);
    snprintf(b, sizeof(b), "%02d:%02d", a.tm_hour, a.tm_min);
    tftText(118, 84, b, C_ORANGE, 1);
    tftText(118, 98, "zachod", C_ORANGE, 1);
    snprintf(b, sizeof(b), "%02d:%02d", c.tm_hour, c.tm_min);
    tftText(118, 108, b, C_ORANGE, 1);
  }
}
static void counterRow(int y, const char *label, long long val, long long boot, uint16_t col) {
  tftText(6, y, label, col, 2);
  String s = fmtNum(val);
  int w = (int)s.length() * 12 - 2;
  tftText(tftW - w - 6, y, s.c_str(), C_WHITE, 2);
  if (val >= 0 && boot >= 0 && val != boot) {
    char b[24];
    snprintf(b, sizeof(b), "%+lld od startu", val - boot);
    tftText(6, y + 18, b, C_GREEN, 1);
  }
}
static void screenCounters() {
  counterRow(24, "YOUTUBE", st.ytSubs, stBoot.ytSubs, C_RED);
  counterRow(60, "TIKTOK", st.ttFans, stBoot.ttFans, C_CYAN);
  counterRow(96, "INSTAGRAM", st.igFans, stBoot.igFans, C_MAGENTA);
}
static void cryptoRow(int y, const char *label, float price, float change, const char *fmt) {
  tftText(6, y, label, C_YELLOW, 2);
  char b[32];
  if (price > 0) snprintf(b, sizeof(b), fmt, price);
  else snprintf(b, sizeof(b), "--");
  int w = (int)strlen(b) * 12 - 2;
  tftText(tftW - w - 6, y, b, C_WHITE, 2);
  if (price > 0 && change != 0) {
    snprintf(b, sizeof(b), "%+.1f%% 24h", change);
    tftText(6, y + 16, b, change >= 0 ? C_GREEN : C_RED, 1);
  }
}
static void screenCrypto() {
  if (dispPortrait()) {
    // 128 px szerokosci: wartosci bez spacji tysiecy, EUR/USD bez "zl" w linii
    cryptoRow(24, "BTC $", btcPrice, btcChange, "%.0f");
    cryptoRow(60, "LTC $", ltcPrice, ltcChange, "%.1f");
    char b[24];
    tftText(6, 96, "EUR", C_CYAN, 2);
    snprintf(b, sizeof(b), eurPln > 0 ? "%.3f" : "--", eurPln);
    tftText(tftW - ((int)strlen(b) * 12 - 2) - 6, 96, b, C_WHITE, 2);
    tftText(6, 112, "zl", C_GRAY, 1);
    tftText(6, 132, "USD", C_GREEN, 2);
    snprintf(b, sizeof(b), usdPln > 0 ? "%.3f" : "--", usdPln);
    tftText(tftW - ((int)strlen(b) * 12 - 2) - 6, 132, b, C_WHITE, 2);
    tftText(6, 148, "zl", C_GRAY, 1);
    return;
  }
  cryptoRow(22, "BTC $", btcPrice, btcChange, "%.0f");
  cryptoRow(48, "LTC $", ltcPrice, ltcChange, "%.1f");
  tftText(6, 74, "EUR", C_CYAN, 2);
  char b[24];
  snprintf(b, sizeof(b), eurPln > 0 ? "%.3f zl" : "--", eurPln);
  int w = (int)strlen(b) * 12 - 2;
  tftText(tftW - w - 6, 74, b, C_WHITE, 2);
  tftText(6, 100, "USD", C_GREEN, 2);
  snprintf(b, sizeof(b), usdPln > 0 ? "%.3f zl" : "--", usdPln);
  w = (int)strlen(b) * 12 - 2;
  tftText(tftW - w - 6, 100, b, C_WHITE, 2);
}
// Kolor skali Fear & Greed: 0 czerwony -> 50 zolty -> 100 zielony (RGB565)
static uint16_t fngColor(float v) {
  static const struct { float v; uint8_t r, g, b; } stops[5] = {
    {0, 255, 64, 0}, {25, 255, 140, 0}, {50, 255, 220, 0},
    {75, 160, 220, 0}, {100, 0, 200, 80}};
  if (v <= 0) v = 0;
  if (v >= 100) v = 100;
  for (int i = 0; i < 4; i++) {
    if (v <= stops[i + 1].v) {
      float f = (v - stops[i].v) / (stops[i + 1].v - stops[i].v);
      int r = stops[i].r + (int)((stops[i + 1].r - stops[i].r) * f);
      int g = stops[i].g + (int)((stops[i + 1].g - stops[i].g) * f);
      int b = stops[i].b + (int)((stops[i + 1].b - stops[i].b) * f);
      return (uint16_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
    }
  }
  return C_GREEN;
}
static void tftFillCircle(int cx, int cy, int r, uint16_t col) {
  for (int y = -r; y <= r; y++) {
    int w = (int)sqrtf((float)(r * r - y * y));
    tftFillRect(cx - w, cy + y, 2 * w + 1, 1, col);
  }
}
static void screenFearGreedPortrait() {
  // dol: kurs BTC/USD, cena w skali 3 (przy 6 cyfrach spada do skali 2)
  tftCenter(120, "BTC/USD", C_GRAY, 1);
  String btc = btcPrice > 0 ? "$" + fmtNum((long long)(btcPrice + 0.5f)) : String("$--");
  tftCenter(130, btc.c_str(), C_WHITE, btc.length() <= 7 ? 3 : 2);
  if (fngValue < 0) {
    tftCenter(50, "POBIERAM...", C_YELLOW, 2);
    if (lastErr.length()) tftCenter(76, lastErr.c_str(), C_RED, 1);
    return;
  }
  // klasyfikacja w dwoch liniach ("EXTREME" / "FEAR"), bo w jednej sie nie miesci
  int sp = fngClass.indexOf(' ');
  if (sp > 0) {
    tftCenter(18, fngClass.substring(0, sp).c_str(), fngColor(fngValue), 2);
    tftCenter(36, fngClass.substring(sp + 1).c_str(), fngColor(fngValue), 2);
  } else {
    tftCenter(27, fngClass.c_str(), fngColor(fngValue), 2);
  }
  const int cx = 64, cy = 104;
  for (float a = 180.0f; a >= 0.0f; a -= 1.5f) {
    float rad = a * (float)PI / 180.0f;
    uint16_t col = fngColor((180.0f - a) / 1.8f);
    for (int r = 38; r <= 48; r += 2)
      tftFillRect(cx + (int)(r * cosf(rad)) - 1, cy - (int)(r * sinf(rad)) - 1, 3, 3, col);
  }
  // bialy znacznik przecinajacy luk w miejscu wartosci (wybor Martina)
  float rad = (180.0f - fngValue * 1.8f) * (float)PI / 180.0f;
  for (int r = 34; r <= 52; r++)
    tftFillRect(cx + (int)(r * cosf(rad)) - 1, cy - (int)(r * sinf(rad)) - 1, 3, 3, C_WHITE);
  char vb[8];
  snprintf(vb, sizeof(vb), "%d", fngValue);
  // wartosc nizej niz w test4: cale czarne tlo miesci sie wewnatrz luku
  // (promien wewnetrzny 38), wiec nie wycina wciecia w skale
  int vScale = strlen(vb) >= 3 ? 2 : 3;
  int vw = (int)strlen(vb) * 6 * vScale - vScale;
  int vy = vScale == 3 ? 76 : 80;
  tftFillRect((tftW - vw) / 2 - 2, vy - 2, vw + 4, 8 * vScale + 4, C_BLACK);
  tftCenter(vy, vb, C_WHITE, vScale);
  tftText(13, 107, "0", C_GRAY, 1);
  tftText(104, 107, "100", C_GRAY, 1);
}
static void screenFearGreed() {
  if (dispPortrait()) { screenFearGreedPortrait(); return; }
  // dolna linia zawsze: aktualny kurs BTC/USD (Binance BTCUSDT, jak KRYPTO)
  String btc = btcPrice > 0 ? "BTC $" + fmtNum((long long)(btcPrice + 0.5f))
                            : String("BTC $--");
  tftCenter(108, btc.c_str(), C_WHITE, 2);
  if (fngValue < 0) {
    tftCenter(40, "POBIERAM...", C_YELLOW, 2);
    if (lastErr.length()) tftCenter(66, lastErr.c_str(), C_RED, 1);
    return;
  }
  // klasyfikacja, np. "EXTREME GREED" = 13 znakow * 12 px = 154 px, miesci sie
  tftCenter(17, fngClass.c_str(), fngColor(fngValue), 2);
  // luk wskaznika: srodek (80,90), promien 42..52, gora na y=38
  const int cx = 80, cy = 90;
  for (float a = 180.0f; a >= 0.0f; a -= 1.5f) {
    float rad = a * (float)PI / 180.0f;
    uint16_t col = fngColor((180.0f - a) / 1.8f);
    for (int r = 42; r <= 52; r += 2)
      tftFillRect(cx + (int)(r * cosf(rad)) - 1, cy - (int)(r * sinf(rad)) - 1, 3, 3, col);
  }
  // bialy znacznik przecinajacy luk w miejscu wartosci: 0 = lewo, 100 = prawo
  float rad = (180.0f - fngValue * 1.8f) * (float)PI / 180.0f;
  for (int r = 38; r <= 56; r++)
    tftFillRect(cx + (int)(r * cosf(rad)) - 1, cy - (int)(r * sinf(rad)) - 1, 3, 3, C_WHITE);
  // wartosc w srodku luku; cale czarne tlo miesci sie wewnatrz luku
  // (promien wewnetrzny 42), wiec nie wycina wciecia w skale
  char vb[8];
  snprintf(vb, sizeof(vb), "%d", fngValue);
  int vScale = strlen(vb) >= 3 ? 2 : 3;
  int vw = (int)strlen(vb) * 6 * vScale - vScale;
  int vy = vScale == 3 ? 58 : 62;
  tftFillRect((tftW - vw) / 2 - 2, vy - 2, vw + 4, 8 * vScale + 4, C_BLACK);
  tftCenter(vy, vb, C_WHITE, vScale);
  tftText(25, 93, "0", C_GRAY, 1);
  tftText(124, 93, "100", C_GRAY, 1);
}
static void screenClock() {
  tftCenter(24, clockStr(true).c_str(), C_WHITE, 3);
  time_t now = time(nullptr);
  if (now > 100000) {
    struct tm lt; localtime_r(&now, &lt);
    static const char *days[7] = {"niedz.", "pon.", "wt.", "sr.", "czw.", "pt.", "sob."};
    char b[32];
    snprintf(b, sizeof(b), "%s %02d.%02d.%04d", days[lt.tm_wday],
             lt.tm_mday, lt.tm_mon + 1, lt.tm_year + 1900);
    tftCenter(54, b, C_CYAN, 1);
  }
  tftCenter(70, "FLYLOKIETEK", C_YELLOW, 2);
  tftCenter(90, "DASHBOARD " FW_VERSION, C_GRAY, 1);
  tftCenter(104, ipStr().c_str(), C_GREEN, 1);
  char b[40];
  snprintf(b, sizeof(b), "up %lu min  BL %d%%", millis() / 60000, cfg.blBright);
  tftCenter(116, b, C_GRAY, 1);
}
static void tftClearGram() {
  // GRAM ST7735 ma 132x162 w pionie i 162x132 w poziomie (MV zamienia
  // osie) - czyscimy calosc, inaczej poza oknem zostaja resztki
  // poprzedniego ekranu (kropki w poziomie, pas na dole w pionie).
  if (dispPortrait()) {
    tftCmd(0x2A); tftDat16(0); tftDat16(131);
    tftCmd(0x2B); tftDat16(0); tftDat16(161);
  } else {
    tftCmd(0x2A); tftDat16(0); tftDat16(161);
    tftCmd(0x2B); tftDat16(0); tftDat16(131);
  }
  tftCmd(0x2C);
  digitalWrite(PIN_TFT_DC, HIGH);
  static uint8_t buf[512] = {0};
  long total = 162L * 132L;
  while (total > 0) {
    int chunk = total > 256 ? 256 : (int)total;
    SPI.writeBytes(buf, chunk * 2);
    total -= chunk;
  }
}
static void drawScreen() {
  tftClearGram();
  drawHeader();
  switch (screen) {
    case 0: screenCrypto(); break;
    default: screenFearGreed(); break;
  }
}
static void nextScreen() {
  screen = (screen + 1) % SCREENS;
  drawScreen();
}

// ---------- WWW ----------
static String esc(const String &s) {
  String o;
  for (size_t i = 0; i < s.length(); i++) {
    char c = s[i];
    if (c == '&') o += "&amp;";
    else if (c == '<') o += "&lt;";
    else if (c == '>') o += "&gt;";
    else if (c == '"') o += "&quot;";
    else o += c;
  }
  return o;
}

static const char PAGE_HEAD[] =
  "<!DOCTYPE html><html><head><meta charset=utf-8>"
  "<meta name=viewport content='width=device-width,initial-scale=1'>"
  "<title>ESP8266MOD test</title></head>"
  "<body style='font-family:sans-serif;font-size:18px;padding:16px;max-width:560px;margin:auto'>";

static void handleRoot() {
  String h = PAGE_HEAD;
  h += "<h2>ESP8266MOD test " FW_VERSION "</h2>";
  if (apMode) {
    h += "<p>Polacz modul z domowa siecia Wi-Fi:</p>";
    int n = WiFi.scanNetworks();
    if (n > 0) {
      h += "<p>";
      for (int i = 0; i < n && i < 15; i++) {
        h += "<button type=button style='display:block;margin:6px 0;padding:10px 14px;font-size:17px' "
             "onclick='document.getElementById(\"s\").value=this.textContent'>"
             + esc(WiFi.SSID(i)) + "</button>";
      }
      h += "</p>";
    }
    h += "<form method=POST action=/save>"
         "<p>SSID:<br><input id=s name=ssid style='font-size:18px;padding:8px;width:90%'></p>"
         "<p>Haslo:<br><input name=pass type=password style='font-size:18px;padding:8px;width:90%'></p>"
         "<input type=submit value='Zapisz i polacz' style='font-size:20px;padding:14px 32px'>"
         "</form>";
  } else {
    h += "<p>Polaczony z siecia <b>" + esc(WiFi.SSID()) + "</b> (RSSI " + String(WiFi.RSSI()) + " dBm)<br>"
         "IP: <b>" + ipStr() + "</b><br>"
         "Flash: " + String(ESP.getFlashChipRealSize() / (1024 * 1024)) + " MB, "
         "uptime: " + String(millis() / 1000) + " s</p>"
         "<p>Dioda LED: "
         "<a href='/led?m=on'><button style='font-size:17px;padding:10px 18px'>ON</button></a> "
         "<a href='/led?m=off'><button style='font-size:17px;padding:10px 18px'>OFF</button></a> "
         "<a href='/led?m=auto'><button style='font-size:17px;padding:10px 18px'>AUTO (miganie)</button></a></p>"
         "<form method=POST action=/forget onsubmit='return confirm(\"Zapomniec siec Wi-Fi?\")'>"
         "<input type=submit value='Zapomnij siec Wi-Fi' style='font-size:16px;padding:10px 18px'></form>";
  }
  if (!apMode) {
    h += "<h3>Ekrany</h3><p>";
    for (int i = 0; i < SCREENS; i++)
      h += "<a href='/screen?m=" + String(i) + "'><button style='font-size:15px;padding:8px 10px;margin:2px'>"
           + String(screenNames[i]) + "</button></a> ";
    h += "</p><p>Fear &amp; Greed: <b>" +
         (fngValue >= 0 ? String(fngValue) + " (" + esc(fngClass) + ")" : String("brak danych")) +
         "</b><br>BTC/USD: <b>" +
         (btcPrice > 0 ? "$" + fmtNum((long long)(btcPrice + 0.5f)) : String("brak danych")) +
         "</b></p>";
  }
  h += "<h3>Orientacja ekranu</h3><p>";
  {
    static const struct { const char *label; int m; } ori[4] = {
      {"Poziom", 0}, {"Pion", 2}, {"Poziom 180", 1}, {"Pion 180", 3}};
    for (int i = 0; i < 4; i++) {
      h += "<a href='/orient?m=" + String(ori[i].m) + "'><button style='font-size:16px;padding:10px 14px;margin:2px" +
           String(cfg.dispFlip == ori[i].m ? ";background:#cde" : "") + "'>" + ori[i].label + "</button></a> ";
    }
  }
  h += "</p><p><a href='/rotate'><button style='font-size:16px;padding:10px 18px'>"
       "Obroc ekran o 90 stopni</button></a></p>";
  h += "<h3>Wyswietlacz ST7735S - wariant</h3><p>";
  for (int i = 0; i < 6; i++)
    h += "<a href='/disp?m=" + String(i) + "'><button style='font-size:17px;padding:10px 16px;margin:2px'>m"
         + String(i) + "</button></a> ";
  h += "</p><p style='color:#888'>Wybierz wariant, w ktorym biala ramka jest pelna "
       "na wszystkich krawedziach, a pierwszy pasek jest czerwony.</p>";
  h += "<h3>Podswietlenie: <span id=blv>" + String(cfg.blBright) + "</span>%</h3>"
       "<input type=range min=0 max=100 value=" + String(cfg.blBright) +
       " style='width:90%;height:36px' "
       "oninput=\"document.getElementById('blv').textContent=this.value;fetch('/backlight?value='+this.value)\" "
       "onchange=\"fetch('/backlight?value='+this.value+'&save=1')\">";

  h += "<p style='margin-top:24px'><a href=/update>Aktualizacja firmware (OTA)</a></p>"
       "<p style='color:#888'>Kod powstal przy pomocy AI (Muse); testy na sprzecie i decyzje projektowe: FlyLokietek</p>"
       "</body></html>";
  server.send(200, "text/html", h);
}

static void handleSave() {
  String ssid = server.arg("ssid");
  String pass = server.arg("pass");
  ssid.trim();
  if (ssid.length() == 0 || ssid.length() > 32 || pass.length() > 64) {
    server.send(400, "text/plain", "Bledny SSID lub haslo");
    return;
  }
  Config keep = cfg;
  memset(&cfg, 0, sizeof(cfg));
  cfg.blBright = keep.blBright;
  cfg.dispVar = keep.dispVar;
  strcpy(cfg.city, keep.city);
  strcpy(cfg.owmKey, keep.owmKey);
  strcpy(cfg.tt, keep.tt);
  strcpy(cfg.ig, keep.ig);
  strcpy(cfg.ytId, keep.ytId);
  cfg.dispFlip = keep.dispFlip;
  ssid.toCharArray(cfg.ssid, sizeof(cfg.ssid));
  pass.toCharArray(cfg.pass, sizeof(cfg.pass));
  saveCfg();
  Serial.printf("[WiFi] Zapisano siec \"%s\", restart...\n", cfg.ssid);
  server.send(200, "text/html", String(PAGE_HEAD) +
    "<h2>Zapisano</h2><p>Modul restartuje sie i laczy z siecia <b>" + esc(ssid) +
    "</b>. Adres IP znajdziesz w logu UART albo na liscie klientow routera.</p></body></html>");
  delay(600);
  ESP.restart();
}

static void handleForget() {
  forgetCfg();
  Serial.println(F("[WiFi] Zapomniano siec, restart do trybu AP..."));
  server.send(200, "text/html", String(PAGE_HEAD) +
    "<h2>Zapomniano siec</h2><p>Modul restartuje sie w trybie konfiguracji AP \""
    AP_NAME "\" (http://192.168.4.1).</p></body></html>");
  delay(600);
  ESP.restart();
}

static void handleLed() {
  String m = server.arg("m");
  if (m == "on") ledMode = LED_ON;
  else if (m == "off") ledMode = LED_OFF;
  else ledMode = LED_AUTO;
  Serial.printf("[LED] tryb: %s\n", m.c_str());
  server.sendHeader("Location", "/");
  server.send(303, "text/plain", "");
}

static void handleCfg() {
  auto setF = [](char *dst, int n, const String &v) {
    if (v.length() && (int)v.length() <= n) { strncpy(dst, v.c_str(), n); dst[n] = 0; }
  };
  setF(cfg.city, 40, server.arg("city"));
  if (server.arg("owm").length()) setF(cfg.owmKey, 40, server.arg("owm"));
  setF(cfg.tt, 30, server.arg("tt"));
  setF(cfg.ig, 30, server.arg("ig"));
  setF(cfg.ytId, 24, server.arg("yt"));
  saveCfg();
  Serial.println(F("[CFG] zapisano konfiguracje dashboardu"));
  server.sendHeader("Location", "/");
  server.send(303, "text/plain", "");
}

static void handleScreen() {
  screen = constrain(server.arg("m").toInt(), 0, SCREENS - 1);
  drawScreen();
  server.sendHeader("Location", "/");
  server.send(303, "text/plain", "");
}

static void applyOrient(int m) {
  cfg.dispFlip = constrain(m, 0, 3);
  saveCfg();
  tftInit();
  drawScreen();
  static const char *names[4] = {"poziom", "poziom 180", "pion", "pion 180"};
  Serial.printf("[TFT] orientacja: %s (%dx%d)\n", names[cfg.dispFlip], tftW, tftH);
}
static void handleOrient() {
  applyOrient(server.arg("m").toInt());
  server.sendHeader("Location", "/");
  server.send(303, "text/plain", "");
}
static void handleRotate() {
  // cykl co 90 stopni: poziom -> pion -> poziom 180 -> pion 180
  static const int cycle[4] = {0, 2, 1, 3};
  int idx = 0;
  for (int i = 0; i < 4; i++) if (cycle[i] == cfg.dispFlip) idx = i;
  applyOrient(cycle[(idx + 1) % 4]);
  server.sendHeader("Location", "/");
  server.send(303, "text/plain", "");
}

static void handleBacklight() {
  if (server.hasArg("value")) {
    cfg.blBright = constrain(server.arg("value").toInt(), 0, 100);
    applyBacklight();
    if (server.hasArg("save")) {
      saveCfg();
      Serial.printf("[TFT] podswietlenie %d%%\n", cfg.blBright);
    }
  }
  server.send(200, "text/plain", String(cfg.blBright));
}

static void handleDisp() {
  int m = server.arg("m").toInt();
  dispApplyVariant(m);
  cfg.dispVar = dispVariant;
  saveCfg();
  tftInit();
  drawScreen();
  Serial.printf("[TFT] wariant m%d (col %d, row %d, madctl 0x%02X, inv %d)\n",
                dispVariant, dispCol, dispRow, dispMadctl, dispInv ? 1 : 0);
  server.sendHeader("Location", "/");
  server.send(303, "text/plain", "");
}

static void handleUpdatePage() {
  server.send(200, "text/html", String(PAGE_HEAD) +
    "<h2>Aktualizacja firmware (OTA)</h2>"
    "<p>Aktualna wersja: <b>" FW_VERSION "</b></p>"
    "<form method=POST action=/update enctype=multipart/form-data>"
    "<label style='display:inline-block;font-size:22px;padding:16px 40px;background:#eee;border:2px solid #888;border-radius:8px;cursor:pointer'>"
    "Wybierz plik<input type=file name=firmware accept=.bin style='display:none' "
    "onchange='document.getElementById(\"fn\").textContent=this.files[0].name'></label>"
    "<div id=fn style='margin:12px 0'></div>"
    "<input type=submit value='Wgraj firmware' style='font-size:22px;padding:16px 40px'>"
    "</form></body></html>");
}

// ---------- komendy UART ----------
static void handleSerial() {
  static String line;
  while (Serial.available()) {
    char c = Serial.read();
    if (c == '\r') continue;
    if (c != '\n') {
      if (line.length() < 80) line += c;
      continue;
    }
    line.trim();
    if (line.length()) {
      Serial.printf("> %s\n", line.c_str());
      String cmd = line;
      cmd.toLowerCase();
      if (cmd == "help") {
        Serial.println(F("Komendy: help | status | ip | led on | led off | led auto | disp 0..5 | bl 0..100 | screen 0..1 | orient 0..3 (0=poziom 2=pion) | forget | restart"));
      } else if (cmd.startsWith("screen ")) {
        screen = constrain(cmd.substring(7).toInt(), 0, SCREENS - 1);
        drawScreen();
        Serial.printf("[TFT] ekran %s\n", screenNames[screen]);
      } else if (cmd.startsWith("orient ")) {
        applyOrient(cmd.substring(7).toInt());
      } else if (cmd.startsWith("bl ")) {
        cfg.blBright = constrain(cmd.substring(3).toInt(), 0, 100);
        applyBacklight();
        saveCfg();
        Serial.printf("[TFT] podswietlenie %d%%\n", cfg.blBright);
      } else if (cmd.startsWith("disp ")) {
        dispApplyVariant(cmd.substring(5).toInt());
        cfg.dispVar = dispVariant;
        saveCfg();
        tftInit();
        drawScreen();
        Serial.printf("[TFT] wariant m%d\n", dispVariant);
      } else if (cmd == "status") {
        printStatus();
      } else if (cmd == "ip") {
        Serial.printf("http://%s  OTA: http://%s/update\n", ipStr().c_str(), ipStr().c_str());
      } else if (cmd == "led on")   { ledMode = LED_ON;   Serial.println(F("LED ON")); }
      else if (cmd == "led off")  { ledMode = LED_OFF;  Serial.println(F("LED OFF")); }
      else if (cmd == "led auto") { ledMode = LED_AUTO; Serial.println(F("LED AUTO (miganie)")); }
      else if (cmd == "forget") {
        forgetCfg();
        Serial.println(F("Zapomniano siec Wi-Fi, restart do trybu AP..."));
        delay(300);
        ESP.restart();
      } else if (cmd == "restart") {
        Serial.println(F("Restart..."));
        delay(300);
        ESP.restart();
      } else {
        Serial.println(F("Nieznana komenda, wpisz: help"));
      }
    }
    line = "";
  }
}

// ---------- main ----------
void setup() {
  pinMode(PIN_TFT_CS, OUTPUT);
  digitalWrite(PIN_TFT_CS, HIGH);   // wyswietlacz nie slucha smieci na SPI przy starcie
  pinMode(PIN_TFT_RST, OUTPUT);
  digitalWrite(PIN_TFT_RST, LOW);   // trzymaj sterownik w resecie do inicjalizacji
  pinMode(PIN_LED, OUTPUT);
  pinMode(15, INPUT);  // opcjonalny przycisk zmiany ekranu (do 3,3 V)
  ledWrite(true);
  Serial.begin(115200);
  delay(300);
  Serial.println();
  Serial.println(F("======================================"));
  Serial.printf("ESP8266MOD test %s\n", FW_VERSION);
  Serial.println(F("Kod powstal przy pomocy AI (Muse);"));
  Serial.println(F("testy na sprzecie i decyzje projektowe: FlyLokietek"));
  Serial.println(F("======================================"));

  bool have = loadCfg();
  delay(800);  // sterownik wyswietlacza musi sie ustabilizowac po starcie
  applyBacklight();
  dispApplyVariant(cfg.dispVar);
  tftInit();
  if (have) drawSplash("LACZE Z WI-FI", C_YELLOW, cfg.ssid, "...", "");
  else drawSplash("BRAK KONFIGURACJI", C_RED, AP_NAME, "...", "tryb konfiguracji");
  WiFi.persistent(false);
  WiFi.hostname(HOSTNAME);
  if (have) {
    Serial.printf("[WiFi] Lacze z siecia \"%s\"...\n", cfg.ssid);
    WiFi.mode(WIFI_STA);
    WiFi.begin(cfg.ssid, cfg.pass);
    unsigned long t0 = millis();
    unsigned long lastReinit = millis();
    int dots = -1;
    while (WiFi.status() != WL_CONNECTED && millis() - t0 < 20000) {
      ledWrite((millis() / 150) % 2 == 0);
      if (millis() - lastReinit >= 2000) {
        // wczesna inicjalizacja czasem nie lapie (bialy ekran) - powtarzamy
        lastReinit = millis();
        tftInit();
        dots = -1;
      }
      int d = (int)((millis() - t0) / 500) % 4;
      if (d != dots) {  // animowane kropki na ekranie startowym
        dots = d;
        String st = "LACZE Z WI-FI";
        for (int i = 0; i < d; i++) st += ".";
        drawSplash(st.c_str(), C_YELLOW, cfg.ssid, "...", "");
      }
      delay(50);
    }
  }
  if (WiFi.status() != WL_CONNECTED) {
    apMode = true;
    WiFi.mode(WIFI_AP);
    WiFi.softAP(AP_NAME);
    Serial.printf("[WiFi] Tryb konfiguracji: polacz sie z AP \"%s\" i otworz http://192.168.4.1\n", AP_NAME);
  } else {
    Serial.printf("[WiFi] Polaczono, IP: %s\n", WiFi.localIP().toString().c_str());
    configTime(3600, 3600, "pool.ntp.org");
    setenv("TZ", "CET-1CEST,M3.5.0,M10.5.0/3", 1);
    tzset();
    if (MDNS.begin(HOSTNAME)) Serial.printf("[mDNS] http://%s.local\n", HOSTNAME);
  }
  tftInit();  // pewna inicjalizacja przed splash z adresem IP
  if (apMode)
    drawSplash("BRAK POLACZENIA", C_RED, AP_NAME, ipStr().c_str(), "tryb konfiguracji");
  else
    drawSplash("POLACZONO Z WI-FI", C_GREEN, WiFi.SSID().c_str(),
               ipStr().c_str(), HOSTNAME ".local");
  {  // adres IP zostaje na ekranie 3,5 s, zeby dalo sie go przeczytac
    unsigned long t0 = millis();
    while (millis() - t0 < 3500) { ledUpdate(); delay(50); }
  }

  server.on("/", handleRoot);
  server.on("/save", HTTP_POST, handleSave);
  server.on("/forget", HTTP_POST, handleForget);
  server.on("/led", handleLed);
  server.on("/disp", handleDisp);
  server.on("/cfg", HTTP_POST, handleCfg);
  server.on("/screen", handleScreen);
  server.on("/orient", handleOrient);
  server.on("/rotate", handleRotate);
  server.on("/flip", handleRotate);  // stary adres przycisku obrotu
  server.on("/backlight", handleBacklight);
  server.on("/update", HTTP_GET, handleUpdatePage);
  updater.setup(&server, "/update");  // sprawdzony mechanizm OTA z biblioteki
  server.begin();

  drawScreen();
  Serial.printf("[TFT] ST7735S init, wariant m%d, podswietlenie %d%%\n", dispVariant, cfg.blBright);

  printStatus();
  Serial.println(F("Wpisz 'help' aby zobaczyc komendy UART."));
}

void loop() {
  server.handleClient();
  // przycisk na GPIO15 (opcjonalny, zwierany do 3,3 V) - nastepny ekran
  {
    static int lastBtn = 0;
    static unsigned long btnAt = 0;
    int btn = digitalRead(15);
    if (btn && !lastBtn && millis() - btnAt > 300) {
      btnAt = millis();
      nextScreen();
    }
    lastBtn = btn;
  }
  // rotacja ekranow co 8 s
  static unsigned long lastRotate = 0;
  if (millis() - lastRotate >= 8000) {
    lastRotate = millis();
    nextScreen();
  }
  // naglowek (zegar) odswiezany co sekunde
  static unsigned long lastSec = 0;
  if (millis() - lastSec >= 1000) {
    lastSec = millis();
    drawHeader();
  }
  // pobieranie danych (tylko STA)
  if (!apMode) {
    static unsigned long lastCrypto = 0, lastFx = 0, lastFng = 0;
    unsigned long now = millis();
    // indeks zmienia sie raz na dobe: co 30 min, a przy bledzie ponow za minute
    unsigned long fngEvery = fngValue >= 0 ? 1800000UL : 60000UL;
    if (now > 3000 && (lastCrypto == 0 || now - lastCrypto >= 60000)) {
      lastCrypto = now;
      fetchCrypto();  // BTC/LTC co minute; kurs BTC jest tez na FEAR/GREED
      drawScreen();
    } else if (now > 5000 && (lastFng == 0 || now - lastFng >= fngEvery)) {
      lastFng = now;
      if (fetchFearGreed() && screen == 1) drawScreen();
    } else if (now > 9000 && (lastFx == 0 || now - lastFx >= 3600000)) {
      lastFx = now;
      fetchFx();  // EUR/USD z NBP co godzine, na ekran KRYPTO
      if (screen == 0) drawScreen();
    }
  }
  if (!apMode) MDNS.update();
  handleSerial();
  ledUpdate();

  static bool dispReinitDone = false;
  if (!dispReinitDone && millis() > 4000) {
    dispReinitDone = true;
    tftInit();
    drawScreen();
    Serial.println(F("[TFT] automatyczna re-inicjalizacja po starcie"));
  }
  static unsigned long lastBeat = 0;
  if (millis() - lastBeat >= 10000) {
    lastBeat = millis();
    if (apMode) {
      Serial.printf("[beat] uptime %lu s, AP \"%s\", http://%s, heap %u B\n",
                    millis() / 1000, AP_NAME, ipStr().c_str(), ESP.getFreeHeap());
    } else {
      Serial.printf("[beat] uptime %lu s, %s, RSSI %d dBm, heap %u B\n",
                    millis() / 1000, ipStr().c_str(), WiFi.RSSI(), ESP.getFreeHeap());
    }
  }
}
