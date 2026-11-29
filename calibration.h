// calibration.h — car-test calibration (portable C++, tested on a PC).
//
// Feed it one Detection per frame while a car drives past at a steady speed.
// Each pass ("run") ends when the car has been out of sight for kGapFrames.
//
// Near the gun the car is seen at an angle and reads low by the cosine. Rather
// than guess which readings are "far enough", each run is fitted to the exact
// drive-by curve for a car at constant speed V passing the gun at offset d:
//
//     reading(t) = V * |t - t0| / sqrt((t - t0)^2 + tau^2),   tau = d / V
//
// The fit recovers V (and the offset) whether the gun saw the car from 15 m or
// 80 m away. Readings right beside the gun, where the Doppler changes too fast
// for one FFT frame, are left out of the fit.
//
// Stray noise readings are thrown out before they reach the fit. A car's reading
// changes smoothly from frame to frame and noise doesn't, so readings are grouped
// into stretches (gaps of at most kStretchGap missed frames, each reading within
// kJumpMph of the one before). A stretch counts as the car once it has kStartFrames
// readings:
//   - a lone stray never starts a run (and never shows as a "too short" run);
//   - strays can't join or drag the car's stretch, and don't keep a finished pass
//     open; they're dropped when the run ends;
//   - a stray that lands right on the car's stretch is caught by onCurve();
//   - the top speed that sets up the fit must be confirmed by kTopConfirm readings.
#pragma once
#include <math.h>
#include <stdint.h>
#include "doppler_dsp.h"

namespace radar {

class Calibrator {
 public:
  enum Result { None, RunAccepted, RunTooShort, RunUnsteady };

  static constexpr int   kGapFrames  = 50;     // ~0.5 s with no target ends a run
  static constexpr int   kMinFrames  = 60;     // shorter runs are rejected
  static constexpr int   kMaxFrames  = 3000;   // ~30 s; later frames are ignored
  static constexpr int   kMaxRuns    = 10;
  static constexpr int   kFitPoints  = 600;    // long runs are thinned to this for the fit
  static constexpr float kMaxSpread  = 0.5f;   // mph, rms misfit of the drive-by curve
  static constexpr float kMaxOffsetM = 6.0f;   // gun-to-car-path distance allowed in the fit
  static constexpr float kMinFactor  = 0.97f;  // plausible range for a CDM324 + GPS
  static constexpr float kMaxFactor  = 1.03f;
  static constexpr int   kStartFrames = 5;     // readings a stretch needs to count as the car
  static constexpr int   kStretchGap = 5;      // missed frames allowed inside a stretch
  static constexpr float kJumpMph    = 10.0f;  // change allowed from one reading to the next (a car
                                               //   pulling away right beside the gun climbs ~7 mph a frame)
  static constexpr int   kTopConfirm = 5;      // the fit's top speed is the 5th-highest reading
  static constexpr float kStrayMph   = 2.0f;   // max distance from the 5-point median

  // currentFactor: the calibration the estimator is applying while measuring.
  void begin(float currentFactor) { factor_ = currentFactor; runs_ = 0; clearRun(); }

  Result feed(const Detection& d) {
    if (n_ > 0) ++frame_;                    // frames since the first stored reading
    if (started_) ++quiet_;                  // frames since the car's stretch last grew
    if (d.valid) take(d.mph);
    if (!started_) {
      // No car yet: once a would-be stretch has gone quiet, it was strays. Forget it.
      if (n_ > 0 && frame_ - candFrame_ > (uint32_t)kStretchGap) clearRun();
      return None;
    }
    if (quiet_ <= kGapFrames) return None;
    const Result r = finishRun();
    clearRun();
    return r;
  }

  bool  inRun() const { return started_; }
  float runningMph() const {
    float s = 0.0f;
    int c = 0;
    for (int i = 0; i < n_; ++i) if (tag_[i] == kCar) { s += speeds_[i]; ++c; }
    return c ? s / c : 0.0f;
  }
  int   runs() const { return runs_; }

  // Last finished run, as measured (with the current factor applied).
  float lastRunMph() const { return lastMph_; }
  float lastSpread() const { return lastSpread_; }
  int   lastFrames() const { return lastFrames_; }
  float lastOffsetM() const { return lastOffset_; }   // fitted gun-to-path distance

  // Average of accepted runs, with the current factor applied / without it.
  float measuredMph() const { return rawMph() * factor_; }
  float rawMph() const {
    if (!runs_) return 0.0f;
    float s = 0.0f;
    for (int i = 0; i < runs_; ++i) s += rawRuns_[i];
    return s / runs_;
  }

  void undoLastRun() { if (runs_) --runs_; }

  // New calibration factor if the true (GPS) speed is trueMph.
  // Returns false when there are no runs or the result is implausible.
  bool factorFor(float trueMph, float& out) const {
    if (!runs_ || trueMph <= 0.0f) return false;
    out = trueMph / rawMph();
    return out >= kMinFactor && out <= kMaxFactor;
  }

