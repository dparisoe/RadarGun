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
// Calibration (car test) runs on the gun: hold both buttons for 2 s. The factor
// is saved in EEPROM and survives power-off. See README "Calibration".
//
// Two modes, switched by holding the left button for 4 s (saved in EEPROM):
//   AUTO     every pitch is recorded.
//   TRIGGER  on the live screen, hold the right button while the ball is in the
//            air. Only a pitch seen during the hold (or just after letting go) is
//            kept, one per hold (the fastest), so throws back to the pitcher and
//            warm-up tosses don't fill the history.
//
// Libraries (only if USE_OLED): Adafruit_SSD1306, Adafruit_GFX.

#include "doppler_dsp.h"
#include "pitch_history.h"
#include "calibration.h"
#include <EEPROM.h>

// ---------------- Options ----------------
#define USE_OLED      1   // 128x64 SSD1306 I2C display (SDA 18, SCL 19, addr 0x3C)
#define SHOW_KMH      0   // 1 = display km/h instead of mph
#define PRINT_FRAMES  0   // 1 = print every frame detection (for tuning gain/threshold)
#define PRINT_LEVELS  0   // 1 = print ADC min/max/mean once a second (check bias & clipping)

#ifndef BATTERY
#define BATTERY       0   // 1 = built-in battery option: show charge level (cell on A1 / pin 15)
#endif

// Used only until a calibration has been saved on the gun (hold both buttons).
#define CALIBRATION   1.000f

// Buttons: momentary, between the pin and GND (internal pull-ups).
constexpr int kBtnPrev = 2;      // left:  older pitch;  hold = session summary;
                                 //        hold 4 s = switch AUTO / TRIGGER mode
constexpr int kBtnNext = 3;      // right: newer pitch;  hold = back to live;
                                 //        TRIGGER mode, live screen: hold while the ball flies
                                 // both held 2 s: enter / leave calibration
constexpr int kHistorySize = 50; // pitches kept until power-off
constexpr uint32_t kLongPressMs = 700;
constexpr uint32_t kModeHoldMs = 4000;     // left held this long: switch mode
constexpr uint32_t kTriggerGraceMs = 500;  // a pitch still counts this long after letting go
constexpr uint32_t kTriggerSlackMs = 150;  // allowance for frame and processing delay
constexpr uint32_t kRepeatMs = 200;        // auto-repeat while held (speed entry)
constexpr uint32_t kChordMs = 2000;        // both buttons
constexpr uint32_t kToastMs = 2500;        // how long one-off messages stay up
constexpr uint32_t kBrowseTimeoutMs = 30000;   // drop back to live after this long idle
constexpr float kCalMinSnrDb = 13.0f;          // calibration threshold, whatever cfg.snrDb is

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
radar::Config cfg;                 // normal (pitch) settings
radar::SpeedEstimator est;
radar::PitchTracker tracker;
radar::Calibrator calibrator;

static float frame[radar::kN];
static uint32_t nextEnd = radar::kN;             // writeCount at which next frame is complete
static uint32_t overruns = 0;
static bool readyShown = false;

#if BATTERY
constexpr int kBatPin = A1;                  // pin 15: cell through a 1 M / 1 M divider + 100 nF
constexpr uint32_t kBatEvery = 50000;        // one battery reading every 2 s, taken by the ISR
static volatile uint16_t batRaw = 0;
static volatile uint32_t batReads = 0;
#endif

// ---------------------------------------------------------------------------
void sampleIsr() {
  const uint32_t i = writeCount;
#if BATTERY
  // The ADC belongs to this ISR, so the battery is read here: once every 2 s one
  // conversion goes to the battery pin and the previous radar sample is repeated.
  static uint32_t batTick = 0;
  if (++batTick >= kBatEvery) {
    batTick = 0;
    batRaw = analogRead(kBatPin);
    batReads = batReads + 1;
    ring[i & (kRing - 1)] = ring[(i - 1) & (kRing - 1)];
    writeCount = i + 1;
    return;
  }
#endif
  ring[i & (kRing - 1)] = analogRead(kAdcPin);
  writeCount = i + 1;
}

