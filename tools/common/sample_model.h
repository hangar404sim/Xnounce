/// @file
/// Window models filled with made-up but plausible data, for the tools that
/// draw the window without X-Plane: the UI benchmark (`xn_ui_bench`) and the
/// README's pictures (`xn_shots`).
#pragma once

#include "core/pack_library.h"
#include "ui/model.h"

namespace xn::sample {

/// A large library for `xn_ui_bench`: a DLH pack of 1,000 files and three
/// packs of 56 files.
PackLibrary bigLibrary();
/// Populates a cruise ToLiss model for `xn_ui_bench` (400 log lines, 200
/// timeline rows, 12 pending items, 30 live inputs).
void fillBench(ui::UiModel& m);

/// Five airline packs (BAW, DAL, DLH, EJU, UAL) with standard Fenix files,
/// for `xn_shots`.
PackLibrary pictureLibrary();
/// Populates a Delta LevelUp 737-900ER mid-boarding at KATL, following Airside
/// Services with cabin crew doors and lights enabled, for `xn_shots`.
void fillBoarding737(ui::UiModel& m);

}  // namespace xn::sample
