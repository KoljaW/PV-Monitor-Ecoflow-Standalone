// Ausführliches Protokoll für die Fernhilfe (ab 0.9.9).
//
// Auf Knopfdruck im Webinterface (Diagnose → Fernhilfe) für 5, 15 oder 30 Minuten: Jede Protokollzeile,
// auch die sonst nur seriell ausgegebenen Zwischenschritte (Debug), geht – geschwärzt wie immer – in die
// Datei /trace.txt im Datenbereich. Dazu alle 20 s eine Zustandsaufnahme (Speicher, Stapel, Verbindungen,
// Werte). Geschrieben wird gebündelt ab 3 KB oder spätestens nach 30 s (Flash schonen). Stürzt das Gerät ab, läuft das Protokoll
// nach dem Neustart für die Restzeit weiter (RTC-Speicher). Download: GET /api/trace.
#pragma once
#include <stdint.h>

void traceBoot(bool crashed);  // setup(): nach einem Absturz ggf. fortsetzen
void traceTick();              // Aufgabe "log", einmal pro Sekunde
