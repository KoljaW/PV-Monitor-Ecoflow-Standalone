// Sendepuffer des Webservers (ab 0.9.23): Der IDF-Webserver schreibt jede Antwort in etwa 15 winzigen Stücken. Einzeln
// gesendet geht das erste sofort als eigenes Paket hinaus, der Rest wartet auf die Bestätigung des Browsers (Nagle,
// 40–200 ms je Antwort). Hier werden sie zu vollen Paketen gesammelt; große Blöcke gehen ohne Umkopieren durch.
#pragma once
#include <cstddef>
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

}  // namespace pv
