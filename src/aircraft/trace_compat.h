/// @file
/// Reading flight traces of any format version.
///
/// `readTrace` (`src/core/recorder.h`) parses the CSV. Traces recorded before
/// 0.3.5 hold aircraft-specific columns instead of today's aircraft-neutral
/// fields, and pre-1.0.0-rc.5 737 traces lack the payload column; this layer
/// lets each aircraft module backfill those fields.
#pragma once

#include <string>
#include <vector>

#include "core/recorder.h"

namespace xn {

/// Parses a trace and upgrades old rows, so that every `SimState` is what
/// the current code would have recorded. Use this for replay.
std::vector<TraceRow> readTraceCompat(const std::string& csvText);

}  // namespace xn
