/// @file
/// ToLiss Airbus model recognition and per-model metadata
/// (docs/VP_SPEC.md § 3.1, docs/aircraft/toliss.md).
#pragma once

#include <string>
#include <string_view>

#include "aircraft/module.h"
#include "aircraft/toliss/toliss_options.h"

namespace xn::toliss {

/// The Airbus families ToLiss makes. Xnounce runs on the A319, A320 and A321;
/// the A330 and A340 are recognised and stay dormant.
enum class Family { Unknown, A319, A320, A321, A330, A340 };

const char* familyName(Family f);
/// The family from the ICAO type designator, or failing that from the .acf
/// file name.
Family familyFrom(std::string_view acfIcao, std::string_view acfFile);
/// Reads a ToLiss engine code: 1 for a NEO engine (PW..., LEA...), 0 for a
/// CEO engine (CFM..., IAE...), -1 when it is neither.
int engineIsNeo(std::string_view engineCode);

/// Airbus cockpit terminology for UI and log messages.
const CockpitTerms& terms();
/// Builds the `AircraftType` (tags, type factor, and cockpit wording) for one
/// model.
AircraftType makeType(Family f, bool neo, const Options& o);
/// Passenger cabin geometry aft of the pilot's eye (docs/VP_SPEC.md § 4.5),
/// using Airbus's published cabin lengths.
CabinGeometry cabinOf(Family f, const Options& o);

/// Inputs used to determine the active ToLiss model and engine variant.
struct TypeInputs {
  /// ICAO designator X-Plane reports now. ToLiss updates it at runtime when
  /// the engine option changes (A321 <-> A21N).
  std::string liveIcao;
  /// ICAO designator recorded when the aircraft loaded.
  std::string loadedIcao;
  /// .acf file name, used as fallback when the ICAO designator is unknown.
  std::string acfFile;
  /// Livery folder name. ToLiss liveries start with an engine code in square
  /// brackets, for example "[LEAST] Lufthansa".
  std::string liveryName;
  /// `eng_type` from the livery's `livery.tlscfg`, or empty.
  std::string tlscfgEngine;
};
/// The type being flown. NEO or CEO comes from the live ICAO designator, then
/// the livery's `livery.tlscfg`, then the engine code in the livery name.
AircraftType currentType(const TypeInputs& in, const Options& o);

/// Decides whether the loaded aircraft is a ToLiss. `markerPresent` says
/// whether a dataref that only the ToLiss systems plugin registers exists.
Recognition classify(const LoadedAircraft& aircraft, bool markerPresent);

}  // namespace xn::toliss
