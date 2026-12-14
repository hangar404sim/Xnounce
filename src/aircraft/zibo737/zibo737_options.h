/// @file
/// Settings that only the Zibo / LevelUp 737 has.
#pragma once

#include <string>
#include <vector>

#include "core/aircraft_type.h"
#include "core/settings.h"

namespace xn::zibo737 {

/// The `[zibo737]` section of `Xnounce.ini`.
struct Options {
  /// Camera distance aft of the pilot's eye point (m) that counts as in the
  /// cabin; the cockpit's rear wall is ~1.2 m aft (docs/aircraft/zibo737.md
  /// § 2).
  float cockpitDepthM = 1.2f;
  /// Thrust lever ratio at or above which thrust counts as takeoff thrust.
  float takeoffLever = 0.85f;

  /// Close doors at BoardingComplete and open L1 after DisarmDoors
  /// (docs/VP_SPEC.md § 4.7).
  bool actDoors = false;
  /// Manage cabin lighting through the flight (docs/VP_SPEC.md § 4.7).
  bool actLights = false;
  /// Night-cruise cabin lighting preset between takeoff and landing: 0 Cruise,
  /// 1 Night, 2 Sleep.
  int nightCruiseLights = 1;
  /// Use the aircraft's own cabin chime for cockpit calls (Zibo only;
  /// docs/VP_SPEC.md § 4.7).
  bool actChime = false;
  /// Silence the aircraft's own cabin crew announcements (docs/VP_SPEC.md
  /// § 4.7, D-32). The only cabin action on by default; captain messages still
  /// play.
  bool silenceAircraftPa = true;
};

/// The definitions of these settings, bound to `o`.
std::vector<SettingDef> settingDefs(Options& o);
/// Repairs values that contradict each other after loading.
void normalize(Options& o);

}  // namespace xn::zibo737
