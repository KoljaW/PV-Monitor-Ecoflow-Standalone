// TLS-Prüfung mit dem Mozilla-Zertifikatsbündel, das im ESP-IDF des
// Arduino-Cores 3.x eingebaut ist (CONFIG_MBEDTLS_CERTIFICATE_BUNDLE).
// Die Prüfung wird NIE abgeschaltet (Anforderung S11): kein setInsecure().
#pragma once
#include <NetworkClientSecure.h>

extern const uint8_t x509_crt_bundle_start[] asm("_binary_x509_crt_bundle_start");
extern const uint8_t x509_crt_bundle_end[] asm("_binary_x509_crt_bundle_end");

namespace tls {
inline void attachBundle(NetworkClientSecure& c) {
  c.setCACertBundle(x509_crt_bundle_start, x509_crt_bundle_end - x509_crt_bundle_start);
}
}  // namespace tls
