// Kleine Zeit-Hilfen ohne Hardware (am PC testbar).
#pragma once
#include <cstdint>

namespace pv {

// Alter eines Zeitstempels einer ANDEREN Aufgabe. Wichtig (Fehler bis 0.9.15): „now“ wird oft am Anfang eines
// Durchlaufs genommen; trägt die andere Aufgabe danach einen neueren Zeitstempel ein, wäre „now - t“ ohne Vorzeichen
// riesig (falsche „Aufgabe hängt“-Neustarts, falsche Meldungen). Darum nie direkt subtrahieren.
inline uint64_t ageMs(uint64_t now, uint64_t t) { return now > t ? now - t : 0; }

}  // namespace pv
