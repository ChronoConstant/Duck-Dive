#pragma once
#include <cstdint>
#include <cstring>
#include <cstddef>
class Print {
 public:
  virtual size_t write(uint8_t) = 0;
  virtual ~Print() {}
  size_t print(const char* s) { size_t n = 0; while (*s) n += write((uint8_t)*s++); return n; }
};
