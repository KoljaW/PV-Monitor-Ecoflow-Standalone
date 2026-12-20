// Alle Einstellungen des Geräts. Geheimnisse (Passwörter, Schlüssel, E-Mail)
// werden NIE nach JSON ausgegeben (weder Webinterface noch Sicherung);
// dort erscheint nur "...Set": true/false.
#pragma once
#include <cstdint>

#include "brightness.h"
#include "calc.h"
#include "lcd_screen.h"
#include "pages.h"
#include "status_led.h"

namespace pv {

enum class EcoflowMode : uint8_t { Off = 0, AppLogin = 1, OpenApi = 2 };
enum class ShellyGenPref : uint8_t { Auto = 0, Gen1 = 1, Gen2Plus = 2 };

struct Settings {
  static constexpr uint16_t kVersion = 1;
  uint16_t version = kVersion;

  // WLAN
  char wifiSsid[33] = "";
  char wifiPass[65] = "";  // geheim
  uint8_t wifiTxQdBm = 0;  // Sendeleistung in 0,25 dBm (0 = Standard/Maximum); hilft bei schwachen C3-Boards

  // Webinterface (Hash + Salz, PBKDF2-HMAC-SHA256)
  char webPassHash[65] = "";  // geheim
  char webSalt[33] = "";

  // EcoFlow
  EcoflowMode efMode = EcoflowMode::Off;
  char efEmail[96] = "";     // personenbezogen -> wie Geheimnis behandelt
  char efPassword[96] = "";  // geheim
  char efAccessKey[64] = ""; // geheim
  char efSecretKey[96] = ""; // geheim
  char efSn[24] = "";
  char efApiHost[48] = "api-e.ecoflow.com";
  uint16_t openApiPollS = 15;
  bool consentGiven = false;  // Nutzerin/Nutzer hat der Speicherung zugestimmt

  // Shelly
  bool shellyEnabled = false;
  char shellyHost[64] = "";
  char shellyUser[24] = "admin";
  char shellyPass[64] = "";  // geheim
  uint16_t shellyPollMs = 3000;
  ShellyGenPref shellyGen = ShellyGenPref::Auto;
  uint8_t shellyMask = 7;  // Bit i = Phase/Kanal i zählt zur Netzsumme (Standard: alle)
  uint8_t shellyKind = 0;  // Gen2+: 0 automatisch, 1 dreiphasig (EM), 2 Einzelkanäle (EM1)

  CalcSettings calc;

  // Anzeige
  LcdRom lcdRom = LcdRom::A00;
  uint8_t lcdAddr = 0;      // 0 = automatisch suchen
  // Seitenfolge (ab 0.9.13): Platz-Codes (pages.h), erste = Startseite; werksseitig nur die Hauptwerte
  uint8_t pageOrder[kPageSlots] = {0};
  uint8_t pageCount = 1;
  uint16_t rotateS = 0;     // 0 = nicht durchblättern
  bool showBattPower = false;
  BigField bigField = BigField::Sun;  // alt (bis 0.9.1): nur ein Wert
  uint16_t bigMask = (1u << 0) | (1u << 1) | (1u << 3);  // Großanzeige: gewählte Werte (Bit je BigField)
  uint16_t bigCycleS = 8;     // Wechsel alle ... s (0 = kein Wechsel, nur wenn ein Wert wegfällt)
  bool bigSkipIdle = true;    // Unwichtiges überspringen (Sonne nachts, ruhender Akku ...)
  uint16_t tipThresholdW = 400;
  uint16_t tipMinMinutes = 10;
  PageTiming pageTiming;
  // Blättern im Webinterface (Pfeile am Display-Spiegel)
  bool webPageNav = true;    // erlaubt
  bool webPageWake = false;  // weckt die Anzeige im Dunkeln (sonst nur Spiegel im Web)
  bool webPageAll = false;   // auch ausgeschaltete Seiten zur Vorschau zeigen
  uint8_t lcdColor = 0;      // Farbe des Display-Bilds im Webinterface (0 gelbgrün, 1 blau, 2 grün, 3 bernstein, 4 weiß)

  // Weiße Status-LED (GPIO0)
  LedSettings led;

  // Helligkeit
  BrightnessSettings bright;
  bool nightEnabled = false;
  uint16_t nightStartMin = 23 * 60;
  uint16_t nightEndMin = 6 * 60;

  // System
  char tz[48] = "CET-1CEST,M3.5.0,M10.5.0/3";
  char ntpServer[48] = "pool.ntp.org";
  char hostname[24] = "pvmonitor";
  int8_t restartHour = -1;  // täglicher Neustart zur vollen Stunde (0..23 Ortszeit), -1 = aus

  bool hasWebPassword() const { return webPassHash[0] != 0; }
  bool ecoflowConfigured() const;
  void clampAll();  // Werte in gültige Bereiche bringen
};

}  // namespace pv
