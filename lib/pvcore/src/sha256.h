// Kompakte SHA-256- und HMAC-SHA256-Implementierung (FIPS 180-4, RFC 2104).
// Eigenständig, damit Digest-Auth (Shelly) und Open-API-Signatur am PC
// getestet werden können. Für Geheimnisse wird nichts gespeichert.
#pragma once
#include <cstddef>
#include <cstdint>

namespace pv {

class Sha256 {
 public:
  Sha256() { reset(); }
  void reset();
  void update(const void* data, size_t len);
  void finish(uint8_t out[32]);

 private:
  void block(const uint8_t* p);
  uint32_t h_[8];
  uint8_t buf_[64];
  uint64_t bits_ = 0;
  size_t used_ = 0;
};

void sha256(const void* data, size_t len, uint8_t out[32]);
void hmacSha256(const uint8_t* key, size_t keyLen, const void* msg, size_t msgLen, uint8_t out[32]);
// Hex in Kleinbuchstaben, out muss 2*len+1 groß sein
void toHex(const uint8_t* d, size_t len, char* out);

}  // namespace pv
