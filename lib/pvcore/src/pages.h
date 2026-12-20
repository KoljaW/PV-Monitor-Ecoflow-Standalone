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

enum class BigField : uint8_t {
  Sun = 0, House = 1, Grid = 2, Soc = 3, BattPower = 4, Stream = 5, Surplus = 6, Clock = 7,
  SunToday = 8, HouseToday = 9, ImportToday = 10, ExportToday = 11, Autarky = 12, Count
};
constexpr int kBigFields = static_cast<int>(BigField::Count);
const char* bigFieldName(BigField f);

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
  // Simulation (Experte): Werte sind nicht echt
  bool simActive = false;
  bool simBanner = false;          // Datenseiten zeigen kurz „Simulation“ statt der ersten Zeile
  int simHour = -1, simMinute = 0; // simulierte Uhrzeit (Infoseite)
};

void renderPage(PageId id, const UiContext& ctx, LcdScreen& out);

// Welche Meldung soll (abwechselnd mit der Standardseite) erscheinen?
// Gibt E_NONE zurück, wenn keine Vollbildmeldung nötig ist.
ErrorCode primaryMessage(uint32_t errorMask);

// Großanzeige: ist der Wert gerade sinnvoll? (skipIdle: z. B. Sonne nachts überspringen)
bool bigFieldUseful(BigField f, const UiContext& c, bool skipIdle);

// Wechselt auf der Großanzeige durch die gewählten Werte (Bit je BigField).
class BigCycler {
 public:
  BigField tick(float dtS, uint16_t mask, uint16_t cycleS, bool skipIdle, const UiContext& c);

 private:
  int idx_ = -1;
  float t_ = 0;
};

// Seitenfolge ---------------------------------------------------------------
struct PageTiming {
  uint16_t msgOnS = 5;          // Vollbildmeldung so lange zeigen ...
  uint16_t msgOffS = 5;         // ... dann so lange die Werte
  uint16_t tipAltS = 10;        // ohne Durchblättern: Tipp/Standardseite im Wechsel je ... s
  uint16_t manualReturnS = 120; // nach Blättern so lange auf der Seite bleiben; 0 = bleiben, bis fortgesetzt wird
};

class PageRotator {
 public:
  void setTiming(const PageTiming& t) { tm_ = t; }
  // enabledMask: Bit je PageId (Main immer an); autoRotateS = 0 -> kein Durchblättern
  void configure(uint8_t enabledMask, uint16_t autoRotateS);
  // Ein Takt; liefert die aktuelle Seite. msgActive: Meldung gerade nötig
  PageId tick(float dtS, bool tipActive, ErrorCode msg);
  void next(bool tipActive);  // kurzer Tastendruck
  // Blättern aus dem Webinterface: dir = +1/-1; all = auch ausgeschaltete Seiten (Vorschau)
  void step(int dir, bool tipActive, bool all);
  PageId current() const { return cur_; }
  // Automatik nach manuellem Blättern wieder aufnehmen (Knopf „Weiter“ im Webinterface)
  void resume();
  // Pause nach manuellem Blättern: -1 = keine, -2 = angehalten bis resume(), sonst Restsekunden
  int holdLeftS() const;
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
  bool preview_ = false;  // aktuelle Seite ist ausgeschaltet, nur zur Vorschau gewählt
};

}  // namespace pv