static float toDisplayUnits(float mph) { return SHOW_KMH ? mph * 1.609344f : mph; }
static const char* unitName() { return SHOW_KMH ? "km/h" : "mph"; }

// ---------------- Battery level (BATTERY 1) ----------------
#if BATTERY
constexpr float kBatDivider = 2.0f;          // 1 M / 1 M
constexpr float kBatCal = 1.000f;            // multimeter volts / shown volts, if you want it exact
static float batVolts = 0.0f;                // smoothed cell voltage; 0 until the first reading
static int batPct = -1;                      // shown in 5% steps; -1 until the first reading
static bool lowWarned = false;

// Rough resting-voltage curve for a 1S LiPo. Reads high while charging.
static int percentFromVolts(float v) {
  static const float vt[] = {3.40f, 3.50f, 3.60f, 3.65f, 3.70f, 3.75f, 3.80f, 3.90f, 4.00f, 4.10f, 4.20f};
  static const int pt[] = {0, 5, 10, 20, 30, 40, 50, 65, 80, 90, 100};
  if (v <= vt[0]) return 0;
  for (int k = 1; k < 11; ++k)
    if (v < vt[k]) return pt[k - 1] + (int)((pt[k] - pt[k - 1]) * (v - vt[k - 1]) / (vt[k] - vt[k - 1]));
  return 100;
}
#endif

// Small battery figure in the top-right corner (live, summary and message screens).
static void drawBattery() {
#if BATTERY && USE_OLED
  if (batPct < 0) return;
  char b[8];
  if (batPct <= 5) snprintf(b, sizeof b, "LOW");
  else snprintf(b, sizeof b, "%d%%", batPct);
  oled.setTextSize(1);
  oled.setTextColor(SSD1306_WHITE);
  oled.setCursor(128 - 6 * (int16_t)strlen(b), 0);
  oled.print(b);
#endif
}

// Large text fits 10 characters per line; longer messages wrap at a space.
static void showMessage(const char* msg) {
#if USE_OLED
  oled.clearDisplay();
  oled.setTextSize(2);
  oled.setTextColor(SSD1306_WHITE);
  const size_t len = strlen(msg);
  const char* split = nullptr;
  if (len > 10)
    for (const char* p = msg; *p && p - msg <= 10; ++p) if (*p == ' ') split = p;
  if (split) {
    char first[12];
    snprintf(first, sizeof first, "%.*s", (int)(split - msg), msg);
    oled.setCursor(0, 14);
    oled.print(first);
    oled.setCursor(0, 36);
    oled.print(split + 1);
  } else {
    oled.setCursor(0, 24);
    oled.print(msg);
  }
  drawBattery();
  oled.display();
#endif
  Serial.println(msg);
}

// ---------------- Pitch history and screens ----------------
radar::PitchHistory<kHistorySize> history;

enum class Screen { Live, Browse, Summary, CalMeasure, CalEnter };
static Screen screen = Screen::Live;
static int browseIdx = 0;                 // 0 = newest
static uint32_t lastButtonMs = 0;
static uint32_t toastUntil = 0;           // a one-off message is showing until then
static float calEntry = 0.0f;             // GPS speed being entered, display units
static char calStatus[24] = "";           // bottom line on the measure screen

// TRIGGER mode state. A "hold" is one pull of the trigger (right button on the live screen).
static bool triggerMode = false;
static bool armed = false;                // trigger held right now
static bool nextIsTrigger = false;        // the right button's current press is a trigger pull
static uint32_t armStartMs = 0;           // last hold: when it began
static uint32_t armEndMs = 0;             //            when it stops counting (release + grace)
static uint32_t holdCount = 0;            // holds so far
static uint32_t holdWithPitch = 0;        // the hold that recorded the newest pitch (0 = none)

static bool inCalibration() { return screen == Screen::CalMeasure || screen == Screen::CalEnter; }
static float fromDisplayUnits(float v) { return SHOW_KMH ? v / 1.609344f : v; }

static void toast(const char* msg) {
  showMessage(msg);
  toastUntil = millis() + kToastMs;
}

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
  if (screen == Screen::Live) drawBattery();     // the browse line is too long to share
  oled.display();
}
#endif

