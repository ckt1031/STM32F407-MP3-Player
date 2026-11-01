#pragma once

#include <algorithm>
#include <cstdint>
#include <string>
#include <vector>

// Only the String operations used by the tested modules are modeled here.
// Binary values retain their length, including embedded NUL bytes.
class String : public std::string {
public:
  using std::string::string;
  String(const std::string &value) : std::string(value) {}
  static bool failReserve;

  bool reserve(size_t size) {
    if (failReserve) {
      return false;
    }
    std::string::reserve(size);
    return true;
  }
  bool concat(const String &value) { append(value); return true; }
  bool concat(const char *value) { append(value); return true; }
  bool startsWith(const char *prefix) const { return rfind(prefix, 0) == 0; }
  int indexOf(char value, unsigned int offset = 0) const {
    size_t index = find(value, offset);
    return index == npos ? -1 : static_cast<int>(index);
  }
  String substring(unsigned int from) const {
    return substring(from, static_cast<unsigned int>(size()));
  }
  String substring(unsigned int from, unsigned int to) const {
    if (from > to) {
      std::swap(from, to);
    }
    if (from >= size()) {
      return "";
    }
    return substr(from, std::min<size_t>(to, size()) - from);
  }
  void trim() {
    size_t first = find_first_not_of(" \t\r\n\v\f");
    if (first == npos) {
      clear();
      return;
    }
    *this = substr(first, find_last_not_of(" \t\r\n\v\f") - first + 1);
  }
};

struct SerialFake {
  // One entry per print call lets tests detect fragmented UART events.
  std::vector<String> writes;
  size_t print(const String &text) {
    writes.push_back(text);
    return text.length();
  }
  void println(const String &text) { print(text + "\r\n"); }
};

extern SerialFake Serial;
extern SerialFake Serial1;

// Host tests control uptime through this fake.
extern unsigned long fakeMillis;
unsigned long millis();

struct LedWrite {
  int pin;
  uint8_t red;
  uint8_t green;
  uint8_t blue;
};
extern std::vector<LedWrite> ledWrites;
void rgbLedWrite(int pin, uint8_t red, uint8_t green, uint8_t blue);
