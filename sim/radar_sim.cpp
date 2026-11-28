// Interactive simulator: runs the real radar_gun.ino on a PC, fed by a simulated
// radar signal, with the OLED drawn in the terminal and the buttons on the keyboard.
//
// Build (from the repo root, MinGW g++):
//   g++ -O2 -std=gnu++17 -D_USE_MATH_DEFINES -Isim/stub -Itest/stub -I. sim/radar_sim.cpp -o radar_sim.exe
// Run:   radar_sim.exe          (interactive)
//        radar_sim.exe --demo   (scripted pitches, prints the screens, exits)
#include "Arduino.h"
#include "../radar_gun/radar_gun.ino"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <conio.h>
#include <random>
#include <vector>
#include <deque>

// ---------------- Simulated radar signal ----------------
namespace sim {
constexpr double kDrag = (1.0 / 83.0 - 1.0 / 90.0) / 0.42;   // per (mph * s), as in test_dsp.cpp
constexpr double kFs = radar::kFs;

struct Event {            // one pitch or one car drive-by
  bool car = false;
  double mph = 90;        // release speed (pitch) or steady speed (car)
  uint64_t start = 0;     // sample index
  double dur = 0;         // seconds
  double phase = 0;
};

uint64_t sampleIdx = 0;
double amp = 20, noise = 8, fanAmp = 40, fanPh = 0;
bool fan = false;
std::vector<Event> events;
std::mt19937 rng(12345);
std::normal_distribution<double> gauss(0.0, 1.0);

double flightTime(double mph) {        // ~55 ft from release to the mitt
  double t = 0, v = mph, x = 0;
  const double dt = 1e-4;
  while (x < 16.8) { x += v * 0.44704 * dt; t += dt; v = mph / (1 + kDrag * mph * t); }
  return t;
}
void throwPitch(double mph) { events.push_back({false, mph, sampleIdx + 2500, flightTime(mph), 0}); }
void driveBy(double mph)    { events.push_back({true, mph, sampleIdx + 2500, 3.2, 0}); }

int next() {
  double x = 0;
  for (auto& e : events) {
    if (sampleIdx < e.start) continue;
    const double t = (sampleIdx - e.start) / kFs;
    if (t >= e.dur) continue;
    double mph, a = amp;
    if (!e.car) {
      mph = e.mph / (1 + kDrag * e.mph * t);
    } else {   // passes 1.5 m from the gun at t0: radial speed V*dt/sqrt(dt^2+tau^2)
      const double tau = 1.5 / (e.mph * 0.44704), dt = fabs(t - 1.6);
      mph = e.mph * dt / sqrt(dt * dt + tau * tau);
      a = amp * 1.5;
    }
    e.phase += 2 * M_PI * mph * radar::kHzPerMph / kFs;
    x += a * sin(e.phase);
  }
  if (fan) { fanPh += 2 * M_PI * 3000.0 / kFs; x += fanAmp * sin(fanPh); }
  double v = std::round(2048.0 + x + noise * gauss(rng));
  return (int)std::clamp(v, 0.0, 4095.0);
}
bool busy() {
  for (auto& e : events) if (sampleIdx < e.start + (uint64_t)(e.dur * kFs)) return true;
  return false;
}
}  // namespace sim

int sim_analogRead(int pin) { return pin == A0 ? sim::next() : 2048; }

// ---------------- Buttons ----------------
static uint32_t prevUntil = 0, nextUntil = 0;
static void hold(bool p, bool n, uint32_t ms) {
  if (p) { g_pin[kBtnPrev] = LOW; prevUntil = millis() + ms; }
  if (n) { g_pin[kBtnNext] = LOW; nextUntil = millis() + ms; }
}

// Advance simulated time by 10 ms: 250 samples through the real ISR, then loop().
static void tick() {
  for (int i = 0; i < 250; ++i) {
    sampleIsr();
    ++sim::sampleIdx;
    g_millis = (uint32_t)(sim::sampleIdx / 25);
  }
  if (g_pin[kBtnPrev] == LOW && millis() >= prevUntil) g_pin[kBtnPrev] = HIGH;
  if (g_pin[kBtnNext] == LOW && millis() >= nextUntil) g_pin[kBtnNext] = HIGH;
  loop();
  loop();
}
static void run(uint32_t ms) { for (uint32_t t = 0; t < ms; t += 10) tick(); }

// ---------------- Drawing ----------------
static std::deque<std::string> logLines;
static void pullSerial() {
  size_t nl;
  while ((nl = Serial.out.find('\n')) != std::string::npos) {
    std::string l = Serial.out.substr(0, nl);
    if (!l.empty() && l.back() == '\r') l.pop_back();
    logLines.push_back(l);
    if (logLines.size() > 10) logLines.pop_front();
    Serial.out.erase(0, nl + 1);
  }
}
static std::string oledText(bool color) {
  const char* on = color ? "\x1b[96m" : "";
  const char* off = color ? "\x1b[0m" : "";
  std::string s = "  +---------------------------+\n";
  for (int r = 0; r < Adafruit_SSD1306::kRows; ++r) {
    s += "  |   "; s += on;
    for (int c = 0; c < Adafruit_SSD1306::kCols; ++c) s += oled.cell[r][c];
    s += off; s += "   |\n";
  }
  s += "  +---------------------------+\n";
  return s;
}

