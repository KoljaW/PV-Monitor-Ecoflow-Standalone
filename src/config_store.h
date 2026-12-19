// Speichern im Flash (NVS). NVS schreibt jeden Schlüssel atomar: ein
// Stromausfall beim Speichern hinterlässt den alten oder den neuen Wert,
// nie einen kaputten (Anforderung S9). Geschrieben wird nur bei Änderung (S8).
#pragma once
#include <cstddef>
#include <cstdint>

#include "energy.h"
#include "settings.h"

namespace store {

void begin();
bool loadSettings(pv::Settings& s);      // false = keine/ungültige Einstellungen -> Werkseinstellungen
bool saveSettings(const pv::Settings& s);  // schreibt nur geänderte Schlüssel
void factoryReset();                      // löscht alles inkl. Schlüssel und Verläufe

// MQTT-Client-ID (S7): einmal erzeugt, danach immer wieder verwendet
bool loadClientId(char* out, size_t cap);
void saveClientId(const char* id);

// Tageswerte (alle 15 min) und Verlauf (bei Tageswechsel)
bool loadToday(pv::DayTotals& t);
void saveToday(const pv::DayTotals& t);
bool loadHistory(pv::DayHistory& h);
void saveHistory(const pv::DayHistory& h);

// Zähler für die Diagnose
uint32_t incrementBootCount();
void saveLastError(const char* text);
bool loadLastError(char* out, size_t cap);

}  // namespace store