static void render() {
#if USE_OLED
  char top[32], bottom[32], ago[16];
  if (screen == Screen::Live) {
    if (armed && holdWithPitch != holdCount) { showMessage("ARMED"); return; }
    if (history.empty()) {
      showMessage(!readyShown ? "WARMUP" : triggerMode ? "READY TRIGGER" : "READY");
      return;
    }
    const radar::PitchRecord& r = history.recent(0);
    snprintf(top, sizeof top, "#%lu%s", (unsigned long)r.number,
             !triggerMode ? "" : armed ? "  ARMED" : "  TRIGGER");
    snprintf(bottom, sizeof bottom, "%s  SNR %.0fdB", unitName(), r.snrDb);
    drawSpeed(r.mph, top, bottom);
  } else if (screen == Screen::Browse) {
    const radar::PitchRecord& r = history.recent(browseIdx);
    formatAgo(millis() - r.timeMs, ago, sizeof ago);
    snprintf(top, sizeof top, "< #%lu  (%d of %d) >", (unsigned long)r.number,
             history.size() - browseIdx, history.size());
    snprintf(bottom, sizeof bottom, "%s  %s", unitName(), ago);
    drawSpeed(r.mph, top, bottom);
  } else if (screen == Screen::CalMeasure) {
    snprintf(top, sizeof top, "CALIBRATE  runs %d", calibrator.runs());
    if (calibrator.inRun()) {
      drawSpeed(calibrator.runningMph(), top, "tracking...");
    } else if (calibrator.runs()) {
      drawSpeed(calibrator.measuredMph(), top, calStatus[0] ? calStatus : "> enter GPS speed");
    } else {
      oled.clearDisplay();
      oled.setTextColor(SSD1306_WHITE);
      oled.setTextSize(1);
      oled.setCursor(0, 0);
      oled.print(top);
      oled.setCursor(0, 16);
      oled.print("Drive past at a");
      oled.setCursor(0, 26);
      oled.print("steady speed.");
      oled.setCursor(0, 44);
      oled.print(calStatus[0] ? calStatus : "Hold both = cancel");
      oled.display();
    }
  } else if (screen == Screen::CalEnter) {
    snprintf(top, sizeof top, "GPS SPEED (%s)", unitName());
    oled.clearDisplay();
    oled.setTextColor(SSD1306_WHITE);
    oled.setTextSize(1);
    oled.setCursor(0, 0);
    oled.print(top);
    char buf[8];
    snprintf(buf, sizeof buf, "%.1f", calEntry);
    oled.setTextSize(4);
    int16_t x = (128 - (int16_t)strlen(buf) * 24) / 2;
    oled.setCursor(x < 0 ? 0 : x, 14);
    oled.print(buf);
    oled.setTextSize(1);
    oled.setCursor(0, 56);
    oled.print("-/+  hold both = save");
    oled.display();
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
    drawBattery();
    oled.display();
  }
#endif
}

// ---------------- Field log, kept in EEPROM ----------------
// A record of every event that survives power-off, so a session at the field can be
// read later over USB with "log". Kinds: P = pitch recorded, I = pitch ignored
// (TRIGGER mode), N = near miss (nearHits..minHits-1 frames, too short to be a pitch).
// Single-frame noise is not logged. The oldest entries are overwritten when it's full.
//
// A flash write stops the Teensy, sampling included, for a moment. So entries wait in
// RAM until nothing is being tracked and the trigger isn't held, and after each write
// the frame position jumps past the gap (see loop()).
struct LogHead { uint32_t magic; uint16_t head; uint16_t count; uint16_t boot; uint16_t spare; };
struct LogRec {
  uint16_t secs;     // since power-on
  uint16_t mph10;    // speed x 10
  uint16_t durMs;
  uint8_t  boot;     // power-on number, so sessions can be told apart
  char     kind;     // 'P', 'I' or 'N'
  uint8_t  snrDb;
  uint8_t  frames;
};
constexpr uint32_t kLogMagic = 0x314C4752;     // "RGL1"
constexpr int kLogHeadAddr = 32;               // after the mode record
constexpr int kLogRecAddr = 48;
constexpr int kEepromSize = 1080;              // Teensy 4.0 emulated EEPROM
constexpr int kLogCap = (kEepromSize - kLogRecAddr) / (int)sizeof(LogRec);   // 103 entries
constexpr int kLogPending = 16;
static_assert(kLogCap >= 50, "field log too small");