  static bool plausible(float f) { return f >= kMinFactor && f <= kMaxFactor; }

 private:
  enum : uint8_t { kDropped = 0, kCar = 1, kMaybe = 2 };

  static bool follows(float mph, float last, uint32_t frame, uint32_t lastFrame) {
    return frame - lastFrame <= (uint32_t)kStretchGap + 1 && fabsf(mph - last) <= kJumpMph;
  }

  // One valid reading: extend the car's stretch, extend the would-be stretch (and
  // promote it to the car once it's long enough), or start a new would-be stretch.
  void take(float mph) {
    if (started_ && follows(mph, carMph_, frame_, carFrame_)) {
      store(mph, kCar);
      carMph_ = mph; carFrame_ = frame_; quiet_ = 0;
      return;
    }
    if (candCount_ > 0 && follows(mph, candMph_, frame_, candFrame_)) {
      store(mph, kMaybe);
      candMph_ = mph; candFrame_ = frame_;
      if (++candCount_ >= kStartFrames) {     // it's the car (first sighting, or after a gap)
        for (int i = candStart_; i < n_; ++i) if (tag_[i] == kMaybe) tag_[i] = kCar;
        started_ = true;
        carMph_ = mph; carFrame_ = frame_; quiet_ = 0;
        candCount_ = 0;
      }
      return;
    }
    // Starts a new would-be stretch; any old one was strays.
    if (!started_) clearRun();
    else for (int i = candStart_; i < n_; ++i) if (tag_[i] == kMaybe) tag_[i] = kDropped;
    candStart_ = n_;
    candCount_ = 1;
    candMph_ = mph; candFrame_ = frame_;
    store(mph, kMaybe);
  }

  void store(float mph, uint8_t tag) {
    if (n_ >= kMaxFrames) return;
    speeds_[n_] = mph;
    times_[n_] = frame_ * (kFrameMs / 1000.0f);
    tag_[n_] = tag;
    ++n_;
  }

  // Median of 5 readings around i (the window is moved inward at the run's ends).
  float median5(int i) const {
    int a = i - 2;
    if (a > n_ - 5) a = n_ - 5;
    if (a < 0) a = 0;
    float w[5];
    int c = 0;
    for (int j = a; j < a + 5 && j < n_; ++j) {
      float v = speeds_[j];
      int k = c++;
      while (k > 0 && w[k - 1] > v) { w[k] = w[k - 1]; --k; }
      w[k] = v;
    }
    return w[c / 2];
  }

  // Is reading i on the car's curve? Yes if it matches the median of its 5-reading
  // neighbourhood (a level stretch), or lies on a straight line through its
  // neighbours (a steep stretch, such as a car pulling away right beside the gun).
  bool onCurve(int i) const {
    if (fabsf(speeds_[i] - median5(i)) <= kStrayMph) return true;
    if (n_ < 3) return false;
    float line;
    if (i == 0) line = 2.0f * speeds_[1] - speeds_[2];
    else if (i == n_ - 1) line = 2.0f * speeds_[n_ - 2] - speeds_[n_ - 3];
    else line = 0.5f * (speeds_[i - 1] + speeds_[i + 1]);
    return fabsf(speeds_[i] - line) <= kStrayMph;
  }

  float mean(int a, int b) const {
    float s = 0.0f;
    for (int i = a; i < b; ++i) s += speeds_[i];
    return s / (b - a);
  }

  // For a given t0 and tau, the best V is linear: V = sum(s*g) / sum(g*g).
  // Returns the sum of squared misfits; points with use_[i] == 0 are skipped.
  float misfit(float t0, float tau, float& V) const {
    float sg = 0.0f, gg = 0.0f;
    for (int i = 0; i < n_; ++i) {
      if (!use_[i]) continue;
      const float dt = fabsf(times_[i] - t0);
      const float g = dt / sqrtf(dt * dt + tau * tau + 1e-12f);
      sg += speeds_[i] * g;
      gg += g * g;
    }
    V = gg > 0.0f ? sg / gg : 0.0f;
    float e = 0.0f;
    for (int i = 0; i < n_; ++i) {
      if (!use_[i]) continue;
      const float dt = fabsf(times_[i] - t0);
      const float r = speeds_[i] - V * dt / sqrtf(dt * dt + tau * tau + 1e-12f);
      e += r * r;
    }
    return e;
  }

  // Coarse-to-fine grid search over (t0, tau). Cheap enough to run once per pass.
  void fitCurve(float& V, float& t0, float& tau, float tauMax) const {
    float c0 = 0.5f * (times_[0] + times_[n_ - 1]), w0 = 0.5f * (times_[n_ - 1] - times_[0]) + 2.0f;
    float c1 = 0.5f * tauMax, w1 = 0.5f * tauMax;
    float bestE = 1e30f;
    t0 = c0; tau = 0.0f; V = 0.0f;
    for (int level = 0; level < 5; ++level) {
      for (int i = 0; i <= 24; ++i) {
        const float a = c0 - w0 + 2.0f * w0 * i / 24;
        for (int j = 0; j <= 16; ++j) {
          float b = c1 - w1 + 2.0f * w1 * j / 16;
          if (b < 0.0f) b = 0.0f;
          if (b > tauMax) b = tauMax;
          float v;
          const float e = misfit(a, b, v);
          if (e < bestE) { bestE = e; t0 = a; tau = b; V = v; }
        }
      }
      c0 = t0; c1 = tau; w0 *= 0.2f; w1 *= 0.2f;
    }
  }

