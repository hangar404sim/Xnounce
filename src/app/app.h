/// @file
/// Top-level plugin controller wired to X-Plane's lifecycle entry points.
///
/// `src/plugin.cpp` forwards X-Plane's callbacks here. Each tick runs the
/// pipeline in order (docs/ARCHITECTURE.md § 2):
///
///     simulator -> aircraft module -> SimState -> purser -> player
///
/// `App` owns the services, selects the active aircraft module, and manages
/// flight resets. Everything in this class runs on X-Plane's main thread.
#pragma once

#include <XPLMProcessing.h>

#include <map>
#include <memory>
#include <string>

#include "aircraft/registry.h"
#include "aircraft/xp_common.h"
#include "app/commands.h"
#include "app/flight_plan_service.h"
#include "app/pack_service.h"
#include "app/settings_store.h"
#include "audio/decode_cache.h"
#include "audio/pa_power.h"
#include "audio/player.h"
#include "core/cabin_crew/cabin_crew.h"
#include "core/purser/purser.h"
#include "core/recorder.h"
#include "core/refuel.h"
#include "core/sim_state.h"
#include "sim/simbrief_source.h"
#include "ui/model.h"

namespace xn {

class App {
 public:
  static App& get();
  /// Runs on library unload; never calls into X-Plane
  /// (docs/ARCHITECTURE.md § 4, rule 7).
  ~App();

  void start();
  void enable();
  /// Releases all XPLM resources so `~App()` never touches X-Plane.
  void disable();
  void stop();
  void onMessage(int msg, void* param);

  void toggleWindow();
  void skip();
  /// Triggers the next pending purser event immediately.
  void advance();
  void toggleMute();
  void toggleOverwater();
  /// Reloads livery and aircraft files and starts a fresh Airline Pack scan.
  void rescan();
  /// Exits fault-guard safe mode and resumes flight loops.
  void reenable();

  /// Polls the loaded aircraft until a module recognises it or the late-dataref
  /// detection window expires. Returns X-Plane's next-call interval (0 to
  /// stop).
  float detectTick();
  /// Runs one snapshot, purser, and model tick while an aircraft module is
  /// active. Returns X-Plane's next-call interval (0 to stop).
  float mainTick(float elapsed);
  /// Runs every frame while active for smooth volume fades, PA power cut-outs,
  /// and per-frame aircraft announcement silencing. Returns -1.0f to stay
  /// per-frame, or 0 to stop.
  float audioTick(float elapsed);

  ui::UiModel* model() { return enabled_ ? &model_ : nullptr; }
  /// Called by the window before drawing. While dormant no flight loop runs,
  /// so this polls finished pack scans and refreshes the model; while active it
  /// flushes pending UI-triggered changes and updates `ageSec` for timer
  /// interpolation.
  void uiRefresh();

 private:
  App();
  void scheduleDetection(float seconds);
  void activate(AircraftModule& module, const LoadedAircraft& aircraft,
                const Recognition& recognition);
  /// Stops the purser and goes dormant. When `aircraftGone` is true, the
  /// aircraft is unloading or reloading so its handles are stale and cabin
  /// actions skip restoring aircraft options (docs/ARCHITECTURE.md § 4,
  /// rule 4).
  void deactivate(const char* why, bool aircraftGone = false);
  /// Applies cabin crew actions and pending aircraft chimes
  /// (docs/VP_SPEC.md § 4.7).
  void runCabinActions();
  void enterSafeMode();
  void updateMenu();
  void loadSettingsFile();
  void saveSettingsFile();
  /// Pushes settings cached by other subsystems (log level and `DecodeCache`
  /// muffle, PA aging, and shaping).
  void applySettings();
  void refreshModel();

