// radar_gun.ino — DIY baseball radar gun
// Teensy 4.0 + CDM324 (or IPM-165) 24 GHz Doppler module + 2-stage op-amp on A0.
// See README.md for the circuit.
//
// Sampling: IntervalTimer ISR at 25 kHz writes 12-bit ADC values into a ring
// buffer. The main loop pulls a 1024-sample frame every 256 new samples and runs
// it through radar::SpeedEstimator (FFT) and radar::PitchTracker.
//
// The last kHistorySize pitches are kept in RAM until power-off. Two buttons
// step through them on the OLED, and the "csv" serial command downloads them
// (tools/download.html does that from a browser).
//
// Libraries (only if USE_OLED): Adafruit_SSD1306, Adafruit_GFX.

#include "doppler_dsp.h"
#include "pitch_history.h"

// ---------------- Options ----------------
#define USE_OLED      1   // 128x64 SSD1306 I2C display (SDA 18, SCL 19, addr 0x3C)
#define SHOW_KMH      0   // 1 = display km/h instead of mph
#define PRINT_FRAMES  0   // 1 = print every frame detection (for tuning gain/threshold)
#define PRINT_LEVELS  0   // 1 = print ADC min/max/mean once a second (check bias & clipping)
#define CAL_MODE      0   // 1 = calibration: show the average speed of a steady target (car test)

// Calibration: true speed / speed shown in CAL_MODE with this set to 1.0. See README.
#define CALIBRATION   1.000f

// Buttons: momentary, between the pin and GND (internal pull-ups).
constexpr int kBtnPrev = 2;      // left:  older pitch;  hold = session summary
constexpr int kBtnNext = 3;      // right: newer pitch;  hold = back to live
constexpr int kHistorySize = 50; // pitches kept until power-off
constexpr uint32_t kLongPressMs = 700;
constexpr uint32_t kBrowseTimeoutMs = 30000;   // drop back to live after this long idle

#if USE_OLED
#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
Adafruit_SSD1306 oled(128, 64, &Wire, -1);
#endif

constexpr int kAdcPin = A0;
constexpr uint32_t kRing = 4096;                 // power of two; ~164 ms of slack
static volatile uint16_t ring[kRing];
static volatile uint32_t writeCount = 0;

IntervalTimer sampler;
radar::Config cfg;
radar::SpeedEstimator est;
radar::PitchTracker tracker;

static float frame[radar::kN];
static uint32_t nextEnd = radar::kN;             // writeCount at which next frame is complete
static uint32_t overruns = 0;
static bool readyShown = false;

// ---------------------------------------------------------------------------
void sampleIsr() {
  ring[writeCount & (kRing - 1)] = analogRead(kAdcPin);
  writeCount = writeCount + 1;
}

[[maybe_unused]] static float toDisplayUnits(float mph) { return SHOW_KMH ? mph * 1.609344f : mph; }
[[maybe_unused]] static const char* unitName() { return SHOW_KMH ? "km/h" : "mph"; }

static void showMessage(const char* msg) {
#if USE_OLED
  oled.clearDisplay();
  oled.setTextSize(2);
  oled.setTextColor(SSD1306_WHITE);
  oled.setCursor(0, 24);
  oled.print(msg);
  oled.display();
#endif
  Serial.println(msg);
}

#if !CAL_MODE
// ---------------- Pitch history and screens ----------------
radar::PitchHistory<kHistorySize> history;

enum class Screen { Live, Browse, Summary };
static Screen screen = Screen::Live;
static int browseIdx = 0;                 // 0 = newest
static uint32_t lastButtonMs = 0;

static void formatAgo(uint32_t ms, char* out, size_t n) {
  const uint32_t s = ms / 1000;
  if (s < 60) snprintf(out, n, "%lus ago", (unsigned long)s);
  else if (s < 3600) snprintf(out, n, "%lum%02lus ago", (unsigned long)(s / 60), (unsigned long)(s % 60));
  else snprintf(out, n, "%luh%02lum ago", (unsigned long)(s / 3600), (unsigned long)((s / 60) % 60));
}

