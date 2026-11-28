// doppler_dsp.h — DSP core for a 24 GHz CW Doppler baseball speed gun.
//
// Pure C++, no Arduino dependencies, so the same code runs on the Teensy and
// in the PC test harness (test/test_dsp.cpp).
//
// Pipeline per frame:
//   DC removal -> Hann window -> 1024-pt FFT -> power spectrum
//   -> compare each bin against its own learned noise floor
//   -> strongest bin above threshold -> Gaussian sub-bin interpolation -> mph
// PitchTracker then groups frame detections into a single pitch and reports
// the peak (release) speed.
#pragma once
#include <math.h>
#include <stdint.h>
#include <stdlib.h>

namespace radar {

constexpr float kPi = 3.14159265358979f;

// ---- Radar / sampling constants -------------------------------------------
constexpr float kF0Hz = 24.125e9f;                         // CDM324 / IPM-165 carrier
constexpr float kC = 299792458.0f;
constexpr float kHzPerMph = 2.0f * kF0Hz * 0.44704f / kC;  // ~71.95 Hz per mph

constexpr int   kN       = 1024;      // FFT length
constexpr int   kLog2N   = 10;
constexpr float kFs      = 25000.0f;  // sample rate (Nyquist 12.5 kHz ~ 174 mph)
constexpr int   kHop     = 256;       // 75% overlap -> new frame every 10.24 ms
constexpr float kFrameMs = 1000.0f * kHop / kFs;
// Bin width = 24.4 Hz = 0.34 mph; interpolation gets well under 0.1 mph.

struct Config {
  float minMph = 20.0f;           // ignore anything slower (people, arms, bats at rest)
  float maxMph = 130.0f;
  float snrDb = 13.0f;            // peak must beat that bin's noise floor by this much
  int   warmupFrames = 30;        // frames (~0.3 s) used to learn the initial noise floor
  float noiseAlpha = 0.05f;       // noise-floor learning rate (bins away from a target)
  int   guardBins = 4;            // bins either side of a target kept out of the noise floor
  int   minHits = 5;              // frame detections needed to call it a pitch. 5 (~50 ms)
                                  // rejects short blips that 3 let through at low snrDb;
                                  // any pitch the gun can see lasts far longer.
  int   nearHits = 3;             // shorter events with at least this many are near misses
                                  // (PitchTracker::takeNearMiss), for the field log
  float maxJumpMph = 6.0f;        // consecutive detections must agree within this
  float endGapMs = 250.0f;        // quiet time that closes a pitch
  float maxEventMs = 2500.0f;     // longer than this is not a pitch (car, fan, swing).
                                  // A 20 mph lob takes ~1.9 s, so don't go much lower.
  float cosineAngleDeg = 0.0f;    // angle between beam and ball path, if known
  float calibration = 1.0f;       // true speed / displayed speed, from the car test.
                                  // Corrects this module's actual carrier frequency.
};

struct Detection {
  bool  valid = false;
  float mph = 0.0f;
  float snrDb = 0.0f;
};

struct Pitch {
  float mph = 0.0f;
  int   hits = 0;
  float durationMs = 0.0f;
  float snrDb = 0.0f;   // best frame SNR, a rough signal-quality indicator
};

// ---------------------------------------------------------------------------
class SpeedEstimator {
 public:
  void begin(const Config& cfg) {
    cfg_ = cfg;
    for (int i = 0; i < kN; ++i)
      window_[i] = 0.5f - 0.5f * cosf(2.0f * kPi * i / kN);  // periodic Hann
    for (int i = 0; i < kN / 2; ++i) {
      twRe_[i] = cosf(-2.0f * kPi * i / kN);
      twIm_[i] = sinf(-2.0f * kPi * i / kN);
    }
    for (int i = 0; i < kN; ++i) {
      unsigned r = 0;
      for (int b = 0; b < kLog2N; ++b)
        if (i & (1 << b)) r |= 1u << (kLog2N - 1 - b);
      bitrev_[i] = (uint16_t)r;
    }
    loBin_ = (int)floorf(cfg.minMph * kHzPerMph * kN / kFs);
    hiBin_ = (int)ceilf(cfg.maxMph * kHzPerMph * kN / kFs);
    if (loBin_ < 2) loBin_ = 2;
    if (hiBin_ > kN / 2 - 2) hiBin_ = kN / 2 - 2;
    thresh_ = powf(10.0f, cfg.snrDb / 10.0f);
    scale_ = cfg.calibration / cosf(cfg.cosineAngleDeg * kPi / 180.0f);
    stuckLimit_ = (int)((cfg.maxEventMs + 200.0f) / kFrameMs);
    stuck_ = 0;
    anchor_ = -1;
    frames_ = 0;
    for (int k = 0; k < kN / 2; ++k) noise_[k] = 0.0f;
  }

