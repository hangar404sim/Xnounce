/// @file
/// The cabin crew's plan for the aircraft: what the doors and the cabin lights
/// should be at this stage of the flight (docs/VP_SPEC.md § 4.7).
///
/// The purser decides the announcements; `CabinCrew` reads how far the purser
/// has come (`CabinStage`) and the snapshot, and says what the crew would do
/// with the doors and the lights. Whether anything is done, and how, is the
/// aircraft module's business (`src/aircraft/actions.h`): it acts only on what
/// the user switched on. The purser never sees the plan.
#pragma once

#include <random>

#include "core/purser/purser.h"
#include "core/settings.h"
#include "core/sim_state.h"

namespace xn {

enum class DoorPlan {
  Leave,        ///< Leave doors to the user or the aircraft.
  Close,        ///< Every passenger, service and cargo door closed.
  OpenForward,  ///< The forward left door open, for deboarding.
};

/// Target cabin light state. Each aircraft module maps these to its own
/// controls (on the 737: white bright, white medium, takeoff and landing, and
/// the night cruise preset chosen in its settings).
enum class CabinLight {
  Leave,           ///< Leave lights unchanged.
  Bright,          ///< Full white light (Fenix BRT).
  Medium,          ///< White medium: a cabin service in darkness.
  TakeoffLanding,  ///< Dimmed for takeoff and landing in darkness (DIM 2).
  NightCruise,     ///< The night cruise preset (DIM 1 by default in Fenix).
};

struct CabinPlan {
  DoorPlan doors = DoorPlan::Leave;
  CabinLight light = CabinLight::Leave;
};

const char* doorPlanName(DoorPlan p);
const char* cabinLightName(CabinLight l);

/// Turns the purser's stage into the crew's plan (docs/VP_SPEC.md § 4.7).
/// Main thread or tests; no X-Plane.
class CabinCrew {
 public:
  /// Delay range (seconds) after DisarmDoors before opening the forward door,
  /// rolled once per arrival to model the crew's cross-check.
  static constexpr double kOpenDelayMin = 20, kOpenDelayMax = 40;
  /// Darkness changes only when the sun is this far past the threshold
  /// (docs/VP_SPEC.md, D-15), so the lights don't flicker at sunset.
  static constexpr float kDarkHysteresisDeg = 0.5f;

  explicit CabinCrew(unsigned seed = std::random_device{}());
  /// Resets state for a new flight or plugin restart.
  void reset();
  CabinPlan plan(const CabinStage& c, const SimState& s, const Settings& set);

  /// True while the crew counts it as dark (sun below threshold, with
  /// hysteresis).
  bool dark() const { return dark_; }

 private:
  DoorPlan doors(const CabinStage& c, const SimState& s);
  CabinLight light(const CabinStage& c) const;

  std::mt19937 rng_;
  bool darkKnown_ = false;
  bool dark_ = false;
  // DisarmDoors timestamp that openDelay_ was rolled for (-1 if none), and
  // the rolled delay in seconds.
  double delayFor_ = -1;
  double openDelay_ = kOpenDelayMin;
};

}  // namespace xn
