/// @file
/// Synthesized cockpit call sounds (docs/VP_SPEC.md § 4.3, D-7).
#pragma once

#include <memory>

#include "audio/decoder.h"

namespace xn {

/// Synthesizes a 2.8 s A320-style cockpit call buzzer (mono 16-bit PCM).
/// @param rate Output sample rate in Hz (clamped to at least 8000 Hz).
std::shared_ptr<PcmBuffer> makeCockpitBuzzer(int rate = 22050);

/// Synthesizes a single high Boeing-style cabin chime (mono 16-bit PCM), used
/// as a fallback when the aircraft's own chime file cannot be read.
/// @param rate Output sample rate in Hz (clamped to at least 8000 Hz).
std::shared_ptr<PcmBuffer> makeSingleChime(int rate = 22050);

}  // namespace xn
