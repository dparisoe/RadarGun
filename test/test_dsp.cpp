// Host-side test for doppler_dsp.h: simulates the ADC stream from the amp
// (12-bit, mid-rail bias, Gaussian noise, optional fan interference) with a
// decelerating pitch, and runs it through the exact same estimator/tracker.
//
// Build:  g++ -O2 -std=c++17 test/test_dsp.cpp -o test_dsp && ./test_dsp
#include "../doppler_dsp.h"
#include <cstdio>
#include <random>
#include <vector>

using namespace radar;

// Drag: dv/dt = -k v^2, with k fitted to a 90 mph pitch arriving at ~83 mph.
constexpr double kDrag = (1.0 / 83.0 - 1.0 / 90.0) / 0.42;   // per (mph * s)

static double flightTime(double mph) {      // ~55 ft from release to the mitt
  const double meters = 16.8;
  double t = 0, v = mph, x = 0, dt = 1e-4;
  while (x < meters) { x += v * 0.44704 * dt; v = mph / (1 + kDrag * mph * (t += dt)); }
  return t;
}

struct Scenario {
  float startMph = 90;
  float amp = 20;                     // tone amplitude, ADC counts
  float noise = 8;                    // noise sigma, ADC counts
  float fanAmp = 0;                   // steady interfering tone at 3 kHz
  float fanStartS = 0;
  float quietBeforeS = 1.0f, quietAfterS = 1.0f;
  bool pitch = true;
  unsigned seed = 1;
};

static std::vector<Pitch> run(const Scenario& s, const Config& cfg = Config()) {
  static SpeedEstimator est;   // large; keep off the stack
  PitchTracker trk;
  est.begin(cfg);
  trk.begin(cfg);

  std::mt19937 rng(s.seed);
  std::normal_distribution<float> gauss(0.0f, 1.0f);
  const double flight = flightTime(s.startMph);
  const int total = (int)((s.quietBeforeS + (s.pitch ? flight : 0) + s.quietAfterS) * kFs);
  std::vector<float> buf(total);
  double ph = 0, fanPh = 0;
  for (int i = 0; i < total; ++i) {
    const double t = i / kFs;
    double x = 0;
    const double tp = t - s.quietBeforeS;
    if (s.pitch && tp >= 0 && tp < flight) {
      const double mph = s.startMph / (1 + kDrag * s.startMph * tp);
      ph += 2 * M_PI * mph * kHzPerMph / kFs;
      x += s.amp * sin(ph);
    }
    if (s.fanAmp > 0 && t >= s.fanStartS) {
      fanPh += 2 * M_PI * 3000.0 / kFs;
      x += s.fanAmp * sin(fanPh);
    }
    float v = 2048.0f + (float)x + s.noise * gauss(rng);
    v = roundf(v);
    if (v < 0) v = 0;
    if (v > 4095) v = 4095;
    buf[i] = v;
  }

  std::vector<Pitch> out;
  for (int end = kN; end <= total; end += kHop) {
    Detection d = est.process(&buf[end - kN]);
    Pitch p;
    if (trk.update(d, p)) out.push_back(p);
  }
  return out;
}

