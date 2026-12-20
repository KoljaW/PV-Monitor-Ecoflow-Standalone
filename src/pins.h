// Pinbelegung ESP32-C3 Super Mini (siehe docs/Schaltplan.md)
// Gemieden: GPIO2/8/9 (Strapping, GPIO8 = blaue LED), GPIO18/19 (USB), GPIO20/21 (UART0)
#pragma once
#include <cstdint>

namespace pins {
constexpr uint8_t kI2cSda = 6;      // -> Pegelwandler LV1 -> PCF8574 SDA
constexpr uint8_t kI2cScl = 7;      // -> Pegelwandler LV2 -> PCF8574 SCL
constexpr uint8_t kBacklightPwm = 4;  // -> 1 kOhm -> Basis NPN (Treiber für PNP-High-Side)
constexpr uint8_t kLdrAdc = 3;      // ADC1_CH3 <- KY-018 Signal
constexpr uint8_t kButton = 10;     // Taster gegen GND, interner Pull-up
constexpr uint8_t kBootButton = 9;  // BOOT-Taste auf dem Board als Ersatz-Taster (nur nach dem Start)
constexpr uint8_t kStatusLed = 0;   // weiße Status-LED im (beleuchteten) Taster, über NPN-Transistor (HIGH = an), PWM
}  // namespace pins
