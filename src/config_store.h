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
bool loadLdrCal(pv::LdrCal& c);  // Eingemessenes des Lichtsensors
void saveLdrCal(const pv::LdrCal& c);
void clearToday();   // nur die heutigen Tageswerte
// Festes, je Gerät zufälliges Passwort des Einrichtungs-Hotspots (8 Zeichen), wird beim ersten Mal erzeugt. Fest, damit
// der gedruckte QR-Zettel gültig bleibt – auch nach Werkseinstellungen (es ist kein Geheimnis des Nutzers).
void hotspotPassword(char out[9]);
void clearEnergy();  // „Daten löschen“: heutige Tageswerte und 31-Tage-Liste entfernen

// Schreibbremse für automatische Schreibvorgänge (Tageswerte, Verlauf, Zähler):
// schützt den Flash, falls ein Fehler endlos schreiben würde (docs/Datenhaltung.md)
uint32_t nvsWrites();        // seit dem Start
uint32_t nvsWritesDenied();  // von der Schreibbremse verhindert
// Belegung des NVS (Einträge zu 32 Byte); false, wenn nicht lesbar
bool nvsUsage(uint32_t& used, uint32_t& total);

// Zähler für die Diagnose
// Startzähler: beim Start nur lesen (+1), gespeichert erst nach 60 s stabilem Lauf –
// so schreibt eine Neustart-Schleife (z. B. schwaches Netzteil) nie in den Flash
uint32_t nextBootCount();
void saveBootCount(uint32_t n);
void saveLastError(const char* text);
bool loadLastError(char* out, size_t cap);

// „Angemeldet bleiben“ (ab 0.9.15): je Gerät ein Eintrag mit dem SHA-256 des Anmelde-Schlüssels (nie der Schlüssel
// selbst) und dem Ablauf (Unix-Zeit). Geschrieben wird nur bei Anmelden/Abmelden mit diesem Häkchen (Schreibbremse).
struct RememberEntry {
  uint8_t hash[32];
  uint32_t expires;  // 0 = frei
};
constexpr int kRememberMax = 4;
void loadRemember(RememberEntry* out);         // kRememberMax Einträge
bool saveRemember(const RememberEntry* in);    // false = Schreibbremse

}  // namespace store
