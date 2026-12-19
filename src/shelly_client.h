// Shelly 3EM (Gen1) / Pro 3EM, 3EM-63 (Gen2+) lokal im Heimnetz abfragen.
// Nur lesend: /shelly, /status bzw. /rpc/EM.GetStatus?id=0
#pragma once
#include <Arduino.h>

struct ShellyTestResult {
  bool ok = false;
  int gen = 0;
  bool authNeeded = false;
  float totalW = 0;
  char model[24] = "";
  char message[96] = "";
};

void startShellyTask();
// Für das Webinterface (blockiert bis ca. 5 s)
ShellyTestResult shellyTest(const char* host, const char* user, const char* pass);
// Sucht Shellys per mDNS; schreibt JSON-Array [{"name","host","ip"}] in out
void shellyDiscover(String& outJson);