#if USE_OLED
// Big speed in the middle, a small line above and below.
static void drawSpeed(float mph, const char* top, const char* bottom) {
  char buf[8];
  snprintf(buf, sizeof buf, "%.1f", toDisplayUnits(mph));
  oled.clearDisplay();
  oled.setTextColor(SSD1306_WHITE);
  oled.setTextSize(1);
  oled.setCursor(0, 0);
  oled.print(top);
  oled.setTextSize(4);                          // 24 px per char
  int16_t x = (128 - (int16_t)strlen(buf) * 24) / 2;
  oled.setCursor(x < 0 ? 0 : x, 14);
  oled.print(buf);
  oled.setTextSize(1);
  oled.setCursor(0, 56);
  oled.print(bottom);
  oled.display();
}
#endif

static void render() {
#if USE_OLED
  char top[32], bottom[32], ago[16];
  if (screen == Screen::Live) {
    if (history.empty()) { showMessage(readyShown ? "READY" : "WARMUP"); return; }
    const radar::PitchRecord& r = history.recent(0);
    snprintf(top, sizeof top, "#%lu", (unsigned long)r.number);
    snprintf(bottom, sizeof bottom, "%s  SNR %.0fdB", unitName(), r.snrDb);
    drawSpeed(r.mph, top, bottom);
  } else if (screen == Screen::Browse) {
    const radar::PitchRecord& r = history.recent(browseIdx);
    formatAgo(millis() - r.timeMs, ago, sizeof ago);
    snprintf(top, sizeof top, "< #%lu  (%d of %d) >", (unsigned long)r.number,
             history.size() - browseIdx, history.size());
    snprintf(bottom, sizeof bottom, "%s  %s", unitName(), ago);
    drawSpeed(r.mph, top, bottom);
  } else {
    oled.clearDisplay();
    oled.setTextColor(SSD1306_WHITE);
    oled.setTextSize(1);
    oled.setCursor(0, 0);
    oled.printf("SESSION  (%s)", unitName());
    oled.setTextSize(2);
    oled.setCursor(0, 14);
    oled.printf("Top %.1f", toDisplayUnits(history.maxMph()));
    oled.setCursor(0, 34);
    oled.printf("Avg %.1f", toDisplayUnits(history.avgMph()));
    oled.setTextSize(1);
    oled.setCursor(0, 56);
    oled.printf("N %lu   Last5 %.1f", (unsigned long)history.total(),
                toDisplayUnits(history.avgMph(5)));
    oled.display();
  }
#endif
}

static void recordPitch(const radar::Pitch& p) {
  radar::PitchRecord r;
  r.timeMs = millis();
  r.mph = p.mph;
  r.snrDb = p.snrDb;
  r.frames = (uint16_t)p.hits;
  r.durationMs = (uint16_t)p.durationMs;
  const radar::PitchRecord& s = history.add(r);
  Serial.printf("PITCH #%lu %.1f %s   (%d frames, %.0f ms, best SNR %.1f dB, overruns %lu)\n",
                (unsigned long)s.number, toDisplayUnits(s.mph), unitName(), p.hits, p.durationMs,
                p.snrDb, (unsigned long)overruns);
  screen = Screen::Live;                        // always show a new pitch
  render();
}

// ---------------- Buttons ----------------
struct Button {
  int pin;
  bool down = false, rawLast = false, longFired = false;
  uint32_t changedMs = 0, pressedMs = 0;
  enum Event { None, Short, Long };

  Event poll(uint32_t now) {
    const bool raw = digitalRead(pin) == LOW;
    if (raw != rawLast) { rawLast = raw; changedMs = now; }
    if (now - changedMs < 20 || raw == down) {           // 20 ms debounce
      if (down && !longFired && now - pressedMs >= kLongPressMs) { longFired = true; return Long; }
      return None;
    }
    down = raw;
    if (down) { pressedMs = now; longFired = false; return None; }
    return longFired ? None : Short;                     // short press fires on release
  }
};
static Button btnPrev{kBtnPrev}, btnNext{kBtnNext};

