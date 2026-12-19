// Systemfunktionen, die von mehreren Modulen gebraucht werden (main.cpp).
#pragma once
#include "settings.h"

// Neue Einstellungen übernehmen: speichern, Aufgaben benachrichtigen, Protokoll-Schwärzung aktualisieren
void commitSettings(const pv::Settings& s, bool credentialsChanged, bool wifiChanged);
const char* resetReasonText(int reason);
// Markiert die laufende Firmware als gut (nach stabilem Lauf) -> kein Rückfall mehr
bool firmwareValidated();
const char* runningPartitionLabel();
