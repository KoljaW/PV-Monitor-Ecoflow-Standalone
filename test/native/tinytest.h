// Winziges Test-Gerüst ohne Abhängigkeiten.
#pragma once
#include <cmath>
#include <cstdio>
#include <cstring>
#include <functional>
#include <string>
#include <vector>

namespace tt {
struct Case {
  const char* name;
  std::function<void()> fn;
};
inline std::vector<Case>& cases() {
  static std::vector<Case> c;
  return c;
}
inline int& failures() {
  static int f = 0;
  return f;
}
struct Reg {
  Reg(const char* n, std::function<void()> f) { cases().push_back({n, f}); }
};
inline int runAll() {
  int failedCases = 0;
  for (auto& c : cases()) {
    int before = failures();
    c.fn();
    bool ok = failures() == before;
    if (!ok) failedCases++;
    std::printf("[%s] %s\n", ok ? " OK " : "FAIL", c.name);
  }
  std::printf("\n%zu Tests, %d fehlgeschlagen\n", cases().size(), failedCases);
  return failedCases ? 1 : 0;
}
}  // namespace tt

#define TT_CAT2(a, b) a##b
#define TT_CAT(a, b) TT_CAT2(a, b)
#define TEST(name)                                       \
  static void TT_CAT(test_, name)();                     \
  static tt::Reg TT_CAT(reg_, name)(#name, TT_CAT(test_, name)); \
  static void TT_CAT(test_, name)()

#define CHECK(cond)                                                          \
  do {                                                                       \
    if (!(cond)) {                                                           \
      std::printf("    %s:%d: CHECK(%s) fehlgeschlagen\n", __FILE__, __LINE__, #cond); \
      tt::failures()++;                                                      \
    }                                                                        \
  } while (0)

#define CHECK_NEAR(a, b, eps)                                                               \
  do {                                                                                      \
    double _a = (a), _b = (b);                                                              \
    if (std::fabs(_a - _b) > (eps)) {                                                       \
      std::printf("    %s:%d: %s = %g, erwartet %g\n", __FILE__, __LINE__, #a, _a, _b);     \
      tt::failures()++;                                                                     \
    }                                                                                       \
  } while (0)

#define CHECK_STR(a, b)                                                                     \
  do {                                                                                      \
    std::string _a = (a), _b = (b);                                                         \
    if (_a != _b) {                                                                         \
      std::printf("    %s:%d: \"%s\" != \"%s\"\n", __FILE__, __LINE__, _a.c_str(), _b.c_str()); \
      tt::failures()++;                                                                     \
    }                                                                                       \
  } while (0)
