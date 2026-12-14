/// @file
/// Metadata X-Plane reports about the currently loaded aircraft.
#pragma once

#include <string>

namespace xn {

/// Identity of the user's aircraft, read once after it loads via
/// `readLoadedAircraft()` (`src/sim/loaded_aircraft.h`). Aircraft modules use
/// this to decide whether the aircraft belongs to them.
struct LoadedAircraft {
  std::string acfPath;  ///< Full path to the .acf file.
  std::string
      acfDir;  ///< Directory containing the .acf file, with trailing separator.
  std::string acfFile;  ///< File name of the .acf, e.g. "a321.acf".
  std::string acfIcao;  ///< ICAO type designator from the .acf.
  std::string uiName;   ///< Display name X-Plane shows for the aircraft.
  /// Livery tail number (registration), e.g. "D-AIZA".
  std::string tailNumber;
  std::string author;
  std::string studio;
  /// Directory of the selected livery with a trailing separator, or empty for
  /// the default livery.
  std::string liveryPath;
  /// Folder name of the selected livery, or empty for the default livery.
  std::string liveryName;
};

}  // namespace xn
