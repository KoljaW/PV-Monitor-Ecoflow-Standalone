// Protokoll im RAM (Ringpuffer). Enthält nie Geheimnisse: Werte, die als
// Geheimnis registriert sind, werden zusätzlich vor dem Speichern ersetzt.
#pragma once
#include <Arduino.h>

enum class LogLevel : uint8_t { Debug = 0, Info, Warn, Error };

void logInit();
void logf(LogLevel lvl, const char* tag, const char* fmt, ...) __attribute__((format(printf, 3, 4)));
// Geheimnisse (Passwörter, Schlüssel, E-Mail, Token) zum Schwärzen bekannt machen
void logSetSecrets(const char* const* secrets, size_t n);
void logAddSecret(const char* s);  // z. B. Token/MQTT-Passwort zur Laufzeit
// Schreibt das Protokoll (älteste zuerst) über einen Ausgabe-Callback
void logDump(void (*out)(const char* line, void* ctx), void* ctx);
uint32_t logCount();

// Ausführliches Protokoll (Fernhilfe, ab 0.9.9): solange an, geht JEDE Zeile (auch Debug, bereits
// geschwärzt) zusätzlich in einen von zwei Puffern. Die Aufgabe "log" holt den vollen Puffer mit
// logTraceSwap() und schreibt ihn in den Datenbereich (src/trace.cpp). Passt nichts mehr hinein,
// wird die Zeile gezählt (logTraceDropped) statt zu warten.
bool logTraceOn(size_t bufSize);  // false = kein Speicher
void logTraceOff();
size_t logTraceSwap(const char** data);  // Daten bis zum nächsten Aufruf gültig (nur ein Abnehmer)
size_t logTracePending();
uint32_t logTraceDropped();

#define LOGD(tag, ...) logf(LogLevel::Debug, tag, __VA_ARGS__)
#define LOGI(tag, ...) logf(LogLevel::Info, tag, __VA_ARGS__)
#define LOGW(tag, ...) logf(LogLevel::Warn, tag, __VA_ARGS__)
#define LOGE(tag, ...) logf(LogLevel::Error, tag, __VA_ARGS__)
