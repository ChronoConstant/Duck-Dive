// Minimal Arduino shims so the firmware renderer compiles on a PC (tools/host_render).
#pragma once
#include <cstdint>
#include <cmath>
#include <cstring>
#include <cstdio>
#include <cstdlib>
#include <cctype>
#include <ctime>
#include <string>
#include <algorithm>
#include "Print.h"
using std::min; using std::max; using std::isnan;
#define PROGMEM
#define pgm_read_byte(a) (*(const uint8_t*)(a))
#define pgm_read_word(a) (*(const uint16_t*)(a))
#define pgm_read_dword(a) (*(const uint32_t*)(a))
#define pgm_read_pointer(a) (*(void* const*)(a))
#define PI 3.14159265358979f
#define TWO_PI 6.28318530717959f
#define DEG_TO_RAD 0.0174532925199f
#define constrain(x, lo, hi) ((x) < (lo) ? (lo) : (x) > (hi) ? (hi) : (x))
typedef bool boolean;
#if !defined(__GLIBC__) || __GLIBC__ < 2 || (__GLIBC__ == 2 && __GLIBC_MINOR__ < 38)
inline size_t strlcpy(char* d, const char* s, size_t n) { size_t l = strlen(s); if (n) { size_t c = l < n - 1 ? l : n - 1; memcpy(d, s, c); d[c] = 0; } return l; }
#endif
class __FlashStringHelper;
#define radians(d) ((d) * DEG_TO_RAD)
#define degrees(r) ((r) / DEG_TO_RAD)
class String {
 public:
  std::string s;
  String() {}
  String(const char* c) : s(c ? c : "") {}
  String(const std::string& x) : s(x) {}
  const char* c_str() const { return s.c_str(); }
  size_t length() const { return s.size(); }
  String operator+(const String& o) const { return String(s + o.s); }
  String substring(int a) const { return String(s.substr(a)); }
};
inline String operator+(const char* a, const String& b) { return String(std::string(a) + b.s); }