  Result finishRun() {
    lastOffset_ = 0.0f;
    lastMph_ = runningMph();
    {                                         // keep only the car's readings
      int m = 0;
      for (int i = 0; i < n_; ++i)
        if (tag_[i] == kCar) { speeds_[m] = speeds_[i]; times_[m] = times_[i]; ++m; }
      n_ = m;
    }
    lastFrames_ = n_;
    if (n_ < kMinFrames) { lastSpread_ = 0.0f; return RunTooShort; }

    // Drop a stray that landed right on the car's stretch: a car's reading follows a
    // smooth curve, a lone stray doesn't (see onCurve).
    for (int i = 0; i < n_; ++i) use_[i] = onCurve(i);
    {
      int m = 0;
      for (int i = 0; i < n_; ++i)
        if (use_[i]) { speeds_[m] = speeds_[i]; times_[m] = times_[i]; ++m; }
      n_ = m;
    }
    if (n_ < kMinFrames) { lastMph_ = runningMph(); lastSpread_ = 0.0f; return RunTooShort; }

    // Thin long runs to ~kFitPoints so the fit stays well under a second on the Teensy.
    if (n_ > kFitPoints) {
      const int stride = (n_ + kFitPoints - 1) / kFitPoints;
      int m = 0;
      for (int i = 0; i < n_; i += stride, ++m) { speeds_[m] = speeds_[i]; times_[m] = times_[i]; }
      n_ = m;
    }

    // Leave out readings far below the plateau (right beside the gun). The top is
    // the kTopConfirm-th highest reading, so one high stray can't set it.
    float best[kTopConfirm] = {0};            // highest first
    for (int i = 0; i < n_; ++i) {
      float v = speeds_[i];
      for (int k = 0; k < kTopConfirm; ++k)
        if (v > best[k]) { const float t = best[k]; best[k] = v; v = t; }
    }
    const float top = best[kTopConfirm - 1];
    int kept = 0;
    for (int i = 0; i < n_; ++i) { use_[i] = speeds_[i] > 0.5f * top; kept += use_[i]; }
    const float tauMax = kMaxOffsetM / (top * 0.44704f);

    float V, t0, tau;
    fitCurve(V, t0, tau, tauMax);
    // Second pass: drop the steep part of the curve (|cos| < 0.9, where one FFT
    // frame smears the changing Doppler) and gross outliers, then refit.
    float e = 0.0f;
    for (int pass = 0; pass < 2; ++pass) {
      float sse = misfit(t0, tau, V);
      const float rms = sqrtf(sse / (kept > 0 ? kept : 1));
      kept = 0;
      for (int i = 0; i < n_; ++i) {
        const float dt = fabsf(times_[i] - t0);
        const float g = dt / sqrtf(dt * dt + tau * tau + 1e-12f);
        use_[i] = g > 0.9f && fabsf(speeds_[i] - V * g) < fmaxf(3.0f * rms, 0.3f);
        kept += use_[i];
      }
      if (kept < kMinFrames / 2) { lastMph_ = V; lastSpread_ = 0.0f; return RunTooShort; }
      fitCurve(V, t0, tau, tauMax);
      e = misfit(t0, tau, V);
    }
    lastMph_ = V;
    lastSpread_ = sqrtf(e / kept);
    lastOffset_ = tau * V * 0.44704f;
    if (lastSpread_ > kMaxSpread) return RunUnsteady;
    if (runs_ == kMaxRuns) {                          // keep the newest kMaxRuns
      for (int i = 1; i < kMaxRuns; ++i) rawRuns_[i - 1] = rawRuns_[i];
      --runs_;
    }
    rawRuns_[runs_++] = lastMph_ / factor_;
    return RunAccepted;
  }
  void clearRun() { n_ = 0; quiet_ = 0; frame_ = 0; started_ = false; candCount_ = 0; candStart_ = 0; }

  float speeds_[kMaxFrames];
  float times_[kMaxFrames];
  uint8_t use_[kMaxFrames];
  uint8_t tag_[kMaxFrames];   // kCar, kMaybe or kDropped
  float rawRuns_[kMaxRuns];
  int n_ = 0, quiet_ = 0, runs_ = 0, lastFrames_ = 0, candCount_ = 0, candStart_ = 0;
  bool started_ = false;
  float carMph_ = 0.0f, candMph_ = 0.0f;
  uint32_t frame_ = 0, carFrame_ = 0, candFrame_ = 0;
  float factor_ = 1.0f, lastMph_ = 0.0f, lastSpread_ = 0.0f, lastOffset_ = 0.0f;
};

}  // namespace radar