static LogHead logHead;
static LogRec logPend[kLogPending];
static int logPendCount = 0;

static void loadLog() {
  EEPROM.get(kLogHeadAddr, logHead);
  if (logHead.magic != kLogMagic || logHead.head >= kLogCap || logHead.count > kLogCap)
    logHead = LogHead{kLogMagic, 0, 0, 0, 0};
  ++logHead.boot;
  EEPROM.put(kLogHeadAddr, logHead);           // before sampling starts, so no gap to skip
}

static void logEvent(char kind, const radar::Pitch& p) {
  if (logPendCount == kLogPending) return;     // writes held off for a long time: drop
  LogRec& r = logPend[logPendCount++];
  r.secs = (uint16_t)min(millis() / 1000, (uint32_t)65535);
  r.mph10 = (uint16_t)lroundf(p.mph * 10.0f);
  r.durMs = (uint16_t)min(p.durationMs, 65535.0f);
  r.boot = (uint8_t)logHead.boot;
  r.kind = kind;
  r.snrDb = (uint8_t)min(lroundf(p.snrDb), 255L);
  r.frames = (uint8_t)min(p.hits, 255);
}

// Writes one waiting entry. Returns true if it wrote (the caller skips the gap).
static bool flushLogOne() {
  if (logPendCount == 0) return false;
  EEPROM.put(kLogRecAddr + logHead.head * (int)sizeof(LogRec), logPend[0]);
  logHead.head = (uint16_t)((logHead.head + 1) % kLogCap);
  if (logHead.count < kLogCap) ++logHead.count;
  EEPROM.put(kLogHeadAddr, logHead);
  --logPendCount;
  for (int i = 0; i < logPendCount; ++i) logPend[i] = logPend[i + 1];
  return true;
}

static void printLog() {
  Serial.printf("Field log: %u entries, oldest first. This is power-on #%u.\n",
                (unsigned)logHead.count, (unsigned)logHead.boot);
  Serial.printf("P = pitch, I = ignored (trigger not held, or slower in the same hold), N = near miss\n");
  Serial.printf("boot  time     kind  %-5s  SNR  frames    ms\n", unitName());
  for (int i = 0; i < logHead.count; ++i) {
    const int idx = (logHead.head - logHead.count + i + kLogCap) % kLogCap;
    LogRec r;
    EEPROM.get(kLogRecAddr + idx * (int)sizeof(LogRec), r);
    Serial.printf("%4u  %2u:%02u:%02u  %c   %6.1f  %3u  %6u  %4u\n", (unsigned)r.boot,
                  r.secs / 3600u, r.secs / 60u % 60u, r.secs % 60u, r.kind,
                  toDisplayUnits(r.mph10 / 10.0f), (unsigned)r.snrDb, (unsigned)r.frames, (unsigned)r.durMs);
  }
  for (int i = 0; i < logPendCount; ++i)
    Serial.printf("(not yet saved) %c %.1f\n", logPend[i].kind, toDisplayUnits(logPend[i].mph10 / 10.0f));
}

static void clearLog() {
  logHead.head = 0;
  logHead.count = 0;
  logPendCount = 0;
  EEPROM.put(kLogHeadAddr, logHead);
}

// replace = overwrite the newest record instead of adding one (same trigger pull).
static void recordPitch(const radar::Pitch& p, bool replace = false) {
  radar::PitchRecord r;
  r.timeMs = millis();
  r.mph = p.mph;
  r.snrDb = p.snrDb;
  r.frames = (uint16_t)p.hits;
  r.durationMs = (uint16_t)p.durationMs;
  const radar::PitchRecord& s = replace ? history.replaceNewest(r) : history.add(r);
  logEvent('P', p);
  Serial.printf("PITCH #%lu %.1f %s   (%d frames, %.0f ms, best SNR %.1f dB, overruns %lu)\n",
                (unsigned long)s.number, toDisplayUnits(s.mph), unitName(), p.hits, p.durationMs,
                p.snrDb, (unsigned long)overruns);
  screen = Screen::Live;                        // always show a new pitch
  toastUntil = 0;
  render();
}

