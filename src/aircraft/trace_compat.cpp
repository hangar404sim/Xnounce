#include "aircraft/trace_compat.h"

#include "aircraft/toliss/toliss_signals.h"
#include "aircraft/zibo737/zibo737_signals.h"

namespace xn {

std::vector<TraceRow> readTraceCompat(const std::string& csvText) {
  std::vector<TraceRow> rows = readTrace(csvText);
  // Traces from before 0.3.5 have no aircraft column and were always recorded
  // on a ToLiss, the only module that existed then.
  toliss::LegacyTrace toliss;
  for (TraceRow& r : rows) {
    if (r.legacy) toliss.apply(r);
    // 737 traces from before 1.0.0-rc.5 omit the payload column.
    if (!r.isEvent && r.aircraft == "zibo737")
      zibo737::upgradeTraceState(r.state);
  }
  return rows;
}

}  // namespace xn
