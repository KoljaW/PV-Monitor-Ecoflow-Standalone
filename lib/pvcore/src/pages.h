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
  SunToday = 8, HouseToday = 9, ImportToday = 10, ExportToday = 11, Autarky = 12,
  BattIcon = 13, ChargedToday = 14, DeliveredToday = 15, Count
};
static_assert(static_cast<int>(BigField::Count) <= 16, "Platz-Codes 16..31: PageRotator::setIdle hat 32 Bit");
constexpr int kBigFields = static_cast<int>(BigField::Count);
const char* bigFieldName(BigField f);
constexpr uint32_t kTodayMask = (1u << static_cast<int>(BigField::SunToday)) | (1u << static_cast<int>(BigField::HouseToday)) |
                                (1u << static_cast<int>(BigField::ImportToday)) | (1u << static_cast<int>(BigField::ExportToday));  // Seite „Heute“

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
  uint32_t zeroMask = 0;           // Werte, die gerade 0 sind und ausgeblendet werden (Bit je BigField, von ZeroFilter)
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

// Welche Werte sind gerade 0 und werden ausgeblendet? Mit Hysterese und Wartezeit, damit an der Grenze nichts zappelt:
// ausblenden nach 60 s unter 10 W, einblenden nach 5 s ab 20 W. Fehlende Werte gelten nie als 0 (sie zeigen „--“),
// Akkustand und Uhrzeit auch nicht (0 % ist eine wichtige Angabe).
class ZeroFilter {
 public:
  static constexpr float kHideS = 60, kShowS = 5;
  uint32_t update(const UiContext& c, float dtS);

 private:
  uint32_t zero_ = 0, known_ = 0;
  float t_[kBigFields] = {0};
};

// Großansicht: Ist der Wert überhaupt bekannt? (0 behandelt ZeroFilter)
bool bigFieldUseful(BigField f, const UiContext& c);

// Welche Seite kommt wirklich aufs Display? Sonderseiten gehen vor, aber keine darf hängen bleiben: Ist ein WLAN
// eingerichtet, endet die Einrichtungsseite nach setupShowUntil von selbst oder sofort per Taster/Webinterface (setupHidden).
struct PageChoice {
  bool safe = false;            // abgesicherter Modus
  bool overlay = false;         // Doppelklick-Seite läuft
  PageId overlayPage = PageId::Info;
  bool setupMode = false;       // Hotspot bewusst geöffnet (Taster) oder Ersteinrichtung
  bool apActive = false;        // Hotspot offen
  bool wifiConfigured = false;
  bool wifiUp = false;
  bool setupTimeLeft = false;   // jetzt < setupShowUntil
  bool setupHidden = false;     // vom Nutzer weggedrückt
  bool sim = false;
  bool firstMinute = false;
  ErrorCode msg = E_NONE;
};
PageId choosePage(PageId normal, const PageChoice& c);

// Startbild (die ersten Sekunden nach dem Einschalten): Name, Version, Ladebalken. progress 0..1. Benutzt immer
// dieselben eigenen Zeichen, damit das LCD während der Animation nichts neu laden muss (kein Flackern).
void renderBoot(const char* version, float progress, LcdScreen& out);

// Seitenfolge ---------------------------------------------------------------
// Eine Seite in der Folge ist ein „Platz-Code“: 0, 1, 3, 4 = PageId Main, Today, Tip, Info; 16 + BigField = Großansicht
// mit genau einem Wert. (2 war bis 0.9.24 „Großanzeige im Wechsel“; settingsFromJson ersetzt sie durch die Einzelseiten.) Die erste Seite der Folge ist die Startseite.
constexpr uint8_t kSlotBig0 = 16;
constexpr uint8_t kSlotBigCycleOld = 2;
constexpr int kPageSlots = 4 + kBigFields;  // jede Seite höchstens einmal
inline bool slotValid(uint8_t c) { return (c < 5 && c != kSlotBigCycleOld) || (c >= kSlotBig0 && c < kSlotBig0 + kBigFields); }
inline PageId slotPage(uint8_t c) { return c >= kSlotBig0 ? PageId::Big : static_cast<PageId>(c); }
inline int slotBig(uint8_t c) { return c >= kSlotBig0 ? c - kSlotBig0 : -1; }
constexpr uint8_t kSlotTip = static_cast<uint8_t>(PageId::Tip);
// Folge bereinigen: ungültige und doppelte raus, nie leer, Tipp nie Startseite. Gibt die neue Länge zurück.
int normalizePageOrder(uint8_t* order, int n);
struct PageTiming {
  uint16_t msgOnS = 5;          // Vollbildmeldung so lange zeigen ...
  uint16_t msgOffS = 5;         // ... dann so lange die Werte
  uint16_t tipAltS = 10;        // ohne Durchblättern: Tipp/Standardseite im Wechsel je ... s
  uint16_t manualReturnS = 120; // nach Blättern so lange auf der Seite bleiben; 0 = bleiben, bis fortgesetzt wird
};

class PageRotator {
 public:
  void setTiming(const PageTiming& t) { tm_ = t; }
  // order: Seitenfolge (Platz-Codes, erste = Startseite); autoRotateS = 0 -> kein Durchblättern
  void configure(const uint8_t* order, int n, uint16_t autoRotateS);
  // Seiten, die gerade nichts zu sagen haben (Bit je Platz-Code, z. B. „Sonne groß“ nachts): beim Blättern überspringen
  // zeroMask: Wert ist 0 – das gilt auch für die Startseite, dann übernimmt so lange die nächste Seite der Folge
  void setIdle(uint32_t idleMask, uint32_t zeroMask = 0) {
    idle_ = idleMask | zeroMask;
    zero_ = zeroMask;
  }
  // Ein Takt; liefert die aktuelle Seite. msgActive: Meldung gerade nötig
  PageId tick(float dtS, bool tipActive, ErrorCode msg);
  void next(bool tipActive);  // kurzer Tastendruck
  // Blättern aus dem Webinterface: dir = +1/-1; all = auch ausgeschaltete Seiten (Vorschau)
  void step(int dir, bool tipActive, bool all);
  uint8_t current() const { return cur_; }  // Platz-Code
  PageId currentPage() const { return slotPage(cur_); }
  int position() const { return indexOf(cur_); }  // 0-basiert, -1 = Vorschau (nicht in der Folge)
  // Automatik nach manuellem Blättern wieder aufnehmen (Knopf „Weiter“ im Webinterface)
  void resume();
  void home();  // sofort zur Startseite, Automatik läuft weiter
  // Pause nach manuellem Blättern: -1 = keine, -2 = angehalten bis resume(), sonst Restsekunden
  int holdLeftS() const;

 private:
  int indexOf(uint8_t c) const;
  uint8_t homeSlot() const;  // erste Seite der Folge, die etwas zu zeigen hat
  bool usable(uint8_t c, bool tipActive) const;  // in der Folge und gerade sinnvoll
  void go(int dir, bool tipActive, bool all);
  PageTiming tm_;
  uint8_t order_[kPageSlots] = {0};
  int n_ = 1;
  uint32_t idle_ = 0, zero_ = 0;
  uint16_t rotS_ = 0;
  uint8_t cur_ = 0;
  bool configured_ = false;
  float t_ = 0, msgT_ = 0;
  uint32_t manualHoldS_ = 0;
  float manualT_ = 0;
  bool preview_ = false;  // aktuelle Seite ist ausgeschaltet, nur zur Vorschau gewählt
};

}  // namespace pv