static double setMph = 85, carMph = 35;
static void draw() {
  pullSerial();
  std::string s = "\x1b[H";
  s += "  RadarGun simulator - real radar_gun.ino, simulated CDM324\x1b[K\n\x1b[K\n";
  s += oledText(true);
  char b[256];
  snprintf(b, sizeof b, "\x1b[K\n  Pitch speed %.0f mph   Car %.0f mph   Signal %.0f   Fan %s   t=%.1fs\x1b[K\n\x1b[K\n",
           setMph, carMph, sim::amp, sim::fan ? "ON " : "off", millis() / 1000.0);
  s += b;
  s += "  p throw pitch   r random pitch   +/- speed 1   [ ] speed 5\x1b[K\n";
  s += "  a/d tap PREV/NEXT   A/D hold   b hold both 2 s (calibrate / save)\x1b[K\n";
  s += "  m hold PREV 4 s (AUTO/TRIGGER mode)   t hold trigger + throw pitch\x1b[K\n";
  s += "  c car drive-by   </> car speed   n fan   g/G signal   : serial cmd   q quit\x1b[K\n\x1b[K\n";
  s += "  Serial:\x1b[K\n";
  for (size_t i = 0; i < 10; ++i) s += "  " + (i < logLines.size() ? logLines[i] : std::string()) + "\x1b[K\n";
  s += "\x1b[J";
  fwrite(s.data(), 1, s.size(), stdout);
  fflush(stdout);
}

// ---------------- Demo mode (non-interactive check) ----------------
static int demo() {
  auto show = [](const char* what) { pullSerial(); printf("%s\n%s", what, oledText(false).c_str()); };
  run(1500);
  show("After warm-up:");
  const double speeds[] = {90, 72, 101};
  for (double v : speeds) {
    sim::throwPitch(v);
    run(3000);
    char t[64]; snprintf(t, sizeof t, "After a %.0f mph pitch:", v); show(t);
  }
  hold(true, false, 60); run(500);  show("PREV tapped:");
  hold(true, false, 900); run(1500); show("PREV held (session summary):");
  Serial.in = "list\n"; run(100); pullSerial();
  printf("Serial log:\n");
  for (auto& l : logLines) printf("  %s\n", l.c_str());
  return 0;
}

int main(int argc, char** argv) {
  SetConsoleOutputCP(CP_UTF8);
  setup();
  if (argc > 1 && !strcmp(argv[1], "--demo")) return demo();

  HANDLE h = GetStdHandle(STD_OUTPUT_HANDLE);
  DWORD mode = 0;
  GetConsoleMode(h, &mode);
  SetConsoleMode(h, mode | ENABLE_VIRTUAL_TERMINAL_PROCESSING);
  printf("\x1b[2J\x1b[?25l");

  std::uniform_real_distribution<double> rnd(55, 95);
  LARGE_INTEGER freq, t0, now;
  QueryPerformanceFrequency(&freq);
  QueryPerformanceCounter(&t0);
  uint64_t ticks = 0;
  for (;;) {
    while (_kbhit()) {
      const int k = _getch();
      switch (k) {
        case 'q': case 'Q': case 27: printf("\x1b[?25h\n"); return 0;
        case 'p': sim::throwPitch(setMph); break;
        case 'r': sim::throwPitch(std::round(rnd(sim::rng) * 10) / 10); break;
        case '+': case '=': setMph = std::min(130.0, setMph + 1); break;
        case '-': case '_': setMph = std::max(20.0, setMph - 1); break;
        case ']': setMph = std::min(130.0, setMph + 5); break;
        case '[': setMph = std::max(20.0, setMph - 5); break;
        case '>': case '.': carMph = std::min(80.0, carMph + 1); break;
        case '<': case ',': carMph = std::max(15.0, carMph - 1); break;
        case 'a': hold(true, false, 60); break;
        case 'd': hold(false, true, 60); break;
        case 'A': hold(true, false, 900); break;
        case 'D': hold(false, true, 900); break;
        case 'b': case 'B': hold(true, true, 2300); break;
        case 't': case 'T': hold(false, true, 1500); sim::throwPitch(setMph); break;   // trigger + pitch
        case 'm': case 'M': hold(true, false, 4200); break;                         // switch mode
        case 'c': case 'C': sim::driveBy(carMph); break;
        case 'n': case 'N': sim::fan = !sim::fan; break;
        case 'g': sim::amp = std::max(1.0, sim::amp - 2); break;
        case 'G': sim::amp = std::min(200.0, sim::amp + 2); break;
        case ':': {
          printf("\x1b[?25h\x1b[999;1H\x1b[2K  serial> ");
          fflush(stdout);
          char line[128] = "";
          if (fgets(line, sizeof line, stdin)) Serial.in += line;
          printf("\x1b[?25l\x1b[2J");
          QueryPerformanceCounter(&t0);   // don't fast-forward over the time spent typing
          ticks = 0;
          break;
        }
        case 0: case 224: _getch(); break;   // arrow/function keys: ignore
      }
    }
    // Keep simulated time in step with the wall clock (10 ms per tick).
    QueryPerformanceCounter(&now);
    const uint64_t due = (uint64_t)((now.QuadPart - t0.QuadPart) * 100 / freq.QuadPart);
    int n = 0;
    while (ticks < due && n++ < 20) { tick(); ++ticks; }
    if (ticks < due) ticks = due;   // too slow: drop time rather than lag forever
    if (!sim::busy()) sim::events.clear();
    draw();
    Sleep(30);
  }
}
