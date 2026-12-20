// WLAN, Einrichtungs-Hotspot mit Captive Portal, mDNS und Uhrzeit (NTP).
#pragma once
#include <Arduino.h>

void startNetTask();          // Netz-Aufgabe, startet auch den Webserver
void netRequestAp();          // Hotspot öffnen (Taster 5 s)
// WLAN-Liste für das Webinterface: JSON [{"ssid","rssi","secure"}]
void netScanJson(String& out);
