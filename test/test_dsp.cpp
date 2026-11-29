// Host-side test for doppler_dsp.h: simulates the ADC stream from the amp
// (12-bit, mid-rail bias, Gaussian noise, optional fan interference) with a
// decelerating pitch, and runs it through the exact same estimator/tracker.
//
// Build:  g++ -O2 -std=c++17 test/test_dsp.cpp -o test_dsp && ./test_dsp
#include "../doppler_dsp.h"
#include "../calibration.h"
#include <chrono>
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
  float blipMs = 0, blipAmp = 0;       // short 45 mph tone 1 s in (a stray echo or electrical blip)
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
  double ph = 0, fanPh = 0, blipPh = 0;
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
    if (s.blipMs > 0 && t >= 1.0 && t < 1.0 + s.blipMs / 1000.0) {
      blipPh += 2 * M_PI * 45.0 * kHzPerMph / kFs;
      x += s.blipAmp * sin(blipPh);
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
    Config cfg;
    cfg.snrDb = 10;   // below any sensible setting, to stress the frame-count rule
    size_t n = 0;
    for (unsigned seed = 1; seed <= 5; ++seed) {
      Scenario s;
      s.pitch = false;
      s.quietBeforeS = 120;
      s.quietAfterS = 0;
      s.seed = 100 + seed;
      n += run(s, cfg).size();
    }
    printf("  600 s noise only at snrDb 10: %zu false pitches\n", n);
    check(n == 0, "no false pitches on noise even at snrDb 10");
  }
  {
    Config cfg;
    cfg.snrDb = 11;
    int n = 0;
    for (unsigned seed = 1; seed <= 20; ++seed) {
      Scenario s;
      s.pitch = false;
      s.quietBeforeS = 2;
      s.quietAfterS = 0;
      s.blipMs = 20;
      s.blipAmp = 10;
      s.seed = seed;
      n += (int)run(s, cfg).size();
    }
    printf("  strong 20 ms blip at snrDb 11, 20 trials: %d false pitches\n", n);
    check(n == 0, "short blips are not reported as pitches");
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
    // Car test: 35 mph steady tone for 8 s with the calibration-mode settings.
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

  for (float calSnr : {13.0f, 11.0f}) {
  printf("\nCar-test calibration at %.0f dB (drive-by, 1.5 m off the beam line, module carrier +0.4%%):\n", calSnr);
  {
    // x = car position along the road (gun at x=0, offset 1.5 m). Radial speed = v*|x|/r.
    // Echo amplitude falls as 1/r^2; clipped at the ADC rails.
    auto driveBy = [calSnr](double mph, double x0, double x1, double wobbleMph, unsigned seed,
                      Calibrator& cal, int& accepted, int& rejected, double offset = 1.5,
                      double ampK = 6000.0) {
      Config cfg;
      cfg.maxEventMs = 600000.0f;   // what the gun uses in calibration
      cfg.minMph = 10.0f;
      cfg.noiseAlpha = 0.002f;
      cfg.snrDb = calSnr;
      static SpeedEstimator est;
      est.begin(cfg);
      std::mt19937 rng(seed);
      std::normal_distribution<float> g(0.0f, 1.0f);
      const double carrierErr = 1.004;
      const double v0 = mph * 0.44704;
      const double tDrive = (x1 - x0) / v0;
      const int total = (int)((1.0 + tDrive + 1.5) * kFs);
      std::vector<float> buf(total);
      double ph = 0, x = x0;
      for (int i = 0; i < total; ++i) {
        const double t = i / kFs - 1.0;
        double sig = 0;
        if (t >= 0 && t < tDrive) {
          const double v = (mph + wobbleMph * sin(2 * M_PI * t / 1.0)) * 0.44704;
          x += v / kFs;
          const double r = sqrt(x * x + offset * offset);
          const double fd = 2.0 * 24.125e9 * carrierErr * v * fabs(x) / r / 299792458.0;
          ph += 2 * M_PI * fd / kFs;
          sig = fmin(1500.0, ampK / (r * r)) * sin(ph);
        }
        buf[i] = fminf(4095.f, fmaxf(0.f, roundf(2048.0f + (float)sig + 8 * g(rng))));
      }
      for (int end = kN; end <= total; end += kHop) {
        auto res = cal.feed(est.process(&buf[end - kN]));
        if (res == Calibrator::RunAccepted) ++accepted;
        else if (res != Calibrator::None) {
          ++rejected;
          printf("    (run rejected: %s, %d frames, spread %.2f)\n",
                 res == Calibrator::RunTooShort ? "too short" : "unsteady", cal.lastFrames(), cal.lastSpread());
        }
      }
    };
    static Calibrator cal;
    cal.begin(1.0f);
    int ok = 0, bad = 0;
    driveBy(35, -80, 80, 0, 11, cal, ok, bad);    // approach and pass
    printf("  pass-by run: %d accepted, %.3f mph measured (misfit %.3f, %d frames, offset %.2f m)\n",
           ok, cal.lastRunMph(), cal.lastSpread(), cal.lastFrames(), cal.lastOffsetM());
    driveBy(35, 0, 80, 0, 12, cal, ok, bad);      // start beside the gun, drive away
    driveBy(35, -80, 0, 0, 13, cal, ok, bad);     // drive toward it and stop
    printf("  3 runs: %d accepted, %d rejected, average %.3f mph (true 35 x 1.004 = %.3f)\n",
           ok, bad, cal.measuredMph(), 35 * 1.004);
    float f = 0;
    const bool plausible = cal.factorFor(35.0f, f);
    printf("  factor for GPS 35.0: %.5f (ideal %.5f)\n", f, 1 / 1.004);
    check(ok == 3 && bad == 0, "three steady drive-bys accepted");
    check(plausible && fabsf(f - 1 / 1.004f) < 0.001f, "factor within 0.1% of the true carrier error");
    check(!cal.factorFor(30.0f, f) && !cal.factorFor(40.0f, f), "implausible GPS entries (wrong by >3%) refused");

    for (double off : {0.5, 3.0, 5.0}) {   // instructions say: within 3 m
      for (double v : {25.0, 45.0}) {
        static Calibrator c;
        c.begin(1.0f);
        int a = 0, r = 0;
        driveBy(v, 0, 80, 0, 20 + (unsigned)(off * 10 + v), c, a, r, off);   // drive away only
        float fv = 0;
        const bool okf = c.factorFor((float)v, fv);
        char msg[96];
        snprintf(msg, sizeof msg, "drive-away, %.1f m offset, %.0f mph: factor %.5f (fit offset %.2f m)",
                 off, v, fv, c.lastOffsetM());
        if (off <= 3.0) check(a == 1 && okf && fabsf(fv - 1 / 1.004f) < 0.001f, msg);
        else printf("  [info] %s\n", msg);
      }
    }

    {
      static Calibrator c;            // long run: car seen for ~30 s (thinned before fitting)
      c.begin(1.0f);
      int a = 0, r = 0;
      const auto t0 = std::chrono::steady_clock::now();
      driveBy(20, -400, 400, 0, 31, c, a, r, 1.5, 6.0e5);   // seen out to ~170 m
      (void)t0;
      float fv = 0;
      c.factorFor(20.0f, fv);
      char msg[96];
      snprintf(msg, sizeof msg, "very long run (%d readings): factor %.5f", c.lastFrames(), fv);
      check(a == 1 && fabsf(fv - 1 / 1.004f) < 0.001f, msg);
    }

    static Calibrator cal2;
    cal2.begin(1.0f);
    ok = bad = 0;
    driveBy(35, -80, 80, 1.5, 14, cal2, ok, bad);   // speed wobbling +/-1.5 mph
    printf("  wobbling speed: %d accepted, %d rejected (spread %.2f mph)\n", ok, bad, cal2.lastSpread());
    check(ok == 0 && bad == 1, "unsteady run rejected");
  }
  }

  printf("\nCalibration with stray readings mixed in:\n");
  {
    // A drive-by as frame detections (35 mph x 1.004, 1.5 m offset, seen out to ~40 m
    // each side), with random strays before, during and after it.
    auto feedRun = [](Calibrator& c, int strays, unsigned seed, int& accepted, int& rejected, bool& flicker) {
      std::mt19937 rng(seed);
      std::uniform_real_distribution<float> any(10.0f, 130.0f);
      std::uniform_int_distribution<int> pick(0, 999);
      const double V = 35 * 1.004, tau = 1.5 / (V * 0.44704), t0 = 2.5;
      const int frames = (int)(5.0 / (kFrameMs / 1000.0)) + 120;
      for (int k = 0; k < frames; ++k) {
        const double t = k * kFrameMs / 1000.0, dt = fabs(t - t0);
        Detection d;
        if (t > 0.6 && t < 4.4) {
          const double sp = V * dt / sqrt(dt * dt + tau * tau);
          d.valid = sp > 10.0;
          d.mph = (float)sp;
        }
        if (pick(rng) < strays) { d.valid = true; d.mph = any(rng); }   // stray replaces this frame
        if (t < 0.55 && d.valid && c.inRun()) flicker = true;           // strays alone must not start a run
        const auto r = c.feed(d);
        if (r == Calibrator::RunAccepted) ++accepted;
        else if (r != Calibrator::None) ++rejected;
      }
    };
    static Calibrator clean;
    clean.begin(1.0f);
    int a0 = 0, r0 = 0; bool fl0 = false;
    feedRun(clean, 0, 1, a0, r0, fl0);
    float fClean = 0;
    clean.factorFor(35.0f, fClean);
    printf("  no strays: %d accepted, factor %.5f\n", a0, fClean);
    for (int strays : {20, 50, 100}) {        // per 1000 frames
      int a = 0, r = 0, worst = 0; bool fl = false; float worstErr = 0;
      for (unsigned seed = 1; seed <= 20; ++seed) {
        static Calibrator c;
        c.begin(1.0f);
        int ai = 0, ri = 0;
        feedRun(c, strays, 100 + seed, ai, ri, fl);
        a += ai; r += ri;
        float f = 0;
        if (ai == 1 && c.factorFor(35.0f, f)) worstErr = fmaxf(worstErr, fabsf(f - fClean) / fClean);
        else ++worst;
      }
      printf("  %3d strays per 1000 frames, 20 drive-bys: %d accepted, %d rejected, worst factor shift %.3f%%\n",
             strays, a, r, 100 * worstErr);
      char msg[96];
      snprintf(msg, sizeof msg, "%d strays/1000 frames: every drive-by accepted once, factor within 0.05%%", strays);
      check(a == 20 && r == 0 && worst == 0 && worstErr < 0.0005f && !fl, msg);
    }
    {
      static Calibrator c;                    // strays only, no car: nothing at all happens
      c.begin(1.0f);
      std::mt19937 rng(9);
      std::uniform_real_distribution<float> any(10.0f, 130.0f);
      std::uniform_int_distribution<int> pick(0, 999);
      int results = 0; bool started = false;
      for (int k = 0; k < 6000; ++k) {        // ~1 minute
        Detection d;
        if (pick(rng) < 50) { d.valid = true; d.mph = any(rng); }
        if (c.feed(d) != Calibrator::None) ++results;
        started = started || c.inRun();
      }
      printf("  1 minute of strays alone: %d runs reported\n", results);
      check(results == 0 && !started, "strays alone never start a run or show \"too short\"");
    }
  }

  printf("\n%s\n", failures ? "SOME TESTS FAILED" : "All tests passed");
  return failures ? 1 : 0;
}
