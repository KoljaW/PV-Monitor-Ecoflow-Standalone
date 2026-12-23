// Systemfunktionen, die von mehreren Modulen gebraucht werden (main.cpp).
#pragma once
#include "settings.h"

// Neue Einstellungen übernehmen: speichern, Aufgaben benachrichtigen, Protokoll-Schwärzung aktualisieren
void commitSettings(const pv::Settings& s, bool credentialsChanged, bool wifiChanged);
const char* resetReasonText(int reason);
// Markiert die laufende Firmware als gut (nach stabilem Lauf) -> kein Rückfall mehr
bool firmwareValidated();
bool firmwareRejected();  // letztes Update vom Bootloader verworfen
const char* runningPartitionLabel();
// Abgesicherter Modus (E10) beenden: Fehlstartzähler löschen und normal neu starten
void safeModeExit();
// Minuten bis zum selbsttätigen normalen Neustart aus dem abgesicherten Modus
uint32_t safeModeRetryMinutes();
