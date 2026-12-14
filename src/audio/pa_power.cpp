#include "audio/pa_power.h"

#include <algorithm>

namespace xn {

namespace {
constexpr double kRampSec = 0.04;  // Fade duration (s) to prevent clicks.
constexpr double kShortLossSec =
    3.0;  // Losses >= 3 s are failures, not transfers.
}  // namespace

PaPowerCut::PaPowerCut(uint64_t seed) : rng_(seed ? seed : 1) {}

double PaPowerCut::pickLength() {
  // Knuth MMIX 64-bit LCG (TAOCP Vol. 2) mapped to a uniform cut-out in [1, 2)
  // s.
  rng_ = rng_ * 6364136223846793005ull + 1442695040888963407ull;
  const double u = static_cast<double>(rng_ >> 11) * 0x1.0p-53;
  return 1.0 + u;
}

float PaPowerCut::update(double t, bool powered, int source, bool enabled) {
  const double dt = lastT_ < 0 ? 0.0 : std::max(0.0, t - lastT_);
  if (enabled && lastT_ >= 0) {
    if (powered && lastPowered_ && source >= 0 && lastSource_ >= 0 &&
        source != lastSource_)
      cutUntil_ = std::max(cutUntil_, t + pickLength());
    if (!powered && lastPowered_) lossAt_ = t;
    if (powered && !lastPowered_ && lossAt_ >= 0 && t - lossAt_ < kShortLossSec)
      // Brief interruption (< 3 s): stay silent 1..2 s from loss, and at least
      // 0.2 s after restoration so the break stays audible near the end.
      cutUntil_ = std::max(lossAt_ + pickLength(), t + 0.2);
  }
  if (!enabled) cutUntil_ = -1;
  lastT_ = t;
  lastPowered_ = powered;
  // Unconditionally overwrite so an unknown (-1) gap resets source tracking
  // and cannot later look like a transfer.
  lastSource_ = source;

  // Unpowered buses always silence the PA regardless of `enabled`
  // (docs/VP_SPEC.md D-13).
  const bool silent = !powered || (enabled && t < cutUntil_);
  const float target = silent ? 0.0f : 1.0f;
  const float step = static_cast<float>(dt / kRampSec);
  gain_ = target < gain_ ? std::max(target, gain_ - step)
                         : std::min(target, gain_ + step);
  return gain_;
}

}  // namespace xn
