// Sendepuffer des Webservers (ab 0.9.23): Der IDF-Webserver schreibt jede Antwort in etwa 15 winzigen Stücken. Einzeln
// gesendet geht das erste sofort als eigenes Paket hinaus, der Rest wartet auf die Bestätigung des Browsers (Nagle,
// 40–200 ms je Antwort). Hier werden sie zu vollen Paketen gesammelt; große Blöcke gehen ohne Umkopieren durch.
#pragma once
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace pv {

template <size_t Cap>
class SendBuffer {
 public:
  using SendFn = bool (*)(void* ctx, const char* p, size_t n);  // sendet alles oder liefert false
  void begin(SendFn fn, void* ctx) {
    fn_ = fn;
    ctx_ = ctx;
    n_ = 0;
    ok_ = true;
  }
  bool write(const char* p, size_t n) {
    while (n && ok_) {
      if (!n_ && n >= Cap) {  // volle Pakete direkt aus der Quelle (z. B. Seite aus dem Flash)
        send(p, Cap);
        p += Cap;
        n -= Cap;
        continue;
      }
      size_t k = Cap - n_ < n ? Cap - n_ : n;
      std::memcpy(buf_ + n_, p, k);
      n_ += k;
      p += k;
      n -= k;
      if (n_ == Cap) flush();
    }
    return ok_;
  }
  bool flush() {
    if (n_ && ok_) send(buf_, n_);
    n_ = 0;
    return ok_;
  }
  void discard() { n_ = 0; }
  bool ok() const { return ok_; }

 private:
  void send(const char* p, size_t n) { ok_ = fn_ && fn_(ctx_, p, n); }
  char buf_[Cap];
  size_t n_ = 0;
  SendFn fn_ = nullptr;
  void* ctx_ = nullptr;
  bool ok_ = true;
};

// Vor dem Senden kurz auf freien Speicher warten: Bei einem TLS-Aufbau von EcoFlow ist er nur Sekunden knapp, danach geht
// es normal weiter. Ist er dauerhaft knapp, bringt Warten nichts – bis 0.9.29 kostete es trotzdem 2,5 s je Antwort (beim
// Laden der Seite vier Antworten = 10 s). Nach einem vergeblichen Warten deshalb nur noch kurz, bis er sich erholt hat.
class MemoryGate {
 public:
  static constexpr size_t kLow = 20000;
  static constexpr uint32_t kLongMs = 2500, kShortMs = 100;
  void begin() { waited_ = 0; }  // neue Antwort
  // true: stepMs warten und noch einmal fragen
  bool wait(size_t freeBytes, uint32_t stepMs) {
    if (freeBytes >= kLow) {
      futile_ = false;
      return false;
    }
    if (waited_ >= (futile_ ? kShortMs : kLongMs)) {
      futile_ = true;
      return false;
    }
    waited_ += stepMs;
    return true;
  }
  uint32_t waitedMs() const { return waited_; }

 private:
  uint32_t waited_ = 0;
  bool futile_ = false;
};

}  // namespace pv