  void startScan();
  void pollScan();
  void updateAircraftType();
  void resolvePackNow(const char* why);
  SelectContext selectContext() const;
  /// Stops audio and resets flight state so the purser re-infers the flight
  /// (docs/VP_SPEC.md § 4.4).
  void resetFlight(const char* why);
  void trackRefuel();
  /// Resets the flight if position jumps more than 1 NM in one tick (teleport
  /// or situation load).
  void trackPosition();
  void recordTrace();
  void onObservedCommand(const ObservedCommand& command);
  std::string flyingIcao() const;

  // Directories, all with a trailing path separator.
  std::string xpRoot_, pluginsDir_, outputDir_, prefsDir_;
  std::string settingsPath_;
  /// Legacy `FXAnnounce.ini`, read once when `Xnounce.ini` does not exist yet
  /// (docs/ARCHITECTURE.md § 5.1).
  std::string legacySettingsPath_;

  SettingsStore store_;
  Settings& settings_ = store_.core();
  ui::UiModel model_;

  bool enabled_ = false;
  /// True while a supported aircraft is loaded and the purser is running.
  bool active_ = false;
  bool muted_ = false;
  /// True when `[Overwater]` files are eligible on this flight
  /// (docs/VP_SPEC.md § 3.1, D-2).
  bool overwater_ = false;

  AircraftModules modules_;
  AircraftModule* module_ = nullptr;  ///< Non-owning pointer into `modules_`,
                                      ///< or nullptr while dormant.
  LoadedAircraft aircraft_;           ///< Active supported aircraft.
  LoadedAircraft loaded_;             ///< Any loaded aircraft (for dormant UI).
  std::string dormantNote_;           ///< Reason a recognised aircraft is
                                      ///< dormant.
  AircraftType type_;

  XpCommon common_;
  SimState sim_;
  Recorder recorder_;
  /// Last raw aircraft values written to the trace, for change-only logging.
  std::map<std::string, std::string> rawLast_;
  double rawAt_ = -1;
  /// Set by UI or command actions so the next draw refreshes immediately
  /// instead of waiting for the 4 Hz flight loop.
  bool modelDirty_ = false;
  /// `TestSound` index queued for the next main tick, or -1 when none.
  int pendingTest_ = -1;
  /// `simSeconds()` when the model was last built, or -1 if never.
  double modelAt_ = -1;

  PackService packs_;
  SimbriefSource sbh_;
  FlightPlanService plans_{sbh_, settings_};

  // Member order matters: destroyed in reverse (`purser_`, `player_`, `cache_`)
  // because each holds a reference to the previous.
  std::unique_ptr<DecodeCache> cache_;
  std::unique_ptr<Player> player_;
  std::unique_ptr<Purser> purser_;

  /// Translates purser stage into desired cabin actions (docs/VP_SPEC.md
  /// § 4.7).
  CabinCrew crew_;
  RefuelDetector refuel_;
  bool havePos_ = false;
  double lastLat_ = 0, lastLon_ = 0;
  /// Previous `packLocked()` state to detect unlocking on a new flight.
  bool packWasLocked_ = false;
  /// True while X-Plane is in replay and Xnounce sleeps
  /// (docs/VP_SPEC.md § 4.4).
  bool inReplay_ = false;

  /// True if the window was open when going dormant, so it reopens on the next
  /// supported aircraft.
  bool hiddenWhenDormant_ = false;
  /// `.acf` path already logged as recognised-but-unsupported, to log once.
  std::string unsupportedLogged_;
  /// True when the legacy FXAnnounce plugin is enabled; Xnounce stays dormant
  /// so both plugins do not play announcements (docs/ARCHITECTURE.md § 5.1).
  bool oldPlugin_ = false;

  XPLMFlightLoopID detectLoop_ = nullptr;
  XPLMFlightLoopID mainLoop_ = nullptr;
  XPLMFlightLoopID audioLoop_ = nullptr;
  PaPowerCut powerCut_;
  double detectUntil_ = 0;

  Commands commands_;
};

}  // namespace xn
