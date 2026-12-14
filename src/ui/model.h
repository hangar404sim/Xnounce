/// @file
/// View-model for the UI window. Populated on the main flight loop (~4 Hz) and
/// on demand after UI actions (`src/app/ui_presenter.cpp`). Uses plain data
/// and `std::function` callbacks so headless UI tests can drive the window
/// without X-Plane.
#pragma once

#include <algorithm>
#include <deque>
#include <functional>
#include <string>
#include <utility>
#include <vector>

#include "core/log.h"
#include "core/pack_library.h"
#include "core/settings.h"

namespace xn::ui {

/// Snapshot of plugin state rendered by the window and callbacks for user
/// actions.
struct UiModel {
  std::string version;
  /// Simulator seconds since the plugin last refreshed this model. The window
  /// advances countdowns and playback position by this delta between updates.
  double ageSec = 0;
  /// Duration of the last model refresh, in milliseconds (shown on the Log
  /// tab).
  double modelMs = 0;
  bool active = false;  ///< A supported aircraft is loaded; the purser runs.
  bool safeMode = false;
  bool oldPlugin = false;  ///< Legacy FXAnnounce plugin is also installed
                           ///< (docs/ARCHITECTURE.md § 5.1).
  std::string lastFault;
  bool muted = false;
  bool overwater = false;  ///< Per-flight overwater state (distinct from
                           ///< `Settings::overwaterDefault`).

  /// Loaded aircraft description shown on the Status card while dormant.
  std::string loadedAircraft;
  /// Summary of supported aircraft (e.g. "Xnounce works with...").
  std::string supportedText;
  /// Prompt to load a supported aircraft (e.g. "Load a...").
  std::string loadHint;

  // Cabin card (Status tab).
  std::string stage;
  bool calling = false;  ///< Cabin is calling the cockpit over interphone.
  int callAttempt = 0;
  /// Cockpit-specific instruction for answering the interphone (e.g.
  /// "Pull CAB on the ACP to answer").
  std::string answerHint;
  std::string playing, playingFenix;
  std::string boardingNote;  ///< Clock mismatch or hot-start notice, or empty.
  float boardingFrac = -1;   ///< Progress in [0, 1], or -1 when not boarding.
  double boardingLeftSec =
      -1;  ///< -1 when unknown (e.g. aircraft turnaround service).
  int boardingPax = 0;

  /// SimBrief flight plan summary for the Status tab's Flight card.
  struct Flight {
    int state = 0;  ///< 0 = no plan, 1 = active, 2 = rejected/ignored.
    std::string callsign, origin, destination;
    /// ETD and "start boarding by" time (docs/VP_SPEC.md § 4.1a), as "HH:MMZ".
    std::string etd, boarding;
    std::string line;
    std::string
        airline;  ///< Empty if the callsign prefix is not in the airline table.
    float routeFrac =
        -1;  ///< Great-circle progress in [0, 1], or -1 if unknown.
    double toGoNm =
        -1;  ///< Great-circle distance remaining in NM, or -1 if unknown.
    std::string reason;
  } flight;

  /// Cabin crew actions for the active aircraft (docs/VP_SPEC.md § 4.7).
  /// Empty for read-only aircraft modules.
  struct CrewAction {
    std::string name;
    bool on = false, available = false;
    std::string note;  ///< Active status, or reason the action is unavailable.
  };
  std::vector<CrewAction> crewActions;
  /// Tooltip note about the aircraft's own announcements while an action is
  /// on, or empty.
  std::string crewNote;

  // Aircraft card (Status tab).
  std::string aircraft;
  std::string livery;
  std::string pack;  ///< Active pack name, "none", or "scanning...".
  /// Comma-separated announcement types missing from the active pack, or empty.
  std::string packMissing;

  // Timeline and Status tab rows.
  struct Pending {
    std::string name,
        fenix;  ///< `fenix` is empty for non-announcement milestones.
    double inSec =
        -1;  ///< Countdown in seconds, or -1 when waiting on `condition`.
    std::string condition;
    std::string note;
  };
  std::vector<Pending> pending;
  struct EventRow {
    double zuluSec = -1,
           localSec = -1;  ///< Seconds since midnight, or -1 if unknown.
    std::string name, fenix, outcome, detail;
    int tone = 0;  ///< 0 = played, 1 = problem, 2 = neutral.
  };
  std::vector<EventRow> events;  ///< Newest first.