static void handleButtons() {
  const uint32_t now = millis();
  const Button::Event prev = btnPrev.poll(now), next = btnNext.poll(now);
  if (prev == Button::None && next == Button::None) {
    if (screen != Screen::Live && now - lastButtonMs > kBrowseTimeoutMs) { screen = Screen::Live; render(); }
    return;
  }
  lastButtonMs = now;
  if (history.empty()) { showMessage("NO PITCHES"); return; }

  if (prev == Button::Long) {
    screen = Screen::Summary;
  } else if (next == Button::Long) {
    screen = Screen::Live;
  } else if (prev == Button::Short) {
    if (screen == Screen::Browse) { if (browseIdx < history.size() - 1) ++browseIdx; }
    else { screen = Screen::Browse; browseIdx = history.size() > 1 ? 1 : 0; }   // live shows #0 already
  } else if (next == Button::Short) {
    if (screen == Screen::Browse && browseIdx > 0) --browseIdx;
    else screen = Screen::Live;
  }
  render();
}

// ---------------- Serial commands ----------------
// help | list | csv | clear
static void printCsv() {
  const uint32_t now = millis();
  Serial.printf("# radargun-csv v1 uptime_ms=%lu count=%d total=%lu calibration=%.4f\n",
                (unsigned long)now, history.size(), (unsigned long)history.total(), (double)cfg.calibration);
  Serial.println("pitch,mph,kmh,ms_ago,snr_db,frames,duration_ms");
  for (int i = history.size() - 1; i >= 0; --i) {              // oldest first
    const radar::PitchRecord& r = history.recent(i);
    Serial.printf("%lu,%.1f,%.1f,%lu,%.1f,%u,%u\n", (unsigned long)r.number, r.mph, r.mph * 1.609344f,
                  (unsigned long)(now - r.timeMs), r.snrDb, (unsigned)r.frames, (unsigned)r.durationMs);
  }
  Serial.println("# end");
}

static void printList() {
  if (history.empty()) { Serial.println("No pitches yet."); return; }
  char ago[16];
  Serial.printf("Last %d of %lu pitches (newest first), %s:\n", history.size(),
                (unsigned long)history.total(), unitName());
  for (int i = 0; i < history.size(); ++i) {
    const radar::PitchRecord& r = history.recent(i);
    formatAgo(millis() - r.timeMs, ago, sizeof ago);
    Serial.printf("  #%-4lu %6.1f   %-12s SNR %4.1f dB\n", (unsigned long)r.number,
                  toDisplayUnits(r.mph), ago, r.snrDb);
  }
  Serial.printf("Top %.1f  Avg %.1f  Last5 %.1f\n", toDisplayUnits(history.maxMph()),
                toDisplayUnits(history.avgMph()), toDisplayUnits(history.avgMph(5)));
}

static void handleSerial() {
  static char line[32];
  static size_t len = 0;
  while (Serial.available() > 0) {
    const char c = (char)Serial.read();
    if (c == '\r') continue;
    if (c != '\n') { if (len < sizeof line - 1) line[len++] = c; continue; }
    line[len] = 0;
    len = 0;
    if (!strcmp(line, "csv")) printCsv();
    else if (!strcmp(line, "list")) printList();
    else if (!strcmp(line, "clear")) { history.clear(); screen = Screen::Live; render(); Serial.println("History cleared."); }
    else if (line[0]) Serial.println("Commands: list, csv, clear");
  }
}

#endif  // !CAL_MODE

