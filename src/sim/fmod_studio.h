/// @file
/// Finds X-Plane's FMOD Studio system and the FMOD Studio C functions Xnounce
/// uses at runtime (docs/ARCHITECTURE.md § 4, rule 9): `XPLMGetFMODStudio`
/// via `XPLMFindSymbol`, and C entry points in the FMOD Studio library X-Plane
/// has already loaded. No FMOD header or library is part of the build.
#pragma once

#include <string>

#include "audio/fmod_events.h"

namespace xn {

/// Resolves X-Plane's FMOD Studio system and functions; check
/// `FmodApi::complete()`. If incomplete and `why` is non-null, writes the
/// first missing piece. Main thread only.
FmodApi findFmodStudio(std::string* why = nullptr);

}  // namespace xn
