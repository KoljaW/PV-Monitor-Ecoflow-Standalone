// Gemeinsamer Zustand aller Aufgaben (Tasks). Zugriff nur mit StateLock.
#pragma once
#include "timeutil.h"
#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>

#include "api_parsers.h"
#include "calc.h"
#include "datalog.h"
#include "datastore.h"
#include "energy.h"
#include "settings.h"

enum class SrcState : uint8_t { Off = 0, Connecting, Online, AuthError, Error, DeviceOffline, NoData };
const char* srcStateText(SrcState s);

struct SourceStatus {
  SrcState state = SrcState::Off;
  char detail[72] = "";
  uint64_t lastDataMs = 0;
  time_t lastDataEpoch = 0;
  uint64_t lastTransportOkMs = 0;
  uint32_t messages = 0, badMessages = 0, reconnects = 0, logins = 0;
  bool deviceOffline = false;
  int lastHttp = 0;
};

// Simulation („Freies Spiel“, Experte): nur im Arbeitsspeicher. Nach einem Neustart ist sie aus.
// Solange sie läuft, werden echte EcoFlow- und Shelly-Werte nicht genommen und nichts in den Flash
// geschrieben; die simulierten Tageswerte und Kurven verschwinden beim Ausschalten (docs/Simulation.md).
struct SimState {
  bool active = false;
  uint8_t scenario = 0;
  uint16_t speed = 1;        // Zeitraffer: 1, 10, 60, 360
  uint16_t autoOffMin = 60;  // schaltet sich nach ... min selbst aus (0 = nie)
  int16_t startMin = -1;     // Startuhrzeit (Minute des Tages), -1 = jetzige Uhrzeit
  uint64_t sinceMs = 0;
  uint32_t gen = 0;          // steigt bei jeder Änderung (Quelle startet neu)
  // von der Simulation gemeldet (für Anzeige und Aufzeichnung)
  float clockMin = -1;       // simulierte Uhrzeit
  uint32_t date = 0;         // simuliertes Datum JJJJMMTT
  float cloud = 0;
  char device[20] = "";
};

struct AppState {
  SemaphoreHandle_t mtx = nullptr;

  pv::Settings cfg;
  uint32_t cfgGen = 0;  // steigt bei jeder Änderung -> Aufgaben laden neu
  bool credentialsChanged = false;

  pv::DataStore ds;
  SourceStatus ef, shelly;
  char shellyModel[24] = "";
  int shellyGen = 0;
  // Shelly: alle Messwerte der letzten Abfrage (Anzeige im Webinterface) und Verbindungsgüte
  pv::ShellyReading shellyR;
  bool shellyHasR = false;
  char shellyMode[8] = "";   // "Gen1", "EM", "EM1"
  char shellyIp[16] = "";    // aufgelöste Adresse
  uint16_t shellyRttMs = 0;  // Antwortzeit der letzten Abfrage
  uint32_t shellyFails = 0;  // Fehlschläge in Folge
  uint32_t shellyRetries = 0;  // abgebrochene Antworten, die beim 2. Versuch klappten

  // Bilanz je Stunde für das Protokoll (statt einer Zeile je Aussetzer), gezählt von shelly/ecoflow/net
  struct NetStats {
    uint16_t shellyOk = 0, shellyRetry = 0, shellyMiss = 0;  // Abfragen, 2. Versuch nötig, ganz ausgefallen
    uint16_t gwOk = 0, gwMiss = 0;                           // Router beim Shelly-Ausfall erreichbar / nicht erreichbar
    uint16_t efAsk = 0, orphans = 0;                         // EcoFlow neu angefordert, verwaiste Webverbindungen beendet
  } netStats;

  // WLAN
  bool staConnected = false, apActive = false;
  char ip[16] = "";
  int rssi = 0;
  char apSsid[33] = "";
  char apPass[17] = "";
  uint64_t wifiLostSinceMs = 0;
  bool timeValid = false;

  // Anzeige/Ergebnis
  pv::Model model;
  pv::DayTotals today;
  pv::DayHistory history;
  bool tipActive = false;
  float lux = -1;
  uint8_t pwmPct = 0;
  bool displayOn = true;
  bool ldrFault = false;
  uint32_t errorMask = 0;
  float ldrMv = -1;
  float ldrMvAssist = -1;      // mit internem Pull-Widerstand (Dunkelbereich erweitern)
  float ldrPullR = 0;          // nachgemessener interner Widerstand
  int8_t ldrAssistState = 0;   // 0 unbekannt, 1 wirkt, 2 wirkt nicht
  bool ldrAssistUsed = false, ldrSaturated = false;
  uint8_t ledPct = 0;          // aktuelle Helligkeit der Status-LED
  bool ledLit = false;         // gewählte Anzeige ist gerade "an"
  uint64_t ledTestUntil = 0;   // "LED testen" im Webinterface
  uint8_t ledTestPattern = 4;  // Muster für den Test (LedPattern), Standard: schnell blinken
  uint8_t lcdCells[4][20] = {};  // Display-Spiegel (LCD-Codes)
  uint8_t lcdGlyphs[8][8] = {};
  uint8_t lcdGlyphCount = 0;
  uint8_t lcdRom = 0;
  float rssiAvg = 0;           // gemittelte WLAN-Stärke
  uint32_t ledStates = 0;      // erfüllte Bedingungen (Bit je LedCond)
  int8_t ledCond = -1;         // aktive Bedingung der LED-Matrix (-1 = keine)

  // Datenarchiv
  pv::CurveSample curveToday[pv::kCurveSlots];  // heutige Tageskurve (für das Webinterface)
  uint32_t curveDate = 0;
  int curveLast = -1;                // höchster fertiger Abschnitt
  pv::DayTotals pendingDay;          // abgeschlossener Tag, den die Archiv-Aufgabe noch sichern muss
  volatile uint32_t pendingDaySeq = 0;

