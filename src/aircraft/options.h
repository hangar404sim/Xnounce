/// @file
/// Combined settings for all aircraft modules, kept X-Plane-free so they can
/// be loaded, saved, and tested offline.
///
/// A new module adds its options struct here and wires it into `options.cpp`
/// (docs/ADDING_AN_AIRCRAFT.md).
#pragma once

#include <string>
#include <vector>

#include "aircraft/toliss/toliss_options.h"
#include "aircraft/zibo737/zibo737_options.h"
#include "core/settings.h"

namespace xn {

struct AircraftOptions {
  toliss::Options toliss;
  zibo737::Options zibo737;
};

/// Returns setting definitions for all aircraft modules, bound to `o`.
std::vector<SettingDef> aircraftSettingDefs(AircraftOptions& o);
/// Loads aircraft settings from `ini` and repairs contradicting values.
void loadAircraftOptions(const Ini& ini, AircraftOptions& o);
/// Writes aircraft settings into `ini`, preserving unrelated keys.
void storeAircraftOptions(const AircraftOptions& o, Ini& ini);
/// Upgrades obsolete defaults from older versions; returns log lines for any
/// changed values.
std::vector<std::string> migrateAircraftOptions(const Ini& ini,
                                                AircraftOptions& o);
/// Obsolete `(section, key)` pairs removed from `Xnounce.ini` on save.
std::vector<std::pair<std::string, std::string>> removedAircraftOptionKeys();

}  // namespace xn
