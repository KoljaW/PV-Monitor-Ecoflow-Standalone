// Minimaler Protobuf-Leser (Wire-Format), ohne Code-Generator.
// Liest nur, wirft nie Ausnahmen, prüft jede Länge gegen das Pufferende.
// Unbekannte Felder werden übersprungen, fehlerhafte Daten beenden das Lesen
// mit ok() == false (Anforderung S13: verwerfen statt abstürzen).
#pragma once
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace pv {

enum class WireType : uint8_t { Varint = 0, Fixed64 = 1, LengthDelimited = 2, Fixed32 = 5, Invalid = 255 };

struct PbField {
  uint32_t number = 0;
  WireType type = WireType::Invalid;
  uint64_t varint = 0;          // Varint, Fixed32, Fixed64 (roh)
  const uint8_t* data = nullptr;  // LengthDelimited
  size_t len = 0;

  float asFloat() const {  // Fixed32 als IEEE754-float
    uint32_t raw = static_cast<uint32_t>(varint);
    float f;
    std::memcpy(&f, &raw, sizeof f);
    return f;
  }
  int32_t asInt32() const { return static_cast<int32_t>(static_cast<uint32_t>(varint)); }
  uint32_t asUint32() const { return static_cast<uint32_t>(varint); }
};

class PbReader {
 public:
  PbReader(const uint8_t* data, size_t len) : p_(data), end_(data + len) {}

  // Liefert true und füllt f, solange ein gültiges Feld gelesen wurde.
  bool next(PbField& f) {
    if (!ok_ || p_ >= end_) return false;
    uint64_t key;
    if (!readVarint(key)) return fail();
    f = PbField();
    f.number = static_cast<uint32_t>(key >> 3);
    if (f.number == 0) return fail();
    uint8_t wt = key & 0x07;
    switch (wt) {
      case 0:
        f.type = WireType::Varint;
        if (!readVarint(f.varint)) return fail();
        return true;
      case 1:
        f.type = WireType::Fixed64;
        if (end_ - p_ < 8) return fail();
        f.varint = 0;
        for (int i = 7; i >= 0; --i) f.varint = (f.varint << 8) | p_[i];
        p_ += 8;
        return true;
      case 2: {
        f.type = WireType::LengthDelimited;
        uint64_t l;
        if (!readVarint(l)) return fail();
        if (l > static_cast<uint64_t>(end_ - p_)) return fail();
        f.data = p_;
        f.len = static_cast<size_t>(l);
        p_ += l;
        return true;
      }
      case 5:
        f.type = WireType::Fixed32;
        if (end_ - p_ < 4) return fail();
        f.varint = static_cast<uint32_t>(p_[0]) | (static_cast<uint32_t>(p_[1]) << 8) |
                   (static_cast<uint32_t>(p_[2]) << 16) | (static_cast<uint32_t>(p_[3]) << 24);
        p_ += 4;
        return true;
      default:  // Gruppen (3/4) und Unbekanntes: nicht unterstützt
        return fail();
    }
  }

  bool ok() const { return ok_; }

 private:
  bool readVarint(uint64_t& out) {
    out = 0;
    for (int shift = 0; shift < 64; shift += 7) {
      if (p_ >= end_) return false;
      uint8_t b = *p_++;
      out |= static_cast<uint64_t>(b & 0x7F) << shift;
      if (!(b & 0x80)) return true;
    }
    return false;
  }
  bool fail() {
    ok_ = false;
    return false;
  }

  const uint8_t* p_;
  const uint8_t* end_;
  bool ok_ = true;
};

// Kleiner Schreiber, nur für die Datenanforderung (get) nötig.
class PbWriter {
 public:
  PbWriter(uint8_t* buf, size_t cap) : buf_(buf), cap_(cap) {}
  void varintField(uint32_t number, uint64_t v) {
    key(number, 0);
    varint(v);
  }
  void stringField(uint32_t number, const char* s) { bytesField(number, reinterpret_cast<const uint8_t*>(s), std::strlen(s)); }
  void bytesField(uint32_t number, const uint8_t* d, size_t l) {
    key(number, 2);
    varint(l);
    for (size_t i = 0; i < l; ++i) put(d[i]);
  }
  size_t size() const { return len_; }
  bool ok() const { return ok_; }

 private:
  void key(uint32_t number, uint8_t wt) { varint((static_cast<uint64_t>(number) << 3) | wt); }
  void varint(uint64_t v) {
    do {
      uint8_t b = v & 0x7F;
      v >>= 7;
      if (v) b |= 0x80;
      put(b);
    } while (v);
  }
  void put(uint8_t b) {
    if (len_ < cap_) buf_[len_++] = b;
    else ok_ = false;
  }
  uint8_t* buf_;
  size_t cap_;
  size_t len_ = 0;
  bool ok_ = true;
};

}  // namespace pv