int main() {
  int failures = 0;
  auto check = [&](bool ok, const char* what) {
    printf("  [%s] %s\n", ok ? "PASS" : "FAIL", what);
    if (!ok) ++failures;
  };

  printf("Hz per mph: %.3f\n\n", kHzPerMph);

  printf("Speed accuracy (amp 20, noise 8 counts):\n");
  for (float v : {22.f, 30.f, 40.f, 60.f, 75.f, 90.f, 100.f, 120.f}) {
    Scenario s;
    s.startMph = v;
    auto r = run(s);
    if (r.size() == 1)
      printf("  true %.1f -> read %.2f mph  (%d frames, %.0f ms, %.1f dB)\n",
             v, r[0].mph, r[0].hits, r[0].durationMs, r[0].snrDb);
    char msg[64];
    snprintf(msg, sizeof msg, "%.0f mph: one pitch within 0.5 mph", v);
    check(r.size() == 1 && fabsf(r[0].mph - v) < 0.5f, msg);
  }

  printf("\nSensitivity (90 mph, noise 8 counts, 20 trials each):\n");
  for (float amp : {6.f, 4.f, 3.f, 2.f, 1.5f}) {
    int found = 0, split = 0;
    float lo = 999, hi = 0;
    for (unsigned seed = 1; seed <= 20; ++seed) {
      Scenario s;
      s.amp = amp;
      s.seed = seed;
      auto r = run(s);
      if (!r.empty()) {
        ++found;
        if (r.size() > 1) ++split;
        float best = 0;
        for (auto& p : r) best = fmaxf(best, p.mph);
        lo = fminf(lo, best);
        hi = fmaxf(hi, best);
      }
    }
    printf("  amp %.1f counts (SNR %+.1f dB per sample): %2d/20 seen, reads %.1f-%.1f, split %d\n",
           amp, 20 * log10f(amp / 1.41421f / 8.0f), found, found ? lo : 0, found ? hi : 0, split);
  }

  printf("\nFalse alarms:\n");
  {
    Scenario s;
    s.pitch = false;
    s.quietBeforeS = 120;
    s.quietAfterS = 0;
    s.seed = 7;
    auto r = run(s);
    printf("  120 s noise only: %zu false pitches\n", r.size());
    check(r.empty(), "no false pitches on noise");
  }
  {
    Scenario s;
    s.pitch = false;
    s.quietBeforeS = 60;
    s.quietAfterS = 0;
    s.fanAmp = 40;
    s.fanStartS = 5;   // switches on after warmup
    auto r = run(s);
    printf("  60 s, strong fan switching on at 5 s: %zu false pitches\n", r.size());
    check(r.empty(), "fan switching on is not reported as a pitch");
  }
  {
    Scenario s;
    s.fanAmp = 40;
    s.fanStartS = 0;
    s.quietBeforeS = 3;
    auto r = run(s);
    if (r.size() == 1) printf("  pitch with fan running since power-on: read %.2f mph\n", r[0].mph);
    check(r.size() == 1 && fabsf(r[0].mph - 90.f) < 0.5f, "pitch read with fan running from start");
  }
  {
    Scenario s;
    s.fanAmp = 40;
    s.fanStartS = 2;
    s.quietBeforeS = 6;   // fan comes on 4 s before the pitch
    auto r = run(s);
    if (r.size() == 1) printf("  pitch 4 s after fan switched on: read %.2f mph\n", r[0].mph);
    check(r.size() == 1 && fabsf(r[0].mph - 90.f) < 0.5f, "pitch read after fan absorbed");
  }

  printf("\nCalibration:\n");
  {
    Config cfg;
    cfg.calibration = 0.99f;
    Scenario s;
    auto r = run(s, cfg);
    if (r.size() == 1) printf("  calibration 0.99, 90 mph pitch: read %.2f mph\n", r[0].mph);
    check(r.size() == 1 && fabsf(r[0].mph - 90.f * 0.99f) < 0.5f, "calibration factor scales readings");
  }
  {
    // Car test: 35 mph steady tone for 8 s with the CAL_MODE settings.
    Config cfg;
    cfg.maxEventMs = 600000.0f;
    cfg.minMph = 10.0f;
    static SpeedEstimator est;
    est.begin(cfg);
    std::mt19937 rng(3);
    std::normal_distribution<float> g(0.0f, 1.0f);
    const int total = (int)(10.0f * kFs);
    std::vector<float> buf(total);
    double ph = 0;
    for (int i = 0; i < total; ++i) {
      double x = 0;
      if (i > kFs) { ph += 2 * M_PI * 35.0 * kHzPerMph / kFs; x = 15 * sin(ph); }
      buf[i] = roundf(2048.0f + (float)x + 8 * g(rng));
    }
    int frames = 0, hits = 0;
    double sum = 0;
    for (int end = kN; end <= total; end += kHop) {
      Detection d = est.process(&buf[end - kN]);
      if (end > 1.5 * kFs) {
        ++frames;
        if (d.valid) { ++hits; sum += d.mph; }
      }
    }
    printf("  steady 35 mph car, 8.5 s: detected in %d/%d frames, average %.3f mph\n",
           hits, frames, hits ? sum / hits : 0.0);
    check(hits > 0.95 * frames && fabs(sum / hits - 35.0) < 0.05,
          "car test: steady target tracked the whole time, average within 0.05 mph");
  }

  printf("\n%s\n", failures ? "SOME TESTS FAILED" : "All tests passed");
  return failures ? 1 : 0;
}