// Every pitch the tracker reports comes here. In TRIGGER mode it's kept only if the
// ball was seen during the last trigger pull (or within the grace time after it).
static void onPitch(const radar::Pitch& p) {
  if (!triggerMode) { recordPitch(p); return; }
  // The tracker reports a pitch endGapMs after its last detection.
  const uint32_t now = millis();
  const uint32_t seenEnd = now - (uint32_t)cfg.endGapMs;
  const uint32_t seenStart = seenEnd - (uint32_t)p.durationMs;
  const uint32_t holdEnd = armed ? now : armEndMs;
  const bool inHold = holdCount > 0 &&
                      (int32_t)(seenStart - holdEnd) <= (int32_t)kTriggerSlackMs &&
                      (int32_t)(armStartMs - seenEnd) <= (int32_t)kTriggerSlackMs;
  if (!inHold) {
    Serial.printf("ignored %.1f %s: trigger not held\n", toDisplayUnits(p.mph), unitName());
    logEvent('I', p);
    return;
  }
  if (holdWithPitch == holdCount && !history.empty()) {     // this pull already caught one
    if (p.mph <= history.recent(0).mph) {
      Serial.printf("ignored %.1f %s: slower than #%lu in the same trigger pull\n", toDisplayUnits(p.mph),
                    unitName(), (unsigned long)history.recent(0).number);
      logEvent('I', p);
      return;
    }
    recordPitch(p, true);
    return;
  }
  holdWithPitch = holdCount;
  recordPitch(p);
}

// ---------------- Mode (AUTO / TRIGGER), kept in EEPROM ----------------
struct StoredMode { uint32_t magic; uint32_t trigger; };
constexpr uint32_t kModeMagic = 0x314D4752;     // "RGM1"
constexpr int kModeAddr = 16;                   // after the calibration record

static bool loadTriggerMode() {
  StoredMode m;
  EEPROM.get(kModeAddr, m);
  return m.magic == kModeMagic && m.trigger == 1;
}

static void setTriggerMode(bool on) {
  triggerMode = on;
  armed = false;
  const StoredMode m{kModeMagic, on ? 1u : 0u};
  EEPROM.put(kModeAddr, m);
  Serial.printf("Mode: %s\n", on ? "TRIGGER (hold right while the ball is in the air)" : "AUTO");
  screen = Screen::Live;
  toast(on ? "TRIGGER MODE" : "AUTO MODE");
}

// ---------------- Calibration storage ----------------
struct StoredCal { uint32_t magic; float factor; };
constexpr uint32_t kCalMagic = 0x31434752;     // "RGC1"

static void applyCalibration(float f) {
  cfg.calibration = f;
  est.begin(cfg);
  tracker.begin(cfg);
}

static float loadCalibration() {
  StoredCal c;
  EEPROM.get(0, c);
  if (c.magic == kCalMagic && radar::Calibrator::plausible(c.factor)) return c.factor;
  return CALIBRATION;
}

static void saveCalibration(float f) {
  const StoredCal c{kCalMagic, f};
  EEPROM.put(0, c);
}

// ---------------- Calibration screens ----------------
// Detection settings while calibrating.
static radar::Config calibrationConfig() {
  radar::Config c = cfg;
  c.maxEventMs = 600000.0f;    // a car at steady speed is one long tone: don't discard it,
  c.noiseAlpha = 0.002f;       // and don't let the noise floor learn it as it approaches
  c.minMph = 10.0f;
  c.snrDb = max(cfg.snrDb, kCalMinSnrDb);   // a car is a strong target: keep noise out
  return c;
}

static void enterCalibration() {
  est.begin(calibrationConfig());
  calibrator.begin(cfg.calibration);
  calStatus[0] = 0;
  screen = Screen::CalMeasure;
  Serial.printf("Calibration: current factor %.4f. Drive past at a steady speed.\n", (double)cfg.calibration);
  render();
}

static void leaveCalibration(const char* msg) {
  applyCalibration(cfg.calibration);           // back to pitch settings
  screen = Screen::Live;
  toast(msg);
}

