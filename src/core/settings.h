/// @file
/// The user's settings and how they are stored.
///
/// `Settings` holds every setting that applies to all aircraft. Settings that
/// only one aircraft has (which knob index, which switch) belong to that
/// aircraft's module (`src/aircraft/options.h`).
///
/// One list of `SettingDef` describes each setting once: its ini section and
/// key, the label and help text of the Settings tab, its range and the
/// variable that holds it. Loading, saving and the Settings tab all walk that
/// list, so a new setting is one new entry.
///
/// Values marked *(tunable)* in docs/VP_SPEC.md are these settings.
#pragma once

#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "core/ini.h"

namespace xn {

/// Version of the settings layout, written to `[general] settings_version`.
/// Raise it when a default or a key changes its meaning, and upgrade old
/// files in `migrateSettings`.
constexpr int kSettingsVersion = 3;

/// Settings shared by all aircraft. Times are seconds unless the name says
/// otherwise.
struct Settings {
  int settingsVersion = kSettingsVersion;
  bool enabled = true;
  float masterVolume = 1.0f;
  /// Extra folders with Airline Packs, separated by ';'.
  std::string packPaths;
  int logLevel = 2;  ///< 0 errors, 1 warnings, 2 info, 3 debug.
  bool recorder = false;
  /// Set by hand in the file (`[general] reset = yes`): the next start puts
  /// every setting back to its default and clears it (docs/ARCHITECTURE.md
  /// § 5).
  bool resetRequested = false;

  // Hearing the cabin in the cockpit (docs/VP_SPEC.md § 4.5)
  bool realisticHearing = true;
  float paVolume = 1.0f;
  /// Level of the muffled voice through the closed cockpit door.
  float hearingFloor = 0.10f;
  /// Level of the clear voice through a fully open cockpit door.
  float doorLeak = 0.6f;
  /// Low-pass the cabin behind the closed door. Off: one plain voice that
  /// never goes below `hearingFloor`.
  bool muffle = true;
  float muffleCutoffHz = 800;
  float exteriorGain = 0.0f;
  float musicVolume = 0.6f;
  float interphoneVolume = 1.0f;
  /// Level of the cockpit call buzzer. The ini key still says "chime".
  float chimeVolume = 0.8f;
  /// How the cabin PA sounds (docs/VP_SPEC.md § 4.6): 0 Modern, 1 Worn, 2 Old,
  /// 3 Random per airframe.
  int paPreset = 0;
  /// The PA and the music drop out for a moment on an AC power transfer.
  bool paCutout = true;
  /// Raise recordings quieter than the target loudness; never lower louder
  /// ones (docs/VP_SPEC.md § 4.6).
  bool boostQuiet = false;
  /// How worn the Worn and Old PA presets sound, 0 (Modern) to 1 (the most
  /// worn) (docs/VP_SPEC.md § 4.6).
  float paWear = 0.7f;
  /// The PA sounds like a cabin's ceiling speakers: body, stereo reflections
  /// and a small room (docs/VP_SPEC.md § 4.6).
  bool cabinAcoustics = true;
  /// The distance between the rows of ceiling speakers in the cabin
  /// (docs/VP_SPEC.md § 4.5).
  float speakerPitchM = 2.0f;
  int paBus = 7;          ///< X-Plane audio bus: 7 is the interior.
  int interphoneBus = 2;  ///< X-Plane audio bus: 2 is the pilot headset.
  /// Take the door opening from the aircraft's own door sound blend when it
  /// has one.
  bool useAircraftDoorBlend = true;
  /// Scale every sound by the aircraft's own interior volume when the
  /// aircraft asks for that.
  bool followAircraftVolume = true;

  // Tags (docs/VP_SPEC.md § 3.1)
  /// Custom tags switched on when a satellite antenna is fitted
  /// (docs/VP_SPEC.md, D-5).
  std::string satcomTags = "WiFi,USB";
  bool overwaterDefault = false;

  /// A pilots' signal shortens the cabin check to this (docs/VP_SPEC.md
  /// § 4.3a).
  float expediteSeconds = 15;
  /// Prepare the next leg after deboarding (docs/VP_SPEC.md, D-26).
  bool turnaround = false;
  /// Boarding music before boarding, while the cabin is prepared
  /// (docs/VP_SPEC.md, D-36).
  bool preboardMusic = false;

