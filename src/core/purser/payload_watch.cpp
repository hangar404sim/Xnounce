#include "core/purser/payload_watch.h"

#include <cmath>

namespace xn {

bool PayloadWatch::update(double t, float payload, bool eligible) {
  if (payload < 0 || !std::isfinite(payload) || !eligible) {
    // Disarm so re-entering eligibility requires a full settle window.
    armed_ = false;
    base_ = last_ = payload;
    steadySince_ = t;
    return false;
  }
  if (!armed_) {
    if (last_ < 0 || std::fabs(payload - last_) >= kMinChange) steadySince_ = t;
    last_ = payload;
    if (t - steadySince_ >= kSettleS) {
      armed_ = true;
      base_ = payload;
    }
    return false;
  }
  last_ = payload;
  if (std::fabs(payload - base_) < kMinChange) return false;
  // Disarm after firing so multi-step payload edits only trigger once.
  armed_ = false;
  base_ = payload;
  steadySince_ = t;
  return true;
}

}  // namespace xn