  // Betrieb
  bool safeMode = false;
  volatile bool efTlsBusy = false;  // EcoFlow baut gerade TLS auf: Shelly-Abfragen kurz pausieren (Speicher)
  uint32_t efMaxMsg = 0;  // größte empfangene MQTT-Nachricht (Bytes) – zeigt, ob 8 KB Puffer nötig sind
  bool setupMode = false;  // Hotspot bewusst geöffnet (Taster oder Ersteinrichtung)
  uint32_t bootCount = 0;
  int resetReason = 0;
  uint32_t minFreeHeap = UINT32_MAX;
  uint64_t lastRebootRequestMs = 0;

  // Anforderungen zwischen den Aufgaben
  volatile bool reqOpenAp = false;
  volatile bool reqCloseAp = false;  // Einrichtung beendet: Hotspot schließen, wenn das WLAN läuft und ihn niemand benutzt
  volatile bool reqReboot = false;
  const char* rebootWhy = nullptr;  // fester Text, wenn das Gerät selbst den Neustart anfordert
  volatile bool reqFactory = false;
  volatile bool reqEfReconnect = false;
  volatile bool reqShellyReconnect = false;
  volatile bool reqWifiReconnect = false;
  volatile bool reqWifiReset = false;      // Gesundheitswächter: WLAN-Treiber stoppen und neu starten
  volatile bool wifiResetFailed = false;   // ... ging nicht -> Gerät neu starten
  volatile bool reqSaveEnergy = false;
  volatile int8_t webPageCmd = 0;  // Blättern aus dem Webinterface: +1 / -1, 2 = Automatik fortsetzen
  int16_t lcdHold = -1;            // Pause nach manuellem Blättern (PageRotator::holdLeftS)
  uint8_t lcdSlot = 0;             // Platz-Code der Seite in der Folge (pages.h)
  int8_t lcdPos = 0;               // Nummer in der Folge, 0-basiert; -1 = Vorschau
  uint8_t lcdPage = 0;             // tatsächlich gezeigte Seite (PageId, auch Sonderseiten)
  uint8_t lcdBig = 0;              // gezeigter Großwert (BigField), wenn lcdPage = Big
  volatile uint8_t reqDataDelete = 0;  // Daten löschen: Bits kDelCurves | kDelDays | kDelRecent

  uint32_t delFrom = 0, delTo = 0;     // Zeitraum für kDelRange (JJJJMMTT, einschließlich)

  SimState sim;
  // Ausführliches Protokoll (Fernhilfe, src/trace.cpp)
  struct {
    bool active = false;
    volatile int16_t reqMin = -1;  // Anforderung aus dem Webinterface: >0 Minuten, 0 = beenden, -2 = Datei löschen
    uint32_t leftS = 0, bytes = 0, dropped = 0;
    char end[56] = "";  // warum es zuletzt endete
  } trace;
  bool curveSim = false;  // curveToday enthält gerade simulierte Werte

  // Lebenszeichen (für Überwachung)
  volatile uint64_t hbUi = 0, hbNet = 0, hbEf = 0, hbShelly = 0;
  volatile uint64_t hbWeb = 0;  // 0 = Webserver läuft nicht (nicht überwacht)
};

extern AppState g;

// Daten löschen (Bits für reqDataDelete)
constexpr uint8_t kDelCurves = 1;  // Tageskurven im Archiv (Aufgabe log)
constexpr uint8_t kDelDays = 2;    // Tageswerte und Monatssummen im Archiv (Aufgabe log)
constexpr uint8_t kDelRecent = 4;  // heutige Tageswerte und 31-Tage-Liste im NVS (Aufgabe ui)
constexpr uint8_t kDelRange = 8;         // g.delFrom..g.delTo im Archiv (Aufgabe log)
constexpr uint8_t kDelRecentRange = 16;  // derselbe Zeitraum im NVS (Aufgabe ui)

// Simulation ein-/ausschalten (nimmt die Sperre selbst; aus jeder Aufgabe erlaubt)
bool simStart(uint8_t scenario, uint16_t speed, uint16_t autoOffMin, int16_t startMin);
void simStop(const char* why);

class StateLock {
 public:
  StateLock() { xSemaphoreTakeRecursive(g.mtx, portMAX_DELAY); }
  ~StateLock() { release(); }
  // Früher freigeben (z. B. vor dem Senden einer Antwort: nie mit Sperre auf das Netz warten)
  void release() {
    if (held_) xSemaphoreGiveRecursive(g.mtx);
    held_ = false;
  }
  StateLock(const StateLock&) = delete;
  StateLock& operator=(const StateLock&) = delete;

 private:
  bool held_ = true;
};

// Monotone Zeit in ms, 64 Bit (kein Überlauf nach 49 Tagen, Anforderung S12)
uint64_t nowMs();
using pv::ageMs;  // timeutil.h: Alter fremder Zeitstempel ohne Unterlauf
// 64-Bit-Lebenszeichen einer anderen Aufgabe lesen: der RISC-V-Kern liest 64 Bit in zwei Schritten, darum so lange
// lesen, bis zwei Lesungen gleich sind (sonst selten ein halb alter Wert)
inline uint64_t readStamp(const volatile uint64_t& v) {
  uint64_t a, b;
  do {
    a = v;
    b = v;
  } while (a != b);
  return a;
}
// Uhrzeit, falls per NTP gestellt, sonst 0
time_t wallClock();
// Ortsdatum als JJJJMMTT (0 = Uhr unbekannt)
uint32_t localDate();

// Aktualisiert einen Messwert inkl. Zeitstempel (Lock wird intern genommen)
void storeValue(pv::Field f, float v);
