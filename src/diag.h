// Absturz-Spuren und Speicherdiagnose (ab 0.9.8).
//
// Jede Aufgabe trägt mit diag::mark() ein, was sie gerade tut. Die Einträge liegen im RTC-Speicher,
// der einen Absturz-Neustart übersteht (nicht im Flash: kein Verschleiß, beliebig oft). Nach einem
// Absturz (Panic/Watchdog) baut diag::bootCheck() daraus einen Text: welche Aufgabe was tat, wie viel
// Arbeitsspeicher zuletzt frei war. Der Text geht ins Protokoll, in die letzte Störung und ins
// Webinterface (Erklärung zum abgesicherten Modus E10).
#pragma once
#include <stddef.h>
#include <stdint.h>

namespace diag {

enum Slot : uint8_t { kUi, kNet, kEf, kShelly, kWeb, kLog, kSlots };

// Was die Aufgabe gerade tut (fester Text oder kurzer Name, wird gekürzt). Billig, ohne Sperre.
void mark(Slot s, const char* what);
// Was die Aufgabe zuletzt eingetragen hat, z. B. "MDNS starten (seit 130 s)" – für Hänger-Meldungen
void describe(Slot s, char* out, size_t cap);
// Speicher-Stichprobe, einmal pro Sekunde aus der Anzeige-Aufgabe
void sample(uint64_t uptimeMs);
// Beim Start (setup), nach dem Lesen des Neustartgrunds: Absturzbericht bilden, Spuren leeren
void bootCheck(bool crashed);
// Bericht über den letzten Absturz ("" wenn keiner); bleibt bis zum nächsten Stromausfall erhalten
const char* lastCrash();

// Freier Stapel je Aufgabe in Bytes (-1 = Aufgabe unbekannt), für Diagnose und Stundenprotokoll
struct StackInfo {
  const char* name;
  int freeBytes;
  int sizeBytes;
};
int stacks(StackInfo* out, int max);

// TLS-Reserve: ein Block von 17 KB, der gehalten wird, solange EcoFlow keine TLS-Verbindung offen hat,
// und direkt vor dem Aufbau freigegeben wird. So kann Zerstückelung durch Web/Shelly den Block, den
// TLS für seinen Empfangspuffer am Stück braucht, nicht wegnehmen. take() nimmt ihn nur bei genug Speicher.
void reserveTake();
void reserveRelease();
bool reserveHeld();

// Genug zusammenhängender Arbeitsspeicher für einen TLS-Aufbau? Schreibt frei/Block in die Zeiger.
bool tlsHeapOk(uint32_t* freeB = nullptr, uint32_t* block = nullptr);

// Lesbare Ursache eines gescheiterten HTTPS-Aufrufs (HTTPClient-Code, mbedTLS-Fehler aus
// NetworkClientSecure::lastError). Kurz für die Statuszeile, ohne Zugangsdaten.
void httpsFailText(int http, int tlsErr, char* out, size_t cap);

}  // namespace diag