static void calibrationFrame(const radar::Detection& d) {
  const bool wasInRun = calibrator.inRun();
  const radar::Calibrator::Result r = calibrator.feed(d);
  if (r == radar::Calibrator::None) {
    static uint32_t lastDraw = 0;               // redraw the running speed ~3x a second
    if (calibrator.inRun() && (!wasInRun || millis() - lastDraw > 300)) { lastDraw = millis(); render(); }
    return;
  }
  const float shown = toDisplayUnits(calibrator.lastRunMph());
  if (r == radar::Calibrator::RunAccepted) {
    snprintf(calStatus, sizeof calStatus, "run %.2f  > GPS", shown);
    Serial.printf("CAL RUN %d: %.3f %s (misfit %.2f, %d frames, offset %.1f m)\n", calibrator.runs(), shown,
                  unitName(), calibrator.lastSpread(), calibrator.lastFrames(), calibrator.lastOffsetM());
  } else {
    snprintf(calStatus, sizeof calStatus, "%s, try again",
             r == radar::Calibrator::RunTooShort ? "too short" : "not steady");
    Serial.printf("CAL RUN rejected: %s (%d frames, misfit %.2f)\n",
                  r == radar::Calibrator::RunTooShort ? "too short" : "speed not steady",
                  calibrator.lastFrames(), calibrator.lastSpread());
  }
  render();
}

static void calibrationButtons(int prev, int next);   // defined after Button

// ---------------- Buttons ----------------
struct Button {
  int pin;
  bool down = false, rawLast = false, longFired = false, veryLongFired = false, chorded = false;
  uint32_t changedMs = 0, pressedMs = 0, repeatMs = 0;
  enum Event { None, Short, Long, Repeat, VeryLong };

  Event poll(uint32_t now) {
    const bool raw = digitalRead(pin) == LOW;
    if (raw != rawLast) { rawLast = raw; changedMs = now; }
    if (now - changedMs >= 20 && raw != down) {          // 20 ms debounce
      down = raw;
      if (down) { pressedMs = now; longFired = veryLongFired = chorded = false; return None; }
      return (longFired || chorded) ? None : Short;      // short press fires on release
    }
    if (!down || chorded) return None;
    if (!longFired && now - pressedMs >= kLongPressMs) { longFired = true; repeatMs = now; return Long; }
    if (!veryLongFired && now - pressedMs >= kModeHoldMs) { veryLongFired = true; repeatMs = now; return VeryLong; }
    if (longFired && now - repeatMs >= kRepeatMs) { repeatMs = now; return Repeat; }
    return None;
  }
};
static Button btnPrev{kBtnPrev}, btnNext{kBtnNext};

static void calibrationButtons(int prev, int next) {
  if (prev == Button::VeryLong) prev = Button::Repeat;   // no mode switch here: keep stepping
  if (next == Button::VeryLong) next = Button::Repeat;
  if (screen == Screen::CalMeasure) {
    if (next == Button::Short && calibrator.runs() && !calibrator.inRun()) {
      calEntry = roundf(toDisplayUnits(calibrator.measuredMph()) * 10.0f) / 10.0f;
      screen = Screen::CalEnter;
    } else if (prev == Button::Short && calibrator.runs()) {
      calibrator.undoLastRun();
      snprintf(calStatus, sizeof calStatus, "last run removed");
    } else {
      return;
    }
  } else {                                               // CalEnter: adjust the GPS speed
    float step = 0.0f;
    if (prev == Button::Short) step = -0.1f;
    else if (next == Button::Short) step = 0.1f;
    else if (prev == Button::Long || prev == Button::Repeat) step = -1.0f;
    else if (next == Button::Long || next == Button::Repeat) step = 1.0f;
    if (step == 0.0f) return;
    calEntry = roundf((calEntry + step) * 10.0f) / 10.0f;
    if (calEntry < 5.0f) calEntry = 5.0f;
    if (calEntry > 150.0f) calEntry = 150.0f;
  }
  render();
}

