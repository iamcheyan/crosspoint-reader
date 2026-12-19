#pragma once

#include <cstdint>
#include <cstdlib>
#include <string>

class String : public std::string {
 public:
  using std::string::string;
  size_t write(uint8_t c) {
    push_back(c);
    return 1;
  }
  size_t write(const uint8_t* s, size_t n) {
    append(reinterpret_cast<const char*>(s), n);
    return n;
  }
  String(const std::string& value) : std::string(value) {}
};

inline unsigned long millis() { return 123456UL; }
inline unsigned long esp_random() {
  static unsigned long value = 0x51a7u;
  return ++value;
}

struct EspStub {
  uint32_t getFreeHeap() const { return 200000; }
  uint32_t getMaxAllocHeap() const { return 100000; }
};
inline EspStub ESP;
