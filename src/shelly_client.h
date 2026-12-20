// Shelly-Energiemesser lokal im Heimnetz abfragen – NUR LESEND (nur HTTP GET, nie Einstellungen ändern).
//  Gen1 (3EM, EM):            GET /status                     (Basic-Anmeldung, Benutzer frei wählbar)
//  Gen2+ dreiphasig (Pro 3EM, 3EM-63):  GET /rpc/EM.GetStatus?id=0, alle 60 s /rpc/EMData.GetStatus?id=0
//  Gen2+ Einzelkanäle (Pro EM, EM Gen3, Pro 3EM einphasig): GET /rpc/Shelly.GetStatus (em1:N, em1data:N)
//  Gen2+ Anmeldung: Digest SHA-256, Benutzer immer „admin“.
// Erkennung über GET /shelly (braucht nie eine Anmeldung). Hintergrund und Quellen: docs/Shelly.md
#pragma once
#include <Arduino.h>

struct ShellyTestResult {
  bool ok = false;
  int gen = 0;
  bool authNeeded = false;
  float totalW = 0;
  char model[24] = "";
  char mode[8] = "";
  int phases = 0;
  float phaseW[3] = {};
  uint16_t rttMs = 0;
  char message[160] = "";
};

void startShellyTask();
// Für das Webinterface (läuft in der Hilfsaufgabe webjob, höchstens ca. 8 s)
ShellyTestResult shellyTest(const char* host, const char* user, const char* pass);
// Sucht Shellys per mDNS und fragt jeden kurz nach Modell/Generation; JSON-Array [{"name","ip","model","gen","auth"}]
void shellyDiscover(String& outJson);
