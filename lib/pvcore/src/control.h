// Taster-Auswertung und Verbindungs-Überwachung (reine Logik, testbar).
#pragma once
#include <cstdint>

namespace pv {

// ---------------------------------------------------------------- Taster
enum class ButtonEvent : uint8_t {
  None,
  Short,         // kurz gedrückt und losgelassen
  HoldStarted,   // 5 s erreicht -> Countdown zeigen
  SetupRelease,  // zwischen 5 und 15 s losgelassen -> Einrichtung/IP
  Factory,       // 15 s erreicht -> Werkseinstellungen
};

class Button {
 public:
  ButtonEvent update(bool pressedRaw, uint64_t nowMs);
  bool holding() const { return pressed_ && holdShown_; }
  int heldSeconds(uint64_t nowMs) const { return pressed_ ? static_cast<int>((nowMs - downMs_) / 1000) : 0; }

 private:
  bool raw_ = false, pressed_ = false;
  uint64_t rawChangeMs_ = 0, downMs_ = 0;
  bool holdShown_ = false, factoryFired_ = false;
};

// ------------------------------------------------------- Wachsende Pausen
class Backoff {
 public:
  Backoff(uint32_t baseMs, uint32_t maxMs) : base_(baseMs), max_(maxMs) {}
  // nächste Wartezeit; jitter01 in [0,1) (+/-20 %)
  uint32_t next(float jitter01);
  void reset() { n_ = 0; }
  uint32_t attempts() const { return n_; }

 private:
  uint32_t base_, max_, n_ = 0;
};

// ---------------------------------------- Login-Schutz (Anforderung S4)
// Höchstens 3 abgelehnte Logins, dann Sperre (bis Zugangsdaten geändert
// werden oder die Sperrzeit abläuft). Netzwerkfehler zählen NICHT.
class AuthGuard {
 public:
  explicit AuthGuard(uint32_t lockMs = 6UL * 3600UL * 1000UL) : lockMs_(lockMs) {}
  bool mayTry(uint64_t nowMs) const;
  void rejected(uint64_t nowMs);
  void success() { fails_ = 0; lockedSince_ = 0; }
  void credentialsChanged() { success(); }
  bool locked(uint64_t nowMs) const { return !mayTry(nowMs); }
  uint8_t fails() const { return fails_; }

 private:
  uint32_t lockMs_;
  uint8_t fails_ = 0;
  uint64_t lockedSince_ = 0;
};

// ------------------------------ Stufenweise Wiederbelebung (S5, S6)
enum class RecoveryAction : uint8_t { None, RequestData, ReconnectMqtt, Relogin, Reboot };

struct RecoveryInput {
  uint64_t nowMs = 0;
  bool wifiUp = false;
  bool connected = false;       // MQTT verbunden bzw. letzte HTTPS-Abfrage ok
  uint64_t lastDataMs = 0;      // letzte gültige Daten (0 = noch nie)
  uint64_t lastTransportOkMs = 0;  // letzter erfolgreicher TLS-Aufbau/Login (0 = noch nie)
  bool deviceReportedOffline = false;  // Stream meldet "offline" -> nie Neustart deswegen
  bool authLocked = false;
  bool localNetOk = false;  // Shelly/Router im Heimnetz antwortet -> Stack funktioniert, nur Internet fehlt
};

class RecoveryPolicy {
 public:
  struct Timing {
    uint32_t requestMs = 60000;      // 60 s ohne Daten -> neu anfordern
    uint32_t reconnectMs = 180000;   // 3 min -> MQTT neu verbinden
    uint32_t reloginMs = 600000;     // 10 min -> neu anmelden
    uint32_t rebootMs = 3600000;     // 60 min ohne jeden Transport-Erfolg bei WLAN -> Neustart
    uint32_t minUptimeForRebootMs = 3600000;  // höchstens 1x pro Stunde
  };
  RecoveryPolicy() = default;
  explicit RecoveryPolicy(const Timing& t) : t_(t) {}
  RecoveryAction step(const RecoveryInput& in);
  void dataReceived() { stage_ = 0; lastActionMs_ = 0; }
  int stage() const { return stage_; }

 private:
  Timing t_;
  int stage_ = 0;  // 0 normal, 1 angefordert, 2 neu verbunden, 3 neu angemeldet
  uint64_t lastActionMs_ = 0;
  uint64_t stageStartMs_ = 0;
  uint32_t relogins_ = 0;
};

}  // namespace pv
