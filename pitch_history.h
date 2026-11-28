// pitch_history.h — in-RAM history of recent pitches (cleared at power-off).
// Portable C++ so it can be tested on a PC.
#pragma once
#include <stdint.h>

namespace radar {

struct PitchRecord {
  uint32_t number = 0;      // pitch number since power-on (or since "clear")
  uint32_t timeMs = 0;      // millis() when the pitch ended
  float    mph = 0.0f;
  float    snrDb = 0.0f;
  uint16_t frames = 0;
  uint16_t durationMs = 0;
};

template <int N>
class PitchHistory {
 public:
  static constexpr int kCapacity = N;

  // Adds a pitch and returns the stored record (with its number filled in).
  const PitchRecord& add(PitchRecord r) {
    r.number = ++total_;
    buf_[head_] = r;
    head_ = (head_ + 1) % N;
    if (count_ < N) ++count_;
    return recent(0);
  }

  // Overwrites the newest pitch, keeping its number (trigger mode: a faster pitch
  // in the same trigger pull replaces the slower one).
  const PitchRecord& replaceNewest(PitchRecord r) {
    if (count_ == 0) return add(r);
    r.number = recent(0).number;
    buf_[(head_ - 1 + N) % N] = r;
    return recent(0);
  }

  int size() const { return count_; }
  bool empty() const { return count_ == 0; }
  uint32_t total() const { return total_; }   // includes pitches that rolled off

  // i = 0 is the newest, size()-1 the oldest kept.
  const PitchRecord& recent(int i) const { return buf_[(head_ - 1 - i + 2 * N) % N]; }

  void clear() { count_ = 0; head_ = 0; total_ = 0; }

  float maxMph() const {
    float m = 0.0f;
    for (int i = 0; i < count_; ++i)
      if (recent(i).mph > m) m = recent(i).mph;
    return m;
  }

  // Average of the newest `n` pitches (all kept pitches if n <= 0 or n > size()).
  float avgMph(int n = 0) const {
    if (count_ == 0) return 0.0f;
    if (n <= 0 || n > count_) n = count_;
    float s = 0.0f;
    for (int i = 0; i < n; ++i) s += recent(i).mph;
    return s / n;
  }

 private:
  PitchRecord buf_[N];
  int head_ = 0, count_ = 0;
  uint32_t total_ = 0;
};

}  // namespace radar
