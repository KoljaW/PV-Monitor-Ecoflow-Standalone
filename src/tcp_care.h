// Verwaiste Webverbindungen aufräumen und TCP-Zustand für die Fernhilfe (ab 0.9.23).
//
// Schließt das Gerät eine Verbindung, solange der Browser nicht mehr antwortet (Neuladen, PC schläft, Funkloch), behält
// lwIP die noch nicht bestätigten Daten und versucht bis zu 12 Wiederholungen mit wachsenden Pausen – je Verbindung einige
// KB über viele Minuten. Keepalive hilft nicht: Es gilt nur für offene Verbindungen (tcp_slowtmr in lwIP). SO_LINGER ist
// in der vorkompilierten Bibliothek abgeschaltet. Deshalb hier gezielt: geschlossene Verbindungen des Webservers, von
// denen länger nichts kam, werden abgebrochen. Versuch am PC mit dem Original-lwIP (Commit 8afe101, test/lwip): vier
// abgebrochene Ladevorgänge hielten 32 KB über 38 min, mit dieser Funktion 10 s.
#pragma once
#include <stddef.h>
#include <stdint.h>

struct TcpInfo {
  uint8_t web = 0;       // offene Verbindungen des Webservers
  uint8_t orphans = 0;   // geschlossen, aber noch mit unbestätigten Daten
  uint8_t other = 0;     // EcoFlow, Shelly
  uint8_t timeWait = 0;  // abgeschlossen, warten nur noch ab
  uint32_t unacked = 0;  // gesendete/wartende, noch nicht bestätigte Bytes aller Verbindungen
};

TcpInfo tcpInfo();
// Bricht verwaiste Verbindungen auf localPort ab, von denen seit idleMs nichts kam. Liefert die Anzahl.
int tcpDropOrphans(uint16_t localPort, uint32_t idleMs);
