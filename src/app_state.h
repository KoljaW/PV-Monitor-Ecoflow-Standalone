// Gemeinsamer Zustand aller Aufgaben (Tasks). Zugriff nur mit StateLock.
#pragma once
#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>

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

struct AppState {
  SemaphoreHandle_t mtx = nullptr;

  pv::Settings cfg;
  uint32_t cfgGen = 0;  // steigt bei jeder Änderung -> Aufgaben laden neu
  bool credentialsChanged = false;

  pv::DataStore ds;
  SourceStatus ef, shelly;
  char shellyModel[24] = "";
  int shellyGen = 0;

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
  bool setupMode = false;  // Hotspot bewusst geöffnet (Taster oder Ersteinrichtung)
  uint32_t bootCount = 0;
  int resetReason = 0;
  uint32_t minFreeHeap = UINT32_MAX;
  uint64_t lastRebootRequestMs = 0;

  // Anforderungen zwischen den Aufgaben
  volatile bool reqOpenAp = false;
  volatile bool reqReboot = false;
  volatile bool reqFactory = false;
  volatile bool reqEfReconnect = false;
  volatile bool reqShellyReconnect = false;
  volatile bool reqWifiReconnect = false;
  volatile bool reqSaveEnergy = false;
  volatile int8_t webPageCmd = 0;  // Blättern aus dem Webinterface: +1 / -1

  // Lebenszeichen (für Überwachung)
  volatile uint64_t hbUi = 0, hbNet = 0, hbEf = 0, hbShelly = 0;
};

extern AppState g;

class StateLock {
 public:
  StateLock() { xSemaphoreTakeRecursive(g.mtx, portMAX_DELAY); }
  ~StateLock() { xSemaphoreGiveRecursive(g.mtx); }
  StateLock(const StateLock&) = delete;
  StateLock& operator=(const StateLock&) = delete;
};

// Monotone Zeit in ms, 64 Bit (kein Überlauf nach 49 Tagen, Anforderung S12)
uint64_t nowMs();
// Uhrzeit, falls per NTP gestellt, sonst 0
time_t wallClock();
// Ortsdatum als JJJJMMTT (0 = Uhr unbekannt)
uint32_t localDate();

// Aktualisiert einen Messwert inkl. Zeitstempel (Lock wird intern genommen)
void storeValue(pv::Field f, float v);
