// radar_gun.ino — DIY baseball radar gun
// Teensy 4.0 + CDM324 (or IPM-165) 24 GHz Doppler module + 2-stage op-amp on A0.
// See README.md for the circuit.
//
// Sampling: IntervalTimer ISR at 25 kHz writes 12-bit ADC values into a ring
// buffer. The main loop pulls a 1024-sample frame every 256 new samples and runs
// it through radar::SpeedEstimator (FFT) and radar::PitchTracker.
//
// Libraries (only if USE_OLED): Adafruit_SSD1306, Adafruit_GFX.

#include "doppler_dsp.h"

// ---------------- Options ----------------
#define USE_OLED      1   // 128x64 SSD1306 I2C display (SDA 18, SCL 19, addr 0x3C)
#define SHOW_KMH      0   // 1 = display km/h instead of mph
#define PRINT_FRAMES  0   // 1 = print every frame detection (for tuning gain/threshold)
#define PRINT_LEVELS  0   // 1 = print ADC min/max/mean once a second (check bias & clipping)
#define CAL_MODE      0   // 1 = calibration: show the average speed of a steady target (car test)

// Calibration: true speed / speed shown in CAL_MODE with this set to 1.0. See README.
#define CALIBRATION   1.000f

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

static float toDisplayUnits(float mph) { return SHOW_KMH ? mph * 1.609344f : mph; }
static const char* unitName() { return SHOW_KMH ? "km/h" : "mph"; }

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

[[maybe_unused]] static void showPitch(const radar::Pitch& p) {
  const float v = toDisplayUnits(p.mph);
  Serial.printf("PITCH %.1f %s   (%d frames, %.0f ms, best SNR %.1f dB, overruns %lu)\n",
                v, unitName(), p.hits, p.durationMs, p.snrDb, (unsigned long)overruns);
#if USE_OLED
  char buf[8];
  snprintf(buf, sizeof buf, "%.1f", v);
  oled.clearDisplay();
  oled.setTextColor(SSD1306_WHITE);
  oled.setTextSize(4);                          // 24 px per char
  int16_t x = (128 - (int16_t)strlen(buf) * 24) / 2;
  oled.setCursor(x < 0 ? 0 : x, 8);
  oled.print(buf);
  oled.setTextSize(1);
  oled.setCursor(0, 54);
  oled.printf("%s  SNR %.0fdB", unitName(), p.snrDb);
  oled.display();
#endif
}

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
    showMessage("READY");
  }

#if PRINT_FRAMES
  if (d.valid) Serial.printf("  %.1f %s  %.1f dB\n", toDisplayUnits(d.mph), unitName(), d.snrDb);
#endif

#if CAL_MODE
  calibrationUpdate(d);
#else
  radar::Pitch p;
  if (tracker.update(d, p)) showPitch(p);
#endif
}
