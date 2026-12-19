#pragma once
#include <ArduinoJson.h>

#include "settings.h"

namespace pv {

// Ausgabe ohne Geheimnisse (für Webinterface und Sicherung)
void settingsToJson(const Settings& s, JsonObject out);

// Übernimmt nur vorhandene Schlüssel. Geheimnisse nur, wenn allowSecrets
// (Einstellungsformular) und nicht leer (leer = unverändert lassen).
// Beim Wiederherstellen einer Sicherung allowSecrets = false.
// Rückgabe: true, wenn sich Zugangsdaten geändert haben (Login-Sperre aufheben).
bool settingsFromJson(JsonObjectConst in, Settings& s, bool allowSecrets);

}  // namespace pv
