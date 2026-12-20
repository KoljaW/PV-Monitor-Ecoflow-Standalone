// Datenarchiv im eigenen Flash-Bereich (Partition "log", LittleFS).
// Fehlt die Partition (alte Partitionstabelle, noch nicht per USB neu geflasht),
// läuft das Gerät normal weiter; nur das Archiv ist dann aus.
// Dateien:
//   /d/JJJJ.bin      Tageswerte eines Jahres (Kopf + DayTotals)
//   /m.bin           Monatssummen (Kopf + PeriodTotals), dauerhaft
//   /c/JJJJMMTT.bin  Tageskurve, 288 x CurveSample (Index = 5-Minuten-Abschnitt)
// Lebensdauer-Rechnung und Regeln: docs/Datenhaltung.md
#pragma once
#include <cstddef>
#include <cstdint>
#include <functional>

#include "datalog.h"
#include "energy.h"

namespace dlog {

bool begin();                // Partition einbinden (formatiert sie beim allerersten Mal)
bool available();
const char* statusText();    // für die Diagnose

// Tageskurve: hängt die Abschnitte bis einschließlich upToSlot an (fehlende werden als "keine Daten" aufgefüllt)
bool appendCurve(uint32_t date, const pv::CurveSample* s, int upToSlot);
int loadCurve(uint32_t date, pv::CurveSample* out);  // Anzahl gelesener Abschnitte (0 = keine Datei)
void listCurves(const std::function<void(uint32_t)>& cb);  // aufsteigend

// Tageswerte (einmal pro Tag) – schließt beim Monatswechsel den Vormonat in /m.bin ab
bool appendDay(const pv::DayTotals& d);
void readDays(uint16_t year, const std::function<void(const pv::DayTotals&)>& cb);
void readMonths(const std::function<void(const pv::PeriodTotals&)>& cb);
void listYears(const std::function<void(uint16_t)>& cb);  // aufsteigend

struct Info {
  size_t totalBytes = 0, usedBytes = 0;
  int curves = 0, years = 0, months = 0;
  uint32_t oldestDay = 0;
  uint32_t writes = 0, writesDenied = 0;
};
Info info();

}  // namespace dlog
