/// @file
/// Zibo / LevelUp 737 cabin actions (docs/VP_SPEC.md § 4.7): doors,
/// airstairs, cabin lights, Zibo's cabin chime, and silencing the aircraft's
/// own cabin crew announcements (LevelUp via X-Plane's FMOD Studio; Zibo via
/// its crew volume dataref).
///
/// Decision logic lives in `zibo737_crew` (pure); this class reads the 737's
/// datarefs, invokes commands, and writes options on the main thread from the
/// main flight loop only (docs/ARCHITECTURE.md § 4, rule 4). Datarefs and
/// commands are listed in docs/aircraft/zibo737.md § 4 and § 6.
#pragma once

#include <XPLMUtilities.h>

#include <map>
#include <memory>
#include <string>
#include <vector>

#include "aircraft/actions.h"
#include "aircraft/zibo737/zibo737_crew.h"
#include "aircraft/zibo737/zibo737_options.h"
#include "audio/fmod_events.h"
#include "core/cabin_crew/option_hold.h"
#include "sim/dataref.h"

namespace xn::zibo737 {

class Actions : public CabinActions {
 public:
  /// `options` must outlive `Actions`.
  explicit Actions(const Options& options);
  Actions(const Actions&) = delete;
  Actions& operator=(const Actions&) = delete;

  /// Resolves datarefs and commands and determines which actions the loaded
  /// aircraft supports.
  /// @param zibo True on Zibo (supports crew volume hold and native chime);
  ///        false on LevelUp (uses FMOD event muting and X-Plane's chime).
  void activate(bool zibo);
  /// Clears handles after the aircraft unloads; caller must call `release()`
  /// first.
  void deactivate();

  std::vector<ActionStatus> status() const override;
  bool anyOn() const override;
  std::string announcementNote() const override;
  void tick(const CabinPlan& plan, const SimState& s) override;
  void newFlight() override;
  void everyFrame(double t) override;
  void soundBanksUnloading() override;
  bool aircraftSpeaking() const override;
  bool ownChime() const override;
  void chime() override;
  void release(bool aircraftGone) override;
  std::vector<CheckRow> checks() const override;
  void tryCheck(int row) override;

 private:
  /// Aircraft option held at 0 while crew announcements are silenced.
  struct Held {
    const char* what;  ///< Log label, e.g. "crew announcements volume".
    DataRef ref;
    OptionHold hold{0};
    bool zibOnly = false;
  };
  /// One row of the Aircraft check.
  struct Check {
    enum Kind { DoorRow, Stairs, Light, Chime, Option } kind;
    int index = 0;  ///< Door index, light-table index, or `held_` index.
  };
  struct Tried {
    int row = -1;
    bool live = false;  ///< Still waiting for the item to settle.
    std::string before;
    double at = 0,
           settle = 0;  ///< Trigger time and settle duration, in sim seconds.
    std::string result;
  };

  bool doorsOn() const { return options_.actDoors && doorsOk_; }
  bool lightsOn() const { return options_.actLights && lightsOk_; }
  bool chimeOn() const { return options_.actChime && chimeOk_; }
  bool silenceOn() const { return active_ && options_.silenceAircraftPa; }
  CrewReadings readings() const;
  /// Runs an aircraft command once. False when the aircraft hasn't got it.
  bool run(const std::string& name);
  bool has(const std::string& name) const;
  std::string reading(const Check& c) const;
  void runCheck(int row, double t);

  const Options& options_;
  bool active_ = false;
  bool zibo_ = false;
  Crew crew_;
  bool doorsOk_ = false, lightsOk_ = false, chimeOk_ = false;
  std::string doorsWhy_, lightsWhy_, chimeWhy_;

  DataRef door_[kDoorCount];
  DataRef stairsHidden_{"laminar/B738/airstairs_hide"};
  DataRef stairsRatio_{"laminar/B738/door/airstair_ratio"};
  DataRef paxLighting_{"737x/cabin/set_pax_lighting"};
  DataRef autoFlight_{"laminar/B738/tab/auto_flight"};
  DataRef cargoLoading_{"laminar/b738/fmodpack/fmod_play_cargo"};
  DataRef callChime_{"laminar/b738/fmodpack/call_chime"};
  Held held_[1];
  /// The LevelUp's cabin crew events, silenced through FMOD; null on the
  /// Zibo or when X-Plane's FMOD Studio can't be reached (`fmodWhy_`).
  std::unique_ptr<FmodEvents> fmod_;
  std::string fmodWhy_;
  bool silencing_ =
      false;  ///< Last logged silencing state, to log transitions once.

  std::map<std::string, XPLMCommandRef> commands_;
  std::vector<Check> checkList_;
  int pendingCheck_ = -1;
  Tried tried_;
  double now_ = 0;
};

}  // namespace xn::zibo737
