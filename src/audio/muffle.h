/// @file
/// Closed-door low-pass filter on mono 16-bit PCM (docs/VP_SPEC.md § 4.5).
/// Runs on the decode worker thread.
#pragma once

#include <cstdint>
#include <vector>

namespace xn {

/// Applies a 2nd-order Butterworth low-pass filter to mono 16-bit PCM.
/// Non-finite cutoffs default to 800 Hz; `cutoffHz` is clamped to
/// [20 Hz, 0.45 * rate] and output samples are clamped to 16-bit range.
std::vector<int16_t> lowPass(const std::vector<int16_t>& in, int rate,
                             float cutoffHz);

}  // namespace xn
