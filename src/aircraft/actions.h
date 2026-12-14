/// @file
/// Interface for cabin crew actions in one aircraft (docs/VP_SPEC.md § 4.7).
///
/// An aircraft module that can act on its aircraft (open a door, set the
/// cabin lights) returns a `CabinActions` from `AircraftModule::actions()`.
/// This is the only path by which the plugin modifies the aircraft
/// (docs/ARCHITECTURE.md § 4, rule 4): it acts only on user-enabled actions,
/// from the main flight loop, one step per item per tick, and restores any
/// aircraft options it changed.
///
/// This header needs no X-Plane SDK; implementations do.
#pragma once

#include <functional>
#include <string>
#include <vector>

#include "core/cabin_crew/cabin_crew.h"
#include "core/sim_state.h"

namespace xn {

/// UI status of one cabin action, pairing user intent with aircraft support.
struct ActionStatus {
  std::string name;        ///< Display label, e.g. "Doors", "Cabin lights".
  bool on = false;         ///< Enabled in user settings.
  bool available = false;  ///< Supported by the loaded aircraft.
  /// Reason the action is unavailable (e.g. "LevelUp's sounds have no cabin
  /// chime"), or a short note on current activity.
  std::string note;
};

/// One row in the Log tab's Aircraft check table.
struct CheckRow {
  std::string label;    ///< e.g. "Close door L1"
  std::string reading;  ///< e.g. "L1 0.00"
  std::string
      result;  ///< e.g. "before 1.00, after 0.00", or empty before a try.
  bool available = true;
};

/// Executes cabin crew actions for one aircraft. Main thread only.
class CabinActions {
 public:
  virtual ~CabinActions() = default;

  /// Receives one line per action and result, for the log and the trace
  /// ("close door L1", "door L1 closed", "door R1 didn't close").
  void setEventSink(std::function<void(const std::string&)> sink) {
    sink_ = std::move(sink);
  }

  /// Current UI status of each action this aircraft offers.
  virtual std::vector<ActionStatus> status() const = 0;
  /// True when at least one available cabin action (excluding PA silencing) is
  /// active and enabled.
  virtual bool anyOn() const = 0;
  /// UI note describing how the aircraft's own announcements are handled
  /// (silenced, or why they cannot be), or empty.
  virtual std::string announcementNote() const = 0;

  /// Runs one main-flight-loop tick, carrying out the user-enabled parts of
  /// `plan`.
  virtual void tick(const CabinPlan& plan, const SimState& s) = 0;
  /// Resets action tracking for a new flight so `plan` applies afresh.
  virtual void newFlight() = 0;
  /// Called every frame from the audio flight loop (main thread) at sim time
  /// `t` so the aircraft's own cabin announcements can be silenced as each
  /// starts (docs/VP_SPEC.md § 4.7).
  virtual void everyFrame(double t) { (void)t; }
  /// Called when X-Plane rebuilds its sound banks and existing sound handles
  /// become invalid.
  virtual void soundBanksUnloading() {}
  /// True while the aircraft is playing an unsilenced cabin announcement of
  /// its own (docs/VP_SPEC.md § 4.7).
  virtual bool aircraftSpeaking() const { return false; }

  /// True when the aircraft sounds its own cockpit call chime (action enabled
  /// and supported). The player then suppresses its chime and calls `chime()`.
  virtual bool ownChime() const = 0;
  /// Triggers the aircraft's own cockpit call chime; no-op unless `ownChime()`.
  virtual void chime() = 0;

  /// Stops acting and restores any aircraft options the plugin changed.
  /// @param aircraftGone True when the aircraft is unloading or reloading;
  ///        skips writes because its handles are stale.
  virtual void release(bool aircraftGone) = 0;

  /// Rows for the Log tab's Aircraft check.
  virtual std::vector<CheckRow> checks() const = 0;
  /// Queues check `row` to run on the next main-loop tick.
  virtual void tryCheck(int row) = 0;

 protected:
  void emit(const std::string& line) const {
    if (sink_) sink_(line);
  }

 private:
  std::function<void(const std::string&)> sink_;
};

}  // namespace xn
