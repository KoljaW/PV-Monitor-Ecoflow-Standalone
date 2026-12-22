// WLAN, Einrichtungs-Hotspot mit Captive Portal, mDNS und Uhrzeit (NTP).
#pragma once
#include <Arduino.h>

void startNetTask();          // Netz-Aufgabe, startet auch den Webserver
void netRequestAp();          // Hotspot öffnen (Taster 5 s)
// Router anpingen: Antwortzeit in ms oder -1. Nur zur Fehlersuche (liegt ein Aussetzer am Shelly oder am WLAN?)
int netPingRouter(uint32_t timeoutMs);
// WLAN-Liste für das Webinterface: JSON [{"ssid","rssi","secure"}]
void netScanJson(String& out);