  bool ready() const { return frames_ >= cfg_.warmupFrames; }

  // samples: kN raw ADC values, oldest first. DC offset is removed here.
  Detection process(const float* samples) {
    float mean = 0.0f;
    for (int i = 0; i < kN; ++i) mean += samples[i];
    mean /= kN;
    for (int i = 0; i < kN; ++i) {
      re_[bitrev_[i]] = (samples[i] - mean) * window_[i];
      im_[bitrev_[i]] = 0.0f;
    }
    fft();

    const int lo = loBin_ - 1, hi = hiBin_ + 1;
    for (int k = lo; k <= hi; ++k)
      pow_[k] = re_[k] * re_[k] + im_[k] * im_[k] + 1e-9f;

    Detection d;
    if (frames_ < cfg_.warmupFrames) {           // learn the starting noise floor
      for (int k = lo; k <= hi; ++k) noise_[k] += pow_[k] / cfg_.warmupFrames;
      ++frames_;
      return d;
    }

    int best = -1;
    float bestRatio = 0.0f;
    for (int k = loBin_; k <= hiBin_; ++k) {
      const float r = pow_[k] / noise_[k];
      if (r > bestRatio) { bestRatio = r; best = k; }
    }

    if (best > 0 && bestRatio >= thresh_) {
      // The bin that stands out most from its noise floor may sit beside the true
      // peak (when the floor has partly learned the tone). Step to the local power
      // maximum so the interpolation is centred on the peak.
      for (int step = 0; step < 3; ++step) {
        if (best + 1 <= hiBin_ && pow_[best + 1] > pow_[best]) ++best;
        else if (best - 1 >= loBin_ && pow_[best - 1] > pow_[best]) --best;
        else break;
      }
      // Gaussian (log-parabolic) interpolation: very accurate with a Hann window.
      const float a = logf(pow_[best - 1]), b = logf(pow_[best]), c = logf(pow_[best + 1]);
      const float den = a - 2.0f * b + c;
      float delta = (den < 0.0f) ? 0.5f * (a - c) / den : 0.0f;
      if (delta > 0.5f) delta = 0.5f;
      if (delta < -0.5f) delta = -0.5f;
      const float hz = (best + delta) * kFs / kN;
      d.valid = true;
      d.mph = hz / kHzPerMph * scale_;
      d.snrDb = 10.0f * log10f(bestRatio);
    }

    // Track the noise floor per bin, but never learn from the bins around a
    // target, or a slow ball (which sits in nearly the same bin for many
    // frames) would be absorbed mid-flight.
    int gLo = 1 << 30, gHi = -1;
    if (d.valid) { gLo = best - cfg_.guardBins; gHi = best + cfg_.guardBins; }
    for (int k = lo; k <= hi; ++k)
      if (k < gLo || k > gHi) noise_[k] += cfg_.noiseAlpha * (pow_[k] - noise_[k]);

    // A tone that stays within +/-1 bin for longer than any pitch can last is
    // a fan, light or motor: absorb it into the noise floor. The tracker has
    // already discarded that event as too long, so it is never reported.
    if (d.valid && anchor_ >= 0 && abs(best - anchor_) <= 1) {
      if (++stuck_ > stuckLimit_) {
        for (int k = gLo; k <= gHi; ++k)
          if (k >= lo && k <= hi && pow_[k] > noise_[k]) noise_[k] = pow_[k];
        stuck_ = 0;
        anchor_ = -1;
      }
    } else {
      anchor_ = d.valid ? best : -1;
      stuck_ = 0;
    }
    return d;
  }

