// Arduino/Teensy stand-ins for the interactive simulator (sim/radar_sim.cpp).
// Same shape as test/stub/Arduino.h, but analogRead() pulls samples from the
// simulated radar signal instead of returning a constant.
#pragma once
#include <cstdio>
#include <cstring>
#include <cstdint>
#include <cmath>
#include <cstdlib>
#include <string>
#include <algorithm>
using std::min; using std::max;
#define A0 14
#define A1 15
#define INPUT_DISABLE 5
#define INPUT_PULLUP 2
#define LOW 0
#define HIGH 1
inline uint32_t g_millis = 0;
inline int g_pin[64];
inline void pinMode(int p, int m){ if (m==INPUT_PULLUP) g_pin[p]=HIGH; }
inline int digitalRead(int p){ return g_pin[p]; }
int sim_analogRead(int pin);                       // defined in radar_sim.cpp
inline int analogRead(int p){ return sim_analogRead(p); }
inline void analogReadResolution(int){} inline void analogReadAveraging(int){}
inline void noInterrupts(){} inline void interrupts(){}
inline uint32_t millis(){ return g_millis; }
struct SerialT{ std::string in; std::string out;
  void begin(int){}
  void println(const char*s){ out+=s; out+="\n"; }
  int available(){ return (int)in.size(); }
  int read(){ int c=(unsigned char)in[0]; in.erase(0,1); return c; }
  template<class...A> int printf(const char*f,A...a){ char b[512]; int n=snprintf(b,sizeof b,f,a...); out+=b; return n;} };
inline SerialT Serial;
struct IntervalTimer{ void priority(int){} bool begin(void(*)(),float){return true;} };
struct TwoWire{ void begin(){} void setClock(long){} };
inline TwoWire Wire;