// Both buttons held kChordMs: enter calibration, or leave it (saving if a speed was entered).
static void onChord() {
  if (!inCalibration()) { enterCalibration(); return; }
  if (screen == Screen::CalMeasure) { leaveCalibration("CAL CANCELLED"); return; }
  float f;
  if (!calibrator.factorFor(fromDisplayUnits(calEntry), f)) {
    Serial.printf("CAL: %.1f %s gives factor %.4f, outside %.2f-%.2f. Check the GPS speed.\n", calEntry,
                  unitName(), (double)(fromDisplayUnits(calEntry) / calibrator.rawMph()),
                  (double)radar::Calibrator::kMinFactor, (double)radar::Calibrator::kMaxFactor);
    toast("CHECK SPEED");
    screen = Screen::CalEnter;                    // stay, so it can be corrected
    return;
  }
  saveCalibration(f);
  Serial.printf("CAL SAVED: factor %.4f (was %.4f)\n", (double)f, (double)cfg.calibration);
  cfg.calibration = f;
  char msg[20];
  snprintf(msg, sizeof msg, "SAVED x%.4f", (double)f);
  leaveCalibration(msg);
}

static void handleButtons() {
  const uint32_t now = millis();
  Button::Event prev = btnPrev.poll(now), next = btnNext.poll(now);

  // Both held: suppress their own events and wait for the 2 s chord.
  static bool chordFired = false;
  if (btnPrev.down && btnNext.down) {
    btnPrev.chorded = btnNext.chorded = true;
    if (armed) { armed = false; armEndMs = now; render(); }   // not a trigger pull after all
    const uint32_t since = btnPrev.pressedMs > btnNext.pressedMs ? btnPrev.pressedMs : btnNext.pressedMs;
    if (!chordFired && now - since >= kChordMs) { chordFired = true; lastButtonMs = now; onChord(); }
    return;
  }
  if (!btnPrev.down && !btnNext.down) chordFired = false;

  // TRIGGER mode: on the live screen the right button is the trigger. Armed from the
  // moment it goes down; its own tap / hold events are swallowed.
  if (triggerMode && !inCalibration()) {
    if (btnNext.down && btnNext.pressedMs == now && !btnPrev.down && screen == Screen::Live) {
      nextIsTrigger = armed = true;
      armStartMs = now;
      ++holdCount;
      toastUntil = 0;
      lastButtonMs = now;
      render();
    }
    if (nextIsTrigger) {
      if (!btnNext.down) {
        nextIsTrigger = false;
        if (armed) { armed = false; armEndMs = now + kTriggerGraceMs; render(); }
      }
      next = Button::None;
    }
  }

  if (prev == Button::None && next == Button::None) {
    if (toastUntil && (int32_t)(now - toastUntil) >= 0) { toastUntil = 0; render(); }
    if ((screen == Screen::Browse || screen == Screen::Summary) && now - lastButtonMs > kBrowseTimeoutMs) {
      screen = Screen::Live;
      render();
    }
    return;
  }
  lastButtonMs = now;
  if (inCalibration()) { toastUntil = 0; calibrationButtons(prev, next); return; }
  if (prev == Button::VeryLong) { setTriggerMode(!triggerMode); return; }
  if (prev == Button::Repeat || next == Button::Repeat || next == Button::VeryLong) return;
  toastUntil = 0;
  if (history.empty()) { toast("NO PITCHES"); return; }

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
// list | csv | clear | cal | cal reset | cal <factor>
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
    else if (!strcmp(line, "log")) printLog();
    else if (!strcmp(line, "log clear")) { clearLog(); Serial.println("Field log cleared."); }
    else if (!strcmp(line, "clear")) { history.clear(); screen = Screen::Live; render(); Serial.println("History cleared."); }
    else if (!strcmp(line, "cal")) Serial.printf("Calibration factor %.4f\n", (double)cfg.calibration);
    else if (!strcmp(line, "mode")) Serial.printf("Mode: %s\n", triggerMode ? "TRIGGER" : "AUTO");
    else if (!strcmp(line, "mode auto")) setTriggerMode(false);
    else if (!strcmp(line, "mode trigger")) setTriggerMode(true);
#if BATTERY
    else if (!strcmp(line, "bat")) Serial.printf("Battery %.2f V (%d%%)\n", (double)batVolts, batPct);
#else
    else if (!strcmp(line, "bat")) Serial.println("No battery option (BATTERY 0)");
#endif
    else if (!strcmp(line, "cal reset")) {
      saveCalibration(1.0f); applyCalibration(1.0f); Serial.println("Calibration reset to 1.0000");
    } else if (!strncmp(line, "cal ", 4)) {
      const float f = (float)atof(line + 4);
      if (radar::Calibrator::plausible(f)) {
        saveCalibration(f); applyCalibration(f); Serial.printf("Calibration set to %.4f\n", (double)f);
      } else {
        Serial.printf("Refused: %.4f is outside %.2f-%.2f\n", (double)f,
                      (double)radar::Calibrator::kMinFactor, (double)radar::Calibrator::kMaxFactor);
      }
    } else if (line[0]) Serial.println("Commands: list, csv, clear, log, log clear, cal, cal reset, cal <factor>, mode, mode auto, mode trigger, bat");
  }
}