 private:
  void fft() {  // iterative radix-2 DIT; input already in bit-reversed order
    for (int size = 2, half = 1, step = kN / 2; size <= kN; size <<= 1, half <<= 1, step >>= 1) {
      for (int i = 0; i < kN; i += size) {
        for (int j = 0; j < half; ++j) {
          const float wr = twRe_[j * step], wi = twIm_[j * step];
          const int p = i + j, q = p + half;
          const float tr = wr * re_[q] - wi * im_[q];
          const float ti = wr * im_[q] + wi * re_[q];
          re_[q] = re_[p] - tr;  im_[q] = im_[p] - ti;
          re_[p] += tr;          im_[p] += ti;
        }
      }
    }
  }

  Config cfg_;
  float window_[kN];
  float twRe_[kN / 2], twIm_[kN / 2];
  uint16_t bitrev_[kN];
  float re_[kN], im_[kN];
  float pow_[kN / 2];
  float noise_[kN / 2];
  int loBin_ = 0, hiBin_ = 0, frames_ = 0;
  int anchor_ = -1, stuck_ = 0, stuckLimit_ = 0;
  float thresh_ = 0.0f, scale_ = 1.0f;
};

// ---------------------------------------------------------------------------
class PitchTracker {
 public:
  void begin(const Config& cfg) { cfg_ = cfg; active_ = false; now_ = 0.0f; nearReady_ = false; }
  bool active() const { return active_; }

  // An event that ended with nearHits..minHits-1 detections: too short to be a pitch,
  // but worth logging. Returns true once per such event.
  bool takeNearMiss(Pitch& out) {
    if (!nearReady_) return false;
    nearReady_ = false;
    out = near_;
    return true;
  }

  // Call once per frame. Returns true (and fills `out`) when a pitch just ended.
  bool update(const Detection& d, Pitch& out) {
    now_ += kFrameMs;

    if (d.valid) {
      const bool consistent = active_ && fabsf(d.mph - last_) <= cfg_.maxJumpMph;
      if (!active_ || (!consistent && hits_ < cfg_.minHits)) {
        start(d);                          // new event, or a stray first hit replaced
      } else if (consistent) {
        add(d);
      }                                    // else: outlier inside a solid event, ignore
    }

    if (active_ && now_ - lastHit_ > cfg_.endGapMs) {
      active_ = false;
      const float dur = lastHit_ - start_ + kFrameMs;
      if (hits_ >= cfg_.minHits && dur <= cfg_.maxEventMs) {
        out.mph = peak_;
        out.hits = hits_;
        out.durationMs = dur;
        out.snrDb = bestSnr_;
        return true;
      }
      if (hits_ >= cfg_.nearHits && hits_ < cfg_.minHits) {
        near_.mph = peak_;
        near_.hits = hits_;
        near_.durationMs = dur;
        near_.snrDb = bestSnr_;
        nearReady_ = true;
      }
    }
    return false;
  }

 private:
  static float median3(float a, float b, float c) {
    if (a > b) { float t = a; a = b; b = t; }
    if (b > c) { b = c; }
    return a > b ? a : b;
  }
  void start(const Detection& d) {
    active_ = true; start_ = now_; hits_ = 0; peak_ = 0.0f; bestSnr_ = 0.0f;
    add(d);
  }
  void add(const Detection& d) {
    hist_[hits_ % 3] = d.mph;
    ++hits_;
    last_ = d.mph;
    lastHit_ = now_;
    if (d.snrDb > bestSnr_) bestSnr_ = d.snrDb;
    // Peak of a running median-of-3, so one glitchy frame can't set the reading.
    if (hits_ >= 3) {
      const float m = median3(hist_[0], hist_[1], hist_[2]);
      if (m > peak_) peak_ = m;
    }
  }

  Config cfg_;
  bool active_ = false;
  float now_ = 0, start_ = 0, lastHit_ = 0, last_ = 0, peak_ = 0, bestSnr_ = 0;
  float hist_[3] = {0, 0, 0};
  int hits_ = 0;
  Pitch near_;
  bool nearReady_ = false;
};

}  // namespace radar