#if CAL_MODE
// Averages every detection of a steady target. Prints a running average every
// ~0.5 s and a final average when the target has been gone for 0.5 s.
static void calibrationUpdate(const radar::Detection& d) {
  static double sum = 0, sumSq = 0;
  static uint32_t n = 0, quiet = 0, sinceShow = 0;
  if (d.valid) {
    sum += d.mph; sumSq += (double)d.mph * d.mph; ++n; quiet = 0;
    if (++sinceShow >= 50) {
      sinceShow = 0;
      const float avg = sum / n;
      Serial.printf("cal: avg %.2f mph over %lu frames (now %.2f, %.1f dB)\n",
                    avg, (unsigned long)n, d.mph, d.snrDb);
#if USE_OLED
      char buf[24];
      snprintf(buf, sizeof buf, "CAL %.2f", avg);
      showMessage(buf);
#endif
    }
  } else if (n && ++quiet > 50) {
    const double avg = sum / n;
    const double sd = sqrt(fmax(0.0, sumSq / n - avg * avg));
    Serial.printf("CAL RESULT: %.2f mph  (spread %.2f mph, %lu frames)\n",
                  avg, sd, (unsigned long)n);
#if USE_OLED
    char buf[24];
    snprintf(buf, sizeof buf, "=%.2f", avg);
    showMessage(buf);
#endif
    sum = sumSq = 0; n = 0; sinceShow = 0;
  }
}
#endif

// ---------------------------------------------------------------------------
void setup() {
  Serial.begin(115200);
  pinMode(kAdcPin, INPUT_DISABLE);   // Teensy 4 pad keeper glitches near mid-rail, right where the signal idles
  analogReadResolution(12);
  analogReadAveraging(1);

  // Tweak detection here rather than in the header.
  cfg.minMph = 20.0f;
  cfg.maxMph = 130.0f;
  cfg.snrDb = 13.0f;           // lower (10-11) for more range, raise if you see ghosts
  cfg.cosineAngleDeg = 0.0f;   // set if you can't get in line with the ball
  cfg.calibration = CALIBRATION;
#if CAL_MODE
  // A car at steady speed is one long, constant tone. Don't discard it as "too long"
  // and don't absorb it into the noise floor.
  cfg.maxEventMs = 600000.0f;
  cfg.minMph = 10.0f;
#endif
  est.begin(cfg);
  tracker.begin(cfg);
  pinMode(kBtnPrev, INPUT_PULLUP);
  pinMode(kBtnNext, INPUT_PULLUP);

#if USE_OLED
  Wire.begin();
  Wire.setClock(400000);
  if (!oled.begin(SSD1306_SWITCHCAPVCC, 0x3C)) Serial.println("OLED not found");
#endif
  showMessage("WARMUP");

  sampler.priority(32);                          // keep sample timing steady
  sampler.begin(sampleIsr, 1e6f / radar::kFs);   // 40 us
}

void loop() {
#if !CAL_MODE
  handleButtons();
  handleSerial();
#endif

  noInterrupts();
  const uint32_t wc = writeCount;
  interrupts();

  if ((int32_t)(wc - nextEnd) < 0) return;       // next frame not complete yet

  // If we fell so far behind that the ring is about to overwrite our frame, skip ahead.
  if (wc - nextEnd > kRing - radar::kN - radar::kHop) {
    nextEnd = wc;
    ++overruns;
  }

  const uint32_t first = nextEnd - radar::kN;
  for (int i = 0; i < radar::kN; ++i) frame[i] = ring[(first + i) & (kRing - 1)];
  nextEnd += radar::kHop;

#if PRINT_LEVELS
  static uint32_t lastLevels = 0;
  if (millis() - lastLevels > 1000) {
    lastLevels = millis();
    float mn = 4095, mx = 0, sum = 0;
    for (int i = 0; i < radar::kN; ++i) {
      mn = min(mn, frame[i]); mx = max(mx, frame[i]); sum += frame[i];
    }
    Serial.printf("ADC min %.0f  max %.0f  mean %.0f\n", mn, mx, sum / radar::kN);
  }
#endif

  const radar::Detection d = est.process(frame);

  if (!readyShown && est.ready()) {
    readyShown = true;
#if CAL_MODE
    showMessage("READY");
#else
    if (history.empty()) showMessage("READY");
#endif
  }

#if PRINT_FRAMES
  if (d.valid) Serial.printf("  %.1f %s  %.1f dB\n", toDisplayUnits(d.mph), unitName(), d.snrDb);
#endif

#if CAL_MODE
  calibrationUpdate(d);
#else
  radar::Pitch p;
  if (tracker.update(d, p)) recordPitch(p);
#endif
}
