/// @file
/// Zibo and LevelUp 737 model metadata (docs/VP_SPEC.md § 3.1,
/// docs/aircraft/zibo737.md).
#pragma once

#include <string_view>

#include "aircraft/zibo737/zibo737_options.h"
#include "core/aircraft_type.h"
#include "core/sim_state.h"

namespace xn::zibo737 {

enum class Model { Unknown, B736, B737, B738, B739, B739ER };

/// Infers the model from the ICAO designator and .acf file name. LevelUp's
/// -900ER (`737_9ENG.acf`) shares ICAO `B739` with the -900.
Model modelFrom(std::string_view acfIcao, std::string_view acfFile);
/// Display name (e.g. "737-800"), or empty for `Model::Unknown`.
const char* modelName(Model m);

/// Passenger cabin geometry aft of the pilot's eye (docs/VP_SPEC.md § 4.5):
/// -800 from LevelUp's cabin sound space, other variants scaled by fuselage
/// length.
CabinGeometry cabinOf(Model m, const Options& o);

/// 737 cockpit terminology for UI and log messages.
const CockpitTerms& terms();
/// Builds the `AircraftType` (tags, type factor, and cockpit wording) for `m`.
/// `Model::Unknown` falls back to 737-800 defaults.
AircraftType makeType(Model m, const Options& o);

}  // namespace xn::zibo737
