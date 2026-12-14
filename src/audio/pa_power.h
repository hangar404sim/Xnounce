/// @file
/// Cabin PA electrical power state machine (docs/VP_SPEC.md § 4.6, D-13, D-31).
/// Silences cabin PA and music when AC power is lost, and inserts a 1..2 s
/// cut-out on AC bus source transfers or power interruptions under 3 s.
#pragma once

#include <cstdint>

namespace xn {

class PaPowerCut {
 public:
  /// @param seed Deterministic PRNG seed for cut-out lengths (0 becomes 1).
  explicit PaPowerCut(uint64_t seed = 1);

  /// Advances the power state to monotonic time `t` (seconds) and returns the
  /// smoothed cabin gain in [0, 1].
  /// @param powered True while the AC buses feeding the cabin are energized.
  /// @param source Aircraft-specific AC source ID, or -1 if unknown.
  /// @param enabled Enables transfer cut-outs; unpowered buses still silence
  ///        the PA even when false.
  float update(double t, bool powered, int source, bool enabled);
  float gain() const { return gain_; }
  /// True while AC power is absent or a transfer cut-out is active.
  bool cutting() const { return cutUntil_ > lastT_ || !lastPowered_; }

 private:
  double pickLength();

  uint64_t rng_;
  // Negative sentinel values mean unset / inactive.
  double lastT_ = -1;
  bool lastPowered_ = true;
  int lastSource_ = -1;
  double lossAt_ = -1;
  double cutUntil_ = -1;
  float gain_ = 1;
};

}  // namespace xn