  /// Now Playing card on the Packs tab.
  struct Now {
    std::string file;  ///< Empty when nothing is playing.
    double pos = 0,
           dur = 0;  ///< Playback position and total duration, in seconds.
    bool decoding = false, paused = false, interphone = false;
  } now;
  std::string music;
  std::string customTags;
  const PackLibrary* library =
      nullptr;  ///< Null until the first scan finishes.
  bool scanning = false;
  std::string packsDir;
  /// Selection explainer for the Packs tab (populated only when Show log is
  /// on).
  std::function<std::vector<std::string>(int annType, int context)> explain;

  // Log tab (populated only when Show log is on).
  std::deque<LogLine> log;
  std::vector<std::pair<std::string, std::string>> liveInputs;
  /// One row of the Aircraft check table: a cabin-action probe, its current
  /// reading from the aircraft, and the before/after result of the last try.
  struct Check {
    std::string label, reading, result;
    bool canTry = false;
  };
  std::vector<Check> checks;

  std::string recorderPath;

  Settings* settings = nullptr;  ///< Mutated in place by the Settings tab and
                                 ///< titlebar controls.
  /// Shared and per-aircraft setting descriptors for the Settings tab.
  const std::vector<SettingDef>* settingDefs = nullptr;
  /// Module group id of the loaded aircraft, or empty while dormant (when
  /// empty, the Aircraft settings page lists every module's settings).
  std::string aircraftGroup;
  /// Display name for the Aircraft settings page, or empty while dormant.
  std::string aircraftName;

  // UI action callbacks. Any callback may be empty.
  std::function<void()> onSkip, onAdvance, onToggleMute, onToggleOverwater,
      onRescan, onReenable;
  std::function<void()>
      onSettingsChanged;  ///< Apply settings and persist to disk.
  std::function<void()> onResetSettings;  ///< Restore defaults (keeps window
                                          ///< geometry, theme, font scale).
  /// Runs row `n` of the Aircraft check table on the next main flight loop
  /// tick.
  std::function<void(int)> onTryCheck;
  /// Plays a `TestSound` on the next main tick (Test buttons beside volume
  /// sliders; docs/ARCHITECTURE.md § 7).
  std::function<void(int)> onTestSound;
};

/// Advances a model countdown by `age` seconds. Zero ("now") and negative
/// sentinels ("waiting for a condition") are returned unchanged.
inline double countdown(double sec, double age) {
  return sec > 0 ? std::max(0.0, sec - age) : sec;
}

/// Estimates current playback position by advancing `now.pos` by `age` seconds
/// while actively playing, clamped to `now.dur`.
inline double nowPosition(const UiModel::Now& now, double age) {
  if (now.paused || now.decoding || now.dur <= 0) return now.pos;
  return std::min(now.dur, now.pos + age);
}

/// Interpolates boarding progress forward by `age` seconds from the last
/// snapshot's fraction `frac` and remaining time `leftSec`.
inline float boardingProgress(float frac, double leftSec, double age) {
  if (frac < 0 || frac >= 1 || leftSec <= 0) return frac;
  const double total = leftSec / (1.0 - frac);
  return static_cast<float>(
      std::clamp(1.0 - countdown(leftSec, age) / total, 0.0, 1.0));
}

/// Persistent UI state retained across frames.
struct UiState {
  int tab = 0;  ///< Active `TabId` from `src/ui/panel.h`.
  /// True after the saved tab has been selected once via
  /// `ImGuiTabItemFlags_SetSelected`.
  bool tabRestored = false;
  int settingsPage = 0;
  char logFilter[64] = {};
  char packFilter[64] = {};
  int explainType = 1;  ///< `AnnType` index (defaults to `BoardingWelcome`).
  int explainContext = 0;
  std::vector<std::string> explainLines;
  /// Exponentially smoothed frame build time in milliseconds (shown on the Log
  /// tab).
  float frameMs = 0;
  /// Heights measured on the previous frame (one-frame layout lag):
  /// [0] Cabin/Flight row, [1] Recent/Coming up row, [2] Aircraft card,
  /// [3] extra vertical chrome added by the band's outer layout table.
  float cardRowH[4] = {};
};

}  // namespace xn::ui