  // The SimBrief plan (docs/VP_SPEC.md § 4.1a, § 4.2a)
  /// The flight plan is used when its origin is this close.
  float ofpOriginNm = 5;
  /// How far the aircraft must turn back before Status says "returning".
  float ofpReturnNm = 10;
  /// A flight that took off is back at its origin after this long on the ground
  /// near it below 30 kt (docs/VP_SPEC.md § 4.2a).
  float ofpBackAtOriginS = 60;
  /// The doors close this long before the ETD at the earliest
  /// (docs/VP_SPEC.md § 4.1b).
  float endBeforeEtdS = 600;
  /// An ETD further than this from X-Plane's clock means the clock isn't set
  /// to the flight's time: the plan isn't used for timing
  /// (docs/VP_SPEC.md § 4.1a).
  float maxWaitMin = 180;

  // Timing (docs/VP_SPEC.md § 4.1)
  float checkMultiplier = 1.0f;
  float welcomeMin = 120, welcomeMax = 360;
  /// Base boarding duration in `(base + perPax * pax) * typeFactor`
  /// (docs/VP_SPEC.md § 4.1b).
  float boardingBaseS = 300;
  float boardingPerPaxS = 6;
  float boardingMinS = 300;
  /// Cabin preparation before boarding, times the type factor: counts only
  /// in the start-by hint (docs/VP_SPEC.md § 4.1a).
  float boardingPrepS = 300;
  /// Assumed refuelling rate for the boarding estimate (docs/VP_SPEC.md
  /// § 4.1b).
  float refuelTruckKgs = 10;
  /// Assumed cargo loading rate for the boarding estimate
  /// (docs/VP_SPEC.md § 4.1b).
  float cargoRateKgs = 2.5f;
  /// Two NO SMOKING flicks within this time start boarding
  /// (docs/VP_SPEC.md § 4.1a).
  float nsDoubleFlickS = 20;
  /// A Turbulence call comes at most once per this time
  /// (docs/VP_SPEC.md § 4.3a).
  float turbulenceCooldownS = 120;
  /// DepartureDelayed comes this long after the ETD while still boarding
  /// (docs/VP_SPEC.md § 4.1b, D-35).
  float delayCallAfterS = 600;
  float armDoorsWait = 120;
  /// Minimum delay after ArmDoors before the safety briefing can start
  /// (docs/VP_SPEC.md, D-22).
  float preSafetyDelay = 60;
  /// Random delay range after the aircraft first moves before starting the
  /// safety briefing (docs/VP_SPEC.md, D-22).
  float preSafetyAfterMoveMin = 20, preSafetyAfterMoveMax = 40;
  /// Longest time the NO SMOKING signs are off in a "flick"
  /// (docs/VP_SPEC.md § 4.2).
  float nsFlickMaxS = 10;
  float chainGap = 4;
  float afterTakeoffMin = 20, afterTakeoffMax = 60;
  float cabinServiceMin = 180, cabinServiceMax = 600;
  float descentMin = 30, descentMax = 90;
  float landingReadyAglFt = 10000;
  float landingDropAglFt = 1000;
  float afterLandingFallback = 120;
  float deboardFallback = 90;
  float deboardPerPax = 1.2f;
  float deboardMin = 60;
  float seatbeltDebounce = 5;
  float interphoneRetry = 30;
  int interphoneRetries = 3;
  float refuelRateKgs = 2.0f;
  /// A faster rise is an instant fuel load, not refuelling.
  float refuelMaxKgs = 150.0f;
  float darkSunDeg = 0.0f;
  /// The flight phase is estimated when the FMS still reads PreFlight this
  /// long after lift-off (docs/VP_SPEC.md, D-20).
  float fmsEstimateAfterS = 30;

  /// Announcement types the user switched off, by their Fenix names.
  std::set<std::string> disabledEvents;

  bool windowVisible = false;
  int winLeft = 0, winTop = 0, winRight = 0, winBottom = 0;
  float fontScale = 1.0f;
  /// Tab id as in docs/ARCHITECTURE.md § 7. Id 4 was the Inspector.
  int tab = 0;
  bool colorBlind = false;
  int theme = 0;  ///< 0 Dark, 1 White.
  bool showTimeline = true;
  bool showLog = false;

