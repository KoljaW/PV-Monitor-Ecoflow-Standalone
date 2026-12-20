// Seiten des LCD. Reine Darstellung: bekommt alle Daten im UiContext und
// füllt einen LcdScreen. Keine Hardware, keine Zeitabfragen -> am PC testbar.
#pragma once
#include <cstdint>

#include "calc.h"
#include "energy.h"
#include "lcd_screen.h"

namespace pv {

enum class PageId : uint8_t {
  Main = 0,
  Today,
  Big,
  Tip,
  Info,
  // Sonderseiten (nicht in der Seitenfolge)
  Message,
  Setup,
  HoldCountdown,
  FactoryReset,
  Boot,
  SafeMode,
  Count
};

enum class BigField : uint8_t { Sun = 0, House = 1, Grid = 2, Soc = 3 };

// Fehlercodes (siehe docs/Wartungsanleitung.md)
enum ErrorCode : uint8_t {
  E_NONE = 0,
  E_WIFI = 1,          // Kein WLAN
  E_CLOUD = 2,         // Internet/EcoFlow nicht erreichbar
  E_AUTH = 3,          // Login/Schlüssel abgelehnt
  E_STREAM_OFFLINE = 4,  // Akku meldet sich nicht
  E_SHELLY = 5,        // Shelly nicht erreichbar
  E_SHELLY_AUTH = 6,   // Shelly-Passwort falsch
  E_SN = 7,            // keine Daten zur Seriennummer
  E_TIME = 8,          // Uhrzeit nicht gestellt
  E_LDR = 9,           // Lichtsensor gestört
  E_SAFE = 10,         // abgesicherter Modus
  E_NOCONFIG = 11,     // Einrichtung fehlt
  E_SLAVE = 12,        // Nebengerät statt Hauptgerät
  E_BADDATA = 13,      // viele unlesbare Nachrichten
  E_MEMORY = 14,       // Speicher knapp
  E_COUNT
};

const char* errorShortText(ErrorCode e);  // für Webinterface/Protokoll

struct UiContext {
  Model model;
  DayTotals today;
  bool tipActive = false;
  // Info
  bool timeValid = false;
  int hour = 0, minute = 0, day = 0, month = 0, year = 0;
  char ip[16] = "";
  int rssi = 0;
  char version[16] = "";
  uint32_t errorMask = 0;  // Bit n = ErrorCode n
  // Einstellungen der Darstellung
  bool showBattPower = false;
  BigField bigField = BigField::Sun;
  bool shellyConfigured = false;
  bool ecoflowConfigured = true;
  // Sonderseiten
  char apSsid[33] = "";
  char apPass[17] = "";
  char apIp[16] = "192.168.4.1";
  bool setupStaConnected = false;  // während der Einrichtung schon im WLAN
  int holdSeconds = 0;             // Taster-Countdown
  ErrorCode message = E_NONE;      // Meldungsseite
};

void renderPage(PageId id, const UiContext& ctx, LcdScreen& out);

// Welche Meldung soll (abwechselnd mit der Standardseite) erscheinen?
// Gibt E_NONE zurück, wenn keine Vollbildmeldung nötig ist.
ErrorCode primaryMessage(uint32_t errorMask);

// Seitenfolge ---------------------------------------------------------------
struct PageTiming {
  uint16_t msgOnS = 5;          // Vollbildmeldung so lange zeigen ...
  uint16_t msgOffS = 5;         // ... dann so lange die Werte
  uint16_t tipAltS = 10;        // ohne Durchblättern: Tipp/Standardseite im Wechsel je ... s
  uint16_t manualReturnS = 120; // nach Tastendruck so lange auf der Seite bleiben
};

class PageRotator {
 public:
  void setTiming(const PageTiming& t) { tm_ = t; }
  // enabledMask: Bit je PageId (Main immer an); autoRotateS = 0 -> kein Durchblättern
  void configure(uint8_t enabledMask, uint16_t autoRotateS);
  // Ein Takt; liefert die aktuelle Seite. msgActive: Meldung gerade nötig
  PageId tick(float dtS, bool tipActive, ErrorCode msg);
  void next(bool tipActive);  // kurzer Tastendruck
  PageId current() const { return cur_; }
  void toMain() { cur_ = PageId::Main; t_ = 0; }

 private:
  bool enabled(PageId p, bool tipActive) const;
  PageTiming tm_;
  uint8_t mask_ = 1;
  uint16_t rotS_ = 0;
  PageId cur_ = PageId::Main;
  float t_ = 0, msgT_ = 0;
  uint32_t manualHoldS_ = 0;
  float manualT_ = 0;
};

}  // namespace pv
