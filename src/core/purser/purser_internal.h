/// @file
/// Constants and helpers shared by the purser's source files. Not part of the
/// purser's interface.
#pragma once

#include <cmath>
#include <cstddef>
#include <cstdio>
#include <string>

#include "core/announcement.h"

namespace xn::purser_detail {

constexpr size_t kTimelineRows = 300;
/// Seconds around DescentStarted during which SeatbeltSignOn is suppressed
/// (docs/VP_SPEC.md § 4.1).
constexpr double kSeatbeltDescentWindow = 180;

inline bool atLeast(Phase p, Phase q) {
  return static_cast<int>(p) >= static_cast<int>(q);
}

inline std::string mmss(double s) {
  if (s < 0) s = 0;
  char buf[32];
  std::snprintf(buf, sizeof(buf), "%d:%02d", static_cast<int>(s) / 60,
                static_cast<int>(s) % 60);
  return buf;
}

inline std::string hmm(double s) {
  if (s < 0) s = 0;
  const int m = static_cast<int>(std::lround(s / 60.0));
  char buf[32];
  std::snprintf(buf, sizeof(buf), "%d:%02d h", m / 60, m % 60);
  return buf;
}

/// Random +/- fraction applied to the passenger loading estimate
/// (docs/VP_SPEC.md § 4.1b).
constexpr double kBoardingJitter = 0.15;
/// Minimum seconds remaining before doors close after a mid-boarding OFP
/// re-time.
constexpr double kRetimeMinS = 60;
/// Zulu-clock jump threshold (s) that re-evaluates the ETD during boarding
/// (docs/VP_SPEC.md § 4.1a).
constexpr double kClockJumpS = 300;
/// Window (s) within which three cabin calls complete boarding
/// (docs/VP_SPEC.md § 4.3a, D-21).
constexpr double kTripleCallS = 5;
/// Seconds to wait after load/reset so X-Plane physics settle before inferring
/// state (docs/VP_SPEC.md § 4.4).
constexpr double kSettleS = 10;
/// Groundspeed (kt) above which the aircraft counts as taxiing
/// (docs/VP_SPEC.md § 4.2).
constexpr double kTaxiKt = 5;
/// AC power outage duration (s) beyond which it counts as a power loss rather
/// than a bus transfer (docs/VP_SPEC.md § 4.6, D-13).
constexpr double kPowerLossS = 3.0;
/// Delay (s) between chime and playback on aircraft whose cockpit cannot
/// answer the interphone (docs/VP_SPEC.md § 4.3, D-33).
constexpr double kUnansweredCallS = 2.0;
/// Sentinel timestamp meaning no scheduled deadline while boarding follows the
/// aircraft's turnaround service (docs/VP_SPEC.md § 4.1c).
constexpr double kNever = 1e12;

}  // namespace xn::purser_detail