  /// Case-insensitive check against `disabledEvents` (Fenix type names).
  bool eventEnabled(std::string_view type) const;
};

enum class SettingType { Bool, Int, Float, String };

/// The pages of the Settings tab. They are independent of the ini sections.
/// `Aircraft` shows the settings of the loaded aircraft's module.
enum class SettingPage {
  Announcements,
  Sound,
  Boarding,
  Timing,
  Aircraft,
  Display,
  Advanced,
  Count
};
constexpr int kSettingPageCount = static_cast<int>(SettingPage::Count);
/// The page's name in the sidebar. The Aircraft page is shown under the
/// loaded aircraft's own name instead (docs/ARCHITECTURE.md § 7).
const char* settingPageName(SettingPage p);

/// One setting: where it is stored, how the Settings tab shows it and the
/// variable that holds it.
struct SettingDef {
  const char* section = "";
  const char* key = "";
  const char* label = "";
  const char* help = "";
  SettingType type = SettingType::Bool;
  /// Range of a number. Not clamped when `max <= min`.
  float min = 0, max = 0;
  /// Bound storage pointer (`b`, `i`, `f`, or `s`, matching `type`). Points
  /// into a `Settings` or aircraft-module options struct and must outlive the
  /// definition.
  bool* b = nullptr;
  int* i = nullptr;
  float* f = nullptr;
  std::string* s = nullptr;
  /// Stored but not shown: the window position and the like.
  bool hidden = false;
  SettingPage page = SettingPage::Advanced;
  /// Aircraft module id (e.g. "toliss") for aircraft-specific settings; empty
  /// for shared settings.
  const char* group = "";
  /// Display name (e.g. "ToLiss") paired with `group`; empty for shared
  /// settings.
  const char* groupName = "";
  /// INI value names for an integer choice setting (indexed by value).
  std::vector<const char*> choices;
  /// UI combo-box labels corresponding to `choices`.
  std::vector<const char*> choiceLabels;
  /// A volume with a Test button: which sound it plays (`TestSound`), or -1.
  int test = -1;
};

/// The sounds of the Test buttons beside the volume sliders
/// (docs/ARCHITECTURE.md § 7).
enum class TestSound : int { Pa = 0, Music = 1, Interphone = 2, Chime = 3 };

/// Builders for `SettingDef`, one per kind of value. An aircraft module uses
/// them to declare its own settings.
namespace setting {
SettingDef flag(const char* sec, const char* key, const char* label,
                const char* help, bool* value, bool hidden = false);
SettingDef integer(const char* sec, const char* key, const char* label,
                   const char* help, int* value, float lo, float hi,
                   bool hidden = false);
SettingDef number(const char* sec, const char* key, const char* label,
                  const char* help, float* value, float lo, float hi);
SettingDef text(const char* sec, const char* key, const char* label,
                const char* help, std::string* value);
SettingDef choice(const char* sec, const char* key, const char* label,
                  const char* help, int* value, std::vector<const char*> names,
                  std::vector<const char*> labels);
}  // namespace setting

/// The definitions of the shared settings, bound to `s`.
std::vector<SettingDef> coreSettingDefs(Settings& s);

/// Reads every defined value that the ini has. Unknown keys are ignored, a
/// value that can't be read keeps the variable as it is, numbers are clamped
/// to their range.
void loadSettingDefs(const Ini& ini, const std::vector<SettingDef>& defs);
/// Writes every defined value. Other content of the ini is kept.
void storeSettingDefs(const std::vector<SettingDef>& defs, Ini& ini);

/// Loads the shared settings, including the switched-off announcements and
/// the keys of older versions, and repairs values that contradict each other.
void loadSettings(const Ini& ini, Settings& s);
/// Stores the shared settings. Other content of the ini is kept.
void storeSettings(const Settings& s, Ini& ini);
/// Replaces defaults that an older version got wrong, in a file that still
/// has them. Call it once after loading a whole file. Returns a line for the
/// log for each value it changed.
std::vector<std::string> migrateSettings(const Ini& ini, Settings& s);
/// The `settings_version` an ini was written with. Files from before 0.2.1
/// have none and count as 1.
int settingsVersionOf(const Ini& ini);

/// The value of a setting as the ini stores it: yes/no, a choice's name or a
/// number.
std::string formatSettingValue(const SettingDef& d);
/// Shared settings an older version had and this one doesn't, as (section,
/// key). They are removed from the file (1.0.0-rc.5 dropped the boarding
/// schedule's keys, for example).
std::vector<std::pair<std::string, std::string>> removedSettingKeys();
/// The settings file's text: a header that says how to edit it, then every
/// setting in the order of the Settings pages, each with a comment (label,
/// help, its values or range, its default), the switched-off announcements,
/// and last the keys of `ini` that no definition knows (docs/ARCHITECTURE.md
/// § 5). `defaults` are the same definitions, in the same order, bound to
/// default values.
std::string writeDocumentedIni(const std::vector<SettingDef>& defs,
                               const std::vector<SettingDef>& defaults,
                               const Ini& ini);

}  // namespace xn
