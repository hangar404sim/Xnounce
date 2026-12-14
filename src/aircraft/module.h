/// @file
/// The interface between Xnounce and one supported aircraft.
///
/// Everything that knows an aircraft's datarefs, commands, cockpit wording or
/// type table lives in that aircraft's folder under `src/aircraft/`. The rest
/// of the plugin talks to it through `AircraftModule` and never names an
/// aircraft. docs/ADDING_AN_AIRCRAFT.md walks through writing a module.
///
/// This header needs no X-Plane SDK. A module's implementation does.
#pragma once

#include <string>
#include <utility>
#include <vector>

#include "aircraft/actions.h"
#include "aircraft/loaded_aircraft.h"
#include "core/aircraft_type.h"
#include "core/sim_state.h"

namespace xn {

/// Result of asking an `AircraftModule` whether the loaded aircraft belongs to
/// it.
struct Recognition {
  /// True if the aircraft belongs to this module.
  bool ours = false;
  /// True if the purser can run on this model; false for a recognised model
  /// that is not supported yet.
  bool supported = false;
  /// Short model name for logs, e.g. "A320".
  std::string model;
  /// Why the plugin stays dormant when `ours && !supported` (e.g. "not a
  /// supported ToLiss model").
  std::string dormantReason;
  /// One-line summary for `Log.txt` when `ours && !supported`.
  std::string logLine;
  /// Suffix appended to the aircraft's name on the Status card when
  /// `ours && !supported`.
  std::string cardNote;
};

/// Aircraft command observed without intercepting or modifying it
/// (docs/ARCHITECTURE.md § 4, rule 4).
struct ObservedCommand {
  std::string name;
  /// True when pressing this command is a cockpit cabin call
  /// (docs/VP_SPEC.md § 4.3a); false commands are only logged.
  bool cabinCall = false;
};

/// A row an aircraft adds to the Log tab's "Live inputs" table.
struct LiveRow {
  std::string label;
  std::string value;
  /// Label of the row this one goes below. Unknown or empty: at the end.
  std::string after;
};

/// One supported aircraft, or family of aircraft that share their systems.
///
/// All methods are called on X-Plane's main thread.
class AircraftModule {
 public:
  virtual ~AircraftModule() = default;

  /// Stable short name: the settings group and the `aircraft` column of a
  /// trace. Lower case, no spaces.
  virtual const char* id() const = 0;
  /// Name shown to the user, for example "ToLiss".
  virtual const char* name() const = 0;
  /// The aircraft this module supports, as the Status card words it: "the
  /// ToLiss A319, A320 and A321". Empty while it supports none.
  virtual const char* supportedAircraft() const = 0;
  /// The same list as a request: "a ToLiss A319, A320 or A321".
  virtual const char* loadHint() const = 0;

  /// Decides whether the loaded aircraft belongs to this module. It may look
  /// for the aircraft's datarefs, which some aircraft register a few seconds
  /// after loading, so the plugin asks repeatedly for a while.
  virtual Recognition recognise(const LoadedAircraft& aircraft) = 0;

  /// Resolves datarefs and loads aircraft-specific files once recognised and
  /// supported. Returns names of any missing datarefs; only features that need
  /// them stay disabled.
  virtual std::vector<std::string> activate(const LoadedAircraft& aircraft) = 0;
  /// Releases active aircraft state when unloading or going dormant.
  virtual void deactivate() = 0;
  /// Re-reads aircraft-specific files on a user rescan.
  virtual void reloadFiles() {}

  /// Cabin crew actions for this aircraft (docs/VP_SPEC.md § 4.7), or nullptr
  /// when Xnounce is read-only. Valid while the module is active.
  virtual CabinActions* actions() { return nullptr; }

  /// Sound file for the cabin's call to the cockpit: a PCM WAV path relative
  /// to X-Plane's root, e.g. "Resources/sounds/alert/seatbelt.wav". Empty uses
  /// the generated Airbus buzzer.
  virtual std::string chimeSound() const { return {}; }

  /// Cockpit boundary and passenger cabin length in metres aft of the pilot's
  /// eye for the loaded type (docs/VP_SPEC.md § 4.5).
  virtual CabinGeometry cabinGeometry() const = 0;
  /// Populates aircraft-specific fields in a snapshot that already holds the
  /// standard X-Plane values.
  virtual void read(SimState& s) = 0;
  /// Current aircraft type (tags, type factor, cockpit wording). Called every
  /// tick because an aircraft option or setting can change it at runtime.
  virtual AircraftType type(const SimState& s) const = 0;

  /// The cockpit's cabin call buttons and other commands worth logging.
  virtual std::vector<ObservedCommand> observedCommands() const = 0;
  /// The aircraft's own dataref values as text, for the trace. The recorder
  /// logs each one when it changes, so leave out values that drift.
  virtual std::vector<std::pair<std::string, std::string>> rawSnapshot()
      const = 0;
  /// Rows for the Log tab's "Live inputs" table.
  virtual std::vector<LiveRow> liveInputs(const SimState& s) const = 0;
};

}  // namespace xn
