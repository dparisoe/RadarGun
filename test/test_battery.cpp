// Host test for the BATTERY option: the ISR's battery reading, the hold on the
// radar sample it replaces, the % shown, the low-battery warning, the bat command.
//
// Build:  g++ -std=gnu++17 -Itest/stub -I. test/test_battery.cpp -o test_battery && ./test_battery
#define BATTERY 1
#include "Arduino.h"
#include "../radar_gun/radar_gun.ino"

static int fails = 0;
static void expect(bool ok, const char* what) {
  printf("  [%s] %s\n", ok ? "PASS" : "FAIL", what);
  if (!ok) ++fails;
}
static int rawFor(float volts) { return (int)lroundf(volts / 2.0f / 3.3f * 4095.0f); }

// Run the sampling ISR for n ticks with a changing radar signal on A0.
static void runIsr(uint32_t n) {
  for (uint32_t k = 0; k < n; ++k) {
    g_adc[A0] = 2048 + (int)((writeCount * 37) % 200) - 100;
    sampleIsr();
  }
}

int main() {
  setup();
  readyShown = true;
  render();
  expect(oled.screen.find('%') == std::string::npos, "no battery figure before the first reading");

  g_adc[A1] = rawFor(3.92f);
  const uint32_t before = writeCount;
  runIsr(kBatEvery - 1);
  expect(batReads == 0, "no battery reading before 2 s of samples");
  const uint16_t last = ring[(writeCount - 1) & (kRing - 1)];
  runIsr(1);
  expect(batReads == 1, "battery read on tick 50000 (every 2 s)");
  expect(writeCount == before + kBatEvery, "sample count keeps running through the battery read");
  expect(ring[(writeCount - 1) & (kRing - 1)] == last, "the replaced radar sample repeats the previous one");
  g_adc[A0] = 2500; sampleIsr();
  expect(ring[(writeCount - 1) & (kRing - 1)] == 2500, "radar sampling resumes on the next tick");

  batteryUpdate();
  printf("    %.3f V -> %d%%, screen: %s\n", batVolts, batPct, oled.screen.c_str());
  expect(fabsf(batVolts - 3.92f) < 0.01f, "voltage within 10 mV through the 1M/1M divider");
  expect(batPct == 65 && oled.screen.find("65%") != std::string::npos, "3.92 V shows 65% on the ready screen");

  for (int i = 0; i < 3; ++i) { radar::Pitch p; p.mph = 70; p.hits = 20; p.durationMs = 400; p.snrDb = 20; recordPitch(p); }
  expect(oled.screen.find("65%") != std::string::npos, "battery shown on the live pitch screen");
  g_pin[kBtnPrev] = LOW; for (int t = 0; t < 50; t += 5) { g_millis += 5; handleButtons(); }
  g_pin[kBtnPrev] = HIGH; for (int i = 0; i < 10; ++i) { g_millis += 5; handleButtons(); }
  expect(screen == Screen::Browse && oled.screen.find('%') == std::string::npos, "not on the browse screen (line is full)");
  g_millis += 31000; handleButtons();

  g_adc[A1] = rawFor(3.40f);
  for (int i = 0; i < 12; ++i) { runIsr(kBatEvery); batteryUpdate(); }
  printf("    %.3f V -> %d%%, screen: %s\n", batVolts, batPct, oled.screen.c_str());
  expect(lowWarned && oled.screen.find("LOW") != std::string::npos, "falling below 3.45 V warns LOW BATTERY");
  g_millis += 3000; handleButtons();
  printf("    after the warning: %s\n", oled.screen.c_str());
  expect(oled.screen.find("LOW") != std::string::npos && batPct == 0, "corner shows LOW at 0-5%");

  g_adc[A1] = rawFor(4.17f);
  for (int i = 0; i < 20; ++i) { runIsr(kBatEvery); batteryUpdate(); }
  expect(!lowWarned && batPct == 95, "charged again: warning re-armed, 95%");

  Serial.out.clear(); Serial.in = "bat\n"; handleSerial();
  printf("    %s", Serial.out.c_str());
  expect(Serial.out.find("Battery 4.1") != std::string::npos, "bat command prints the voltage");

  printf("%s\n", fails ? "BATTERY TESTS FAILED" : "All battery tests passed");
  return fails;
}