// ---------------- Battery level updates ----------------
#if BATTERY
static void batteryUpdate() {
  static uint32_t seen = 0;
  const uint32_t n = batReads;
  if (n == seen) return;
  seen = n;
  const float v = batRaw / 4095.0f * 3.3f * kBatDivider * kBatCal;
  batVolts = batVolts == 0.0f ? v : batVolts + 0.3f * (v - batVolts);
  const int pct = percentFromVolts(batVolts) / 5 * 5;
  if (batVolts < 3.45f && !lowWarned) {
    lowWarned = true;
    Serial.printf("LOW BATTERY: %.2f V\n", (double)batVolts);
    if (!inCalibration()) toast("LOW BATTERY");
  }
  if (batVolts > 3.70f) lowWarned = false;     // charged again
  if (pct != batPct) {
    batPct = pct;
    if (toastUntil == 0 && (screen == Screen::Live || screen == Screen::Summary)) render();
  }
}
#endif

// ---------------------------------------------------------------------------
void setup() {
  Serial.begin(115200);
  pinMode(kAdcPin, INPUT_DISABLE);   // Teensy 4 pad keeper glitches near mid-rail, right where the signal idles
#if BATTERY
  pinMode(kBatPin, INPUT_DISABLE);
#endif
  analogReadResolution(12);
  analogReadAveraging(1);

  // Tweak detection here rather than in the header.
  cfg.minMph = 20.0f;
  cfg.maxMph = 130.0f;
  cfg.snrDb = 11.0f;           // 11 for range; minHits 5 (doppler_dsp.h) keeps out the blips that
                               // made ghosts here. Raise to 13 if you still see them.
  cfg.cosineAngleDeg = 0.0f;   // set if you can't get in line with the ball
  cfg.calibration = loadCalibration();
  triggerMode = loadTriggerMode();
  loadLog();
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
  Serial.printf("RadarGun ready. Calibration factor %.4f. Mode %s. Type list, csv, log, cal or mode.\n",
                (double)cfg.calibration, triggerMode ? "TRIGGER" : "AUTO");

  sampler.priority(32);                          // keep sample timing steady
  sampler.begin(sampleIsr, 1e6f / radar::kFs);   // 40 us
}

void loop() {
  handleButtons();
  handleSerial();
#if BATTERY
  batteryUpdate();
#endif

  // Save a waiting field-log entry while nothing is being tracked. The flash write
  // can stop sampling for a moment, so the next frame starts after it.
  if (logPendCount > 0 && !tracker.active() && !armed && !inCalibration()) {
    flushLogOne();
    noInterrupts();
    const uint32_t w = writeCount;
    interrupts();
    nextEnd = w + radar::kN;
    return;
  }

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
    if (history.empty() && screen == Screen::Live && !toastUntil) render();
  }

#if PRINT_FRAMES
  if (d.valid) Serial.printf("  %.1f %s  %.1f dB\n", toDisplayUnits(d.mph), unitName(), d.snrDb);
#endif

  if (inCalibration()) { calibrationFrame(d); return; }
  radar::Pitch p;
  if (tracker.update(d, p)) onPitch(p);
  if (tracker.takeNearMiss(p)) {
    Serial.printf("near miss %.1f %s (%d frames, best SNR %.1f dB)\n", toDisplayUnits(p.mph), unitName(),
                  p.hits, p.snrDb);
    logEvent('N', p);
  }
}
