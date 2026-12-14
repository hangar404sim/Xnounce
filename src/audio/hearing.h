/// @file
/// Hearing model computing channel gains from camera position, cockpit door,
/// and volume settings (docs/VP_SPEC.md § 4.5).
#pragma once

#include "core/settings.h"
#include "core/sim_state.h"

namespace xn {

enum class SoundKind { Pa, Music, Interphone, Chime };

/// Clear and closed-door muffled cabin voice gains at the camera.
/// Both are normally in [0, 1]; `clear` can reach 1.2 directly beneath a cabin
/// ceiling speaker.
struct Hearing {
  float clear = 0;
  float muffled = 0;
};

/// Cockpit door open fraction in [0, 1]: prefers the aircraft's door sound
/// blend when enabled and available, else `cockpitDoor`.
float doorOpenFraction(const Settings& set, const SimState& s);
/// Aircraft interior volume multiplier in [0, 1] when following the aircraft's
/// override, else 1.
float aircraftVolume(const Settings& set, const SimState& s);
/// Relative PA loudness at a cabin position from ceiling speaker rows spaced
/// every `pitchM` metres on both sides of the aisle (docs/VP_SPEC.md § 4.5).
/// Normalized to average 1.0 across the cabin (clamped to [0.5, 1.2]); returns
/// 1.0 when cabin geometry or inputs are invalid. Main thread only (uses a
/// static memoization cache per cabin geometry).
/// @param aftM Metres aft of the pilot's eye.
/// @param rightM Metres right of the aircraft's centre line.
float cabinSpeakerLevel(float aftM, float rightM, const CabinGeometry& cabin,
                        float pitchM);
/// Computes clear and muffled cabin voice factors at the current camera.
/// With muffling off, `muffled` is 0 and `clear` is floored at `hearingFloor`.
Hearing cabinHearing(const Settings& set, const SimState& s);
/// Final gain for a voice's main (clear) channel; 0 when muted.
float soundGain(SoundKind kind, const Settings& set, const SimState& s,
                bool muted);
/// Final gain for the closed-door muffled twin of PA/music; 0 for other kinds
/// or when muffling is disabled.
float muffledGain(SoundKind kind, const Settings& set, const SimState& s,
                  bool muted);

}  // namespace xn
