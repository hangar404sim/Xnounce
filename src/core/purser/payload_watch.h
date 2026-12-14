/// @file
/// Boarding payload-change trigger (docs/VP_SPEC.md § 4.1a, D-34): detects a
/// pilot-initiated load change once the payload has settled at the gate.
#pragma once

namespace xn {

/// Watches `SimState::payload` for a load change that starts boarding.
/// Only arms while `eligible` is true and the load has stayed steady for
/// `kSettleS`, so state restored on aircraft load and unloading during
/// deboarding do not trigger boarding.
class PayloadWatch {
 public:
  /// Seconds the payload must hold steady before changes trigger boarding.
  static constexpr double kSettleS = 30;
  /// Minimum delta (in aircraft payload units); smaller fluctuations are noise.
  static constexpr float kMinChange = 0.5f;

  /// Advances the watcher by one tick (`payload < 0` means unknown). Returns
  /// true on the tick `payload` diverges from an armed baseline, then disarms
  /// until the load settles again.
  bool update(double t, float payload, bool eligible);
  void reset() { *this = PayloadWatch{}; }
  /// Armed baseline payload, or -1 while not armed.
  float baseline() const { return armed_ ? base_ : -1.0f; }

 private:
  float base_ = -1, last_ = -1;
  double steadySince_ = -1;
  bool armed_ = false;
};

}  // namespace xn
