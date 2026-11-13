// EEPROM stand-in backed by a byte array (tests only).
#pragma once
#include <cstring>
struct EEPROMClass {
  unsigned char mem[1080];
  EEPROMClass() { memset(mem, 0xFF, sizeof mem); }   // erased flash reads as 0xFF
  template <class T> T& get(int a, T& t) { memcpy(&t, mem + a, sizeof t); return t; }
  template <class T> const T& put(int a, const T& t) { memcpy(mem + a, &t, sizeof t); return t; }
};
inline EEPROMClass EEPROM;
