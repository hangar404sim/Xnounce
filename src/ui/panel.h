/// @file
/// The window's content: the titlebar row and the tabs. Pure ImGui.
#pragma once

#include "ui/model.h"

namespace xn::ui {

/// Persistent tab ids stored in `[ui] tab` (docs/ARCHITECTURE.md § 7).
/// Values must remain stable across versions; id 4 was the Inspector tab
/// (removed in 0.3.0).
enum TabId {
  TAB_STATUS = 0,
  TAB_TIMELINE = 1,
  TAB_PACKS = 2,
  TAB_SETTINGS = 3,
  TAB_LOG = 5
};
constexpr int kTabIds[] = {TAB_STATUS, TAB_TIMELINE, TAB_PACKS, TAB_SETTINGS,
                           TAB_LOG};
const char* tabName(int tab);
/// Returns whether `tab` is visible under `s` (Timeline and Log are optional).
bool tabVisible(int tab, const Settings* s);

void drawPanel(UiModel& m, UiState& s);

}  // namespace xn::ui
