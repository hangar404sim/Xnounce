#include "core/settings.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

#include "core/announcement.h"
#include "core/strings.h"

namespace xn {

bool Settings::eventEnabled(std::string_view type) const {
  for (const auto& e : disabledEvents)
    if (iequals(e, type)) return false;
  return true;
}

namespace setting {

namespace {
SettingDef base(const char* sec, const char* key, const char* label,
                const char* help, SettingType type, float lo = 0,
                float hi = 0) {
  SettingDef d;
  d.section = sec;
  d.key = key;
  d.label = label;
  d.help = help;
  d.type = type;
  d.min = lo;
  d.max = hi;
  return d;
}
}  // namespace

SettingDef flag(const char* sec, const char* key, const char* label,
                const char* help, bool* value, bool hidden) {
  SettingDef d = base(sec, key, label, help, SettingType::Bool);
  d.b = value;
  d.hidden = hidden;
  return d;
}

SettingDef integer(const char* sec, const char* key, const char* label,
                   const char* help, int* value, float lo, float hi,
                   bool hidden) {
  SettingDef d = base(sec, key, label, help, SettingType::Int, lo, hi);
  d.i = value;
  d.hidden = hidden;
  return d;
}

SettingDef number(const char* sec, const char* key, const char* label,
                  const char* help, float* value, float lo, float hi) {
  SettingDef d = base(sec, key, label, help, SettingType::Float, lo, hi);
  d.f = value;
  return d;
}

SettingDef text(const char* sec, const char* key, const char* label,
                const char* help, std::string* value) {
  SettingDef d = base(sec, key, label, help, SettingType::String);
  d.s = value;
  return d;
}

SettingDef choice(const char* sec, const char* key, const char* label,
                  const char* help, int* value, std::vector<const char*> names,
                  std::vector<const char*> labels) {
  SettingDef d = base(sec, key, label, help, SettingType::Int, 0,
                      static_cast<float>(names.size() - 1));
  d.i = value;
  d.choices = std::move(names);
  d.choiceLabels = std::move(labels);
  return d;
}

}  // namespace setting

namespace {

// Shared settings in the order written to a new ini file and shown on each
// page.
std::vector<SettingDef> buildDefs(Settings& s) {
  using namespace setting;
  return {
      integer("general", "settings_version", "", "", &s.settingsVersion, 0, 0,
              true),
      flag("general", "reset", "Reset to defaults",
           "Set to yes by hand while X-Plane is closed: the next start puts "
           "every setting back to its default (except the window's place, "
           "tab, theme and text size) and sets this back to no.",
           &s.resetRequested, true),
      flag("general", "enabled", "Announcements enabled",
           "Master switch for automatic announcements.", &s.enabled),
      number("general", "master_volume", "Master volume",
             "Scales every sound Xnounce plays.", &s.masterVolume, 0, 2),
      text("general", "pack_paths", "Extra pack folders",
           "Additional folders that contain Airline Packs, separated by ';'. "
           "Resources/plugins/AirlinePacks is always scanned.",
           &s.packPaths),
      flag(
          "ui", "show_log", "Show log",
          "Shows the Log tab (with the live sim inputs) and, on the Packs tab, "
          "what would play "
          "now and why.",
          &s.showLog),
      integer("general", "log_level", "Log detail",
              "0 errors, 1 warnings, 2 info, 3 debug (Xnounce.log).",
              &s.logLevel, 0, 3),
      flag("general", "recorder", "Record flight trace",
           "Writes the sim state and purser events to "
           "Output/Xnounce/*.xntrace.csv for debugging.",
           &s.recorder),

      number("hearing", "pa_volume", "PA volume", "Cabin announcement volume.",
             &s.paVolume, 0, 2),
      number("hearing", "music_volume", "Boarding music volume",
             "Boarding music level in the cabin.", &s.musicVolume, 0, 2),
      number("hearing", "interphone_volume", "Interphone volume",
             "Cabin-to-cockpit call level (times the CAB knob).",
             &s.interphoneVolume, 0, 2),
      number("hearing", "chime_volume", "Cockpit call buzzer",
             "Level of the buzzer when the cabin calls the cockpit.",
             &s.chimeVolume, 0, 2),
      number("hearing", "exterior_gain", "Exterior level",
             "Level of cabin PA in external views.", &s.exteriorGain, 0, 1),
      flag("hearing", "realistic", "Realistic hearing",
           "On: cabin PA is heard muffled through the closed cockpit door, "
           "clear "
           "through the open door, the ACP PA knob "
           "or from the cabin. Off: always at full PA volume.",
           &s.realisticHearing),
      flag(
          "hearing", "muffle", "Muffle through the door",
          "On: through the closed door the PA sounds muffled (low-passed), and "
          "clear when the door opens, the PA knob is "
          "pulled or you are in the cabin. Off: one unfiltered sound, never "
          "below the closed-door level.",
          &s.muffle),
      number("hearing", "floor", "Through the closed door",
             "Level of cabin PA in the cockpit with the door closed and the PA "
             "knob "
             "in. Announcements never go below it.",
             &s.hearingFloor, 0, 1),
      number("hearing", "door_leak", "Cockpit door leak",
             "Level heard through a fully open cockpit door.", &s.doorLeak, 0,
             1),
      number(
          "hearing", "muffle_cutoff_hz", "Muffle cutoff (Hz)",
          "Low-pass cutoff of the muffled sound. Lower is duller. Applies to "
          "sounds loaded after the change.",
          &s.muffleCutoffHz, 200, 4000),
      flag("hearing", "use_toliss_door_blend", "Door leak from ToLiss",
           "Use ToLiss's own cockpit-door sound blend for the door leak "
           "(otherwise the door angle). ToLiss only.",
           &s.useAircraftDoorBlend),
      flag("hearing", "follow_toliss_volume", "Follow ToLiss volume",
           "When ToLiss's ISCS 'Ovrd XP Int/Ext Vol' is on, scale every cabin "
           "sound by ToLiss's internal volume. Needs "
           "the override dataref (Settings > ToLiss > Volume override "
           "dataref). ToLiss only.",
           &s.followAircraftVolume),
      choice("hearing", "pa_system", "PA system",
             "How the cabin loudspeakers sound. Modern plays the recordings "
             "as they are. Worn and Old add a small speaker's tinny sound, "
             "hiss, hum, crackle and, on Old, dropouts and a burst of "
             "feedback. Random picks one per airframe (by tail number), so "
             "each aircraft keeps its PA. Applies to sounds loaded after the "
             "change.",
             &s.paPreset, {"modern", "worn", "old", "random"},
             {"Modern", "Worn", "Old", "Random per airframe"}),
      number("hearing", "pa_wear", "PA wear",
             "How worn the Worn and Old PA systems sound: 0 % is a clean "
             "(Modern) PA, 100 % the most worn. Applies to sounds loaded "
             "after the change.",
             &s.paWear, 0, 1),
      flag("hearing", "pa_cutout", "Cut out on power transfer",
           "The PA and the music go silent for one to two seconds when the "
           "aircraft's AC power moves to another source (ground power, APU, "
           "engine generators) or is lost for a moment, as on the real "
           "aircraft.",
           &s.paCutout),
      flag("hearing", "boost_quiet", "Boost quiet audio",
           "Raises announcements that were recorded quieter than the others "
           "(and quiet boarding music), so a pack's quiet recordings are not "
           "lost. Louder recordings are never lowered. Off: every recording "
           "plays at its own level. Applies to sounds loaded after the change.",
           &s.boostQuiet),
      flag("hearing", "cabin_acoustics", "Cabin acoustics",
           "The PA sounds like a cabin's ceiling speakers rather than a small "
           "speaker at the ear: some body, the reflections of speakers spread "
           "along the cabin in stereo, and a small room. Applies to sounds "
           "loaded after the change.",
           &s.cabinAcoustics),
      number("hearing", "speaker_pitch_m", "Ceiling speaker spacing (m)",
             "In the cabin the PA is louder near a row of ceiling speakers and "
             "quieter between rows and towards the galleys. This is the "
             "distance between rows.",
             &s.speakerPitchM, 0.5f, 10),
      integer("hearing", "pa_bus", "PA audio bus",
              "X-Plane audio bus for cabin PA and music. 7 = interior "
              "(default), 8 = "
              "UI.",
              &s.paBus, 0, 10),
      integer(
          "hearing", "interphone_bus", "Interphone audio bus",
          "X-Plane audio bus for the interphone and the call buzzer. 2 = pilot "
          "headset (default), 7 = interior.",
          &s.interphoneBus, 0, 10),

      number("cabin", "expedite_s", "Quick cabin check (s)",
             "A NO SMOKING flick after ArmDoors, a cabin call after the "
             "descent starts, or an early line-up or seats-for-landing "
             "signal shortens the cabin safety check to this (Fenix).",
             &s.expediteSeconds, 0, 120),
      flag("cabin", "preboard_music", "Music before boarding",
           "Plays the boarding music while the cabin is prepared, before "
           "boarding starts: from when the 737 EFB's Airside Services starts, "
           "otherwise once there is AC power with a door open at the gate. "
           "It plays on into boarding.",
           &s.preboardMusic),
      flag(
          "cabin", "turnaround", "Turnaround",
          "On: after deboarding the purser prepares the next leg at this gate. "
          "Off: the flight is complete after "
          "deboarding; a new SimBrief OFP from this airport, a situation load "
          "or "
          "an aircraft reload starts the next one.",
          &s.turnaround),
      number("boarding", "ofp_origin_nm", "OFP origin distance (NM)",
             "A SimBrief plan is used only when its origin airport is this "
             "close to "
             "the aircraft.",
             &s.ofpOriginNm, 1, 50),
      number(
          "boarding", "ofp_return_nm", "Returning to the origin (NM)",
          "In flight, the Status shows 'returning' once the aircraft is this "
          "much closer to the OFP origin than at its "
          "farthest and this much farther from the destination than at its "
          "closest.",
          &s.ofpReturnNm, 1, 200),
      number("boarding", "ofp_back_at_origin_s", "Back at the origin after (s)",
             "After takeoff thrust, the aircraft counts as back at the OFP "
             "origin (a rejected takeoff, or a return to the stand) only after "
             "this long on the ground near it below 30 kt.",
             &s.ofpBackAtOriginS, 0, 600),
      number("boarding", "end_before_etd_s", "Doors close before ETD (s)",
             "With a SimBrief plan, the doors close (BoardingComplete) this "
             "long before the ETD at the earliest. When everyone is aboard "
             "sooner, the cabin waits with the music; when loading takes "
             "longer, it is a delay.",
             &s.endBeforeEtdS, 0, 3600),
      number("boarding", "max_wait_min", "Clock check (min)",
             "A SimBrief ETD further than this from the X-Plane clock means "
             "the clock isn't set to the flight's time: the plan still picks "
             "the Airline Pack but doesn't time the doors.",
             &s.maxWaitMin, 30, 720),

      text("tags", "satcom_tags", "SatCom custom tags",
           "Custom tags switched on when the ToLiss SatCom antenna is fitted "
           "(comma-separated).",
           &s.satcomTags),
      flag("tags", "overwater_default", "Overwater by default",
           "Starting value of the per-flight Overwater toggle when the livery "
           "doesn't set it.",
           &s.overwaterDefault),

      number("timing", "check_multiplier", "Cabin check duration x",
             "Scales every simulated cabin check.", &s.checkMultiplier, 0.1f,
             3),
      number("timing", "welcome_min_s", "Welcome interval min (s)",
             "Shortest gap between boarding welcomes.", &s.welcomeMin, 30, 900),
      number("timing", "welcome_max_s", "Welcome interval max (s)",
             "Longest gap between boarding welcomes.", &s.welcomeMax, 30, 1200),
      number("timing", "boarding_base_s", "Boarding base time (s)",
             "Boarding the passengers takes this plus the per-passenger time, "
             "times the aircraft type factor (+/- 15 %).",
             &s.boardingBaseS, 0, 3600),
      number("timing", "boarding_per_pax_s", "Boarding per passenger (s)",
             "Boarding time per passenger.", &s.boardingPerPaxS, 0, 60),
      number("timing", "refuel_truck_kgs", "Refuelling rate (kg/s)",
             "The fuel still to load (SimBrief ramp fuel minus the fuel on "
             "board) comes at this rate; boarding can't end before it is in.",
             &s.refuelTruckKgs, 1, 100),
      number("timing", "cargo_rate_kgs", "Cargo loading rate (kg/s)",
             "The cargo (the aircraft's, else the SimBrief freight) is loaded "
             "at this rate; boarding can't end before it is in.",
             &s.cargoRateKgs, 0.5f, 50),
      number("timing", "boarding_min_s", "Shortest boarding (s)",
             "Loading never takes less than this.", &s.boardingMinS, 30, 3600),
      number("timing", "boarding_prep_s", "Cabin preparation (s)",
             "Cleaning and catering before boarding, times the aircraft type "
             "factor. Counts only in the 'Start boarding by' time.",
             &s.boardingPrepS, 0, 3600),
      number("timing", "ns_double_flick_s", "NO SMOKING twice within (s)",
             "At the gate, NO SMOKING flicked twice within this time (with AC "
             "power) starts boarding.",
             &s.nsDoubleFlickS, 5, 120),
      number("timing", "delay_call_after_s", "Departure delayed call after (s)",
             "While still boarding this long after the ETD, the pack's "
             "DepartureDelayed plays once.",
             &s.delayCallAfterS, 0, 3600),
      number("timing", "arm_doors_wait_s", "Arm doors wait (s)",
             "How long ArmDoors waits for open doors to close.",
             &s.armDoorsWait, 0, 600),
      number(
          "timing", "presafety_delay_s", "Safety briefing after ArmDoors (s)",
          "The safety briefing never starts sooner than this after ArmDoors.",
          &s.preSafetyDelay, 0, 600),
      number(
          "timing", "presafety_after_move_min_s",
          "Safety briefing after pushback min (s)",
          "The safety briefing starts this long after the aircraft first moves "
          "once boarding is complete (minimum).",
          &s.preSafetyAfterMoveMin, 0, 600),
      number("timing", "presafety_after_move_max_s",
             "Safety briefing after pushback max (s)", "... (maximum).",
             &s.preSafetyAfterMoveMax, 0, 600),
      number("timing", "ns_flick_max_s", "NO SMOKING flick (s)",
             "NO SMOKING switched off and on again within this time is the "
             "pilots' signal to the cabin: after ArmDoors a quick cabin check, "
             "taxiing the line-up, in the climb AfterTakeoff, in the cruise "
             "the top of descent, in the descent seats for landing.",
             &s.nsFlickMaxS, 1, 60),
      number("timing", "chain_gap_s", "Gap between calls (s)",
             "Pause between announcements that follow each other.", &s.chainGap,
             0, 30),
      number("timing", "after_takeoff_min_s", "After takeoff min (s)",
             "Delay after acceleration altitude (minimum).", &s.afterTakeoffMin,
             0, 600),
      number("timing", "after_takeoff_max_s", "After takeoff max (s)",
             "Delay after acceleration altitude (maximum).", &s.afterTakeoffMax,
             0, 900),
      number("timing", "cabin_service_min_s", "Cabin service min (s)",
             "Delay after top of climb (minimum).", &s.cabinServiceMin, 0,
             3600),
      number("timing", "cabin_service_max_s", "Cabin service max (s)",
             "Delay after top of climb (maximum).", &s.cabinServiceMax, 0,
             3600),
      number("timing", "descent_min_s", "Descent call min (s)",
             "Delay after the descent starts (minimum).", &s.descentMin, 0,
             900),
      number("timing", "descent_max_s", "Descent call max (s)",
             "Delay after the descent starts (maximum).", &s.descentMax, 0,
             900),
      number(
          "timing", "landing_ready_agl_ft",
          "Cabin secured for landing below (ft AGL)",
          "The landing CabinSecured call waits for the approach phase or this "
          "height.",
          &s.landingReadyAglFt, 1000, 20000),
      number("timing", "landing_drop_agl_ft",
             "Drop landing calls below (ft AGL)",
             "Pending landing calls are dropped below this.",
             &s.landingDropAglFt, 0, 5000),
      number("timing", "after_landing_fallback_s", "After landing fallback (s)",
             "If spoilers or landing lights stay out, the after-landing call "
             "comes "
             "this long after touchdown.",
             &s.afterLandingFallback, 10, 900),
      number(
          "timing", "deboard_fallback_s", "Deboarding fallback (s)",
          "Deboarding starts this long after DisarmDoors when no door opens.",
          &s.deboardFallback, 10, 900),
      number("timing", "deboard_per_pax_s", "Deboarding per passenger (s)",
             "Deboarding time per passenger.", &s.deboardPerPax, 0, 10),
      number("timing", "deboard_min_s", "Deboarding minimum (s)",
             "Shortest deboarding.", &s.deboardMin, 0, 1800),
      number("timing", "turbulence_cooldown_s", "Turbulence call every (s)",
             "A cabin call in the climb or cruise plays Turbulence at most "
             "once per this time.",
             &s.turbulenceCooldownS, 10, 1800),
      number("timing", "seatbelt_debounce_s", "Seatbelt sign debounce (s)",
             "The sign must hold its new state this long.", &s.seatbeltDebounce,
             0, 60),
      number("timing", "interphone_retry_s", "Cabin call retry (s)",
             "Time before an unanswered cabin call buzzes again.",
             &s.interphoneRetry, 5, 120),
      integer("timing", "interphone_retries", "Cabin call retries",
              "Retries before the cabin gives up.", &s.interphoneRetries, 0,
              10),
      number("timing", "refuel_rate_kgs", "Refuel detection (kg/s)",
             "Fuel rising faster than this on the ground = refuelling.",
             &s.refuelRateKgs, 0.1f, 50),
      number("timing", "refuel_max_kgs", "Refuel detection max (kg/s)",
             "Faster rises are instant fuel loads (ISCS), not refuelling.",
             &s.refuelMaxKgs, 5, 2000),
      number("timing", "no_fmgs_after_s", "No-FMGS phase estimate after (s)",
             "If the FMGS phase still reads PreFlight this long after "
             "lift-off, the "
             "phase is estimated.",
             &s.fmsEstimateAfterS, 5, 600),
      number("timing", "dark_sun_deg", "Darkness below sun (deg)",
             "Sun elevation below which the cabin is dimmed.", &s.darkSunDeg,
             -18, 10),

      flag("ui", "visible", "", "", &s.windowVisible, true),
      integer("ui", "win_left", "", "", &s.winLeft, 0, 0, true),
      integer("ui", "win_top", "", "", &s.winTop, 0, 0, true),
      integer("ui", "win_right", "", "", &s.winRight, 0, 0, true),
      integer("ui", "win_bottom", "", "", &s.winBottom, 0, 0, true),
      integer("ui", "tab", "", "", &s.tab, 0, 0, true),
      choice("ui", "theme", "Theme",
             "Dark or White (also the switch in the titlebar).", &s.theme,
             {"dark", "white"}, {"Dark", "White"}),
      number("ui", "font_scale", "Text size", "Scales all text in the window.",
             &s.fontScale, 0.6f, 2.0f),
      flag("ui", "color_blind", "Colour-blind colours",
           "Okabe-Ito colours for played / problem / error.", &s.colorBlind),
      flag("ui", "show_timeline", "Show Timeline",
           "Shows the Timeline tab (also the checkbox in the titlebar).",
           &s.showTimeline),
  };
}

// Maps a shared setting to its Settings tab page; pages mostly follow ini
// sections, with exceptions listed below (docs/ARCHITECTURE.md § 7).
SettingPage pageFor(std::string_view sec, std::string_view key) {
  if (sec == "general") {
    if (key == "enabled") return SettingPage::Announcements;
    if (key == "master_volume") return SettingPage::Sound;
    return SettingPage::Advanced;
  }
  if (sec == "hearing")
    return key == "pa_bus" || key == "interphone_bus" ? SettingPage::Advanced
                                                      : SettingPage::Sound;
  if (sec == "cabin") {
    if (key == "expedite_s") return SettingPage::Timing;
    if (key == "preboard_music") return SettingPage::Boarding;
    return SettingPage::Announcements;
  }
  if (sec == "boarding") return SettingPage::Boarding;
  if (sec == "tags") return SettingPage::Announcements;
  if (sec == "timing") {
    for (const char* k : {"welcome_min_s", "welcome_max_s", "boarding_base_s",
                          "boarding_per_pax_s", "refuel_truck_kgs",
                          "cargo_rate_kgs", "boarding_min_s", "boarding_prep_s",
                          "ns_double_flick_s", "delay_call_after_s"})
      if (key == k) return SettingPage::Boarding;
    return SettingPage::Timing;
  }
  if (sec == "ui")
    return key == "show_log" ? SettingPage::Advanced : SettingPage::Display;
  return SettingPage::Advanced;
}

std::string formatFloat(float v) {
  char buf[32];
  std::snprintf(buf, sizeof(buf), "%.4g", static_cast<double>(v));
  return buf;
}

}  // namespace

const char* settingPageName(SettingPage p) {
  static const char* names[kSettingPageCount] = {
      "Announcements", "Sound",   "Boarding", "Timing",
      "Aircraft",      "Display", "Advanced"};
  const int k = static_cast<int>(p);
  return k >= 0 && k < kSettingPageCount ? names[k] : "?";
}

std::vector<SettingDef> coreSettingDefs(Settings& s) {
  std::vector<SettingDef> v = buildDefs(s);
  for (SettingDef& d : v) {
    d.page = pageFor(d.section, d.key);
    // The volumes with a Test button (docs/ARCHITECTURE.md § 7).
    const std::string_view k = d.key;
    if (k == "pa_volume") d.test = static_cast<int>(TestSound::Pa);
    if (k == "music_volume") d.test = static_cast<int>(TestSound::Music);
    if (k == "interphone_volume")
      d.test = static_cast<int>(TestSound::Interphone);
    if (k == "chime_volume") d.test = static_cast<int>(TestSound::Chime);
    // Only the ToLiss gives a door sound blend and an interior volume: these
    // two show on the Sound page while a ToLiss is loaded (or none is), not
    // on a 737, where they would do nothing.
    if (k == "use_toliss_door_blend" || k == "follow_toliss_volume")
      d.group = "toliss";
  }
  return v;
}

void loadSettingDefs(const Ini& ini, const std::vector<SettingDef>& defs) {
  for (const SettingDef& d : defs) {
    const std::string* v = ini.get(d.section, d.key);
    if (!v) continue;
    switch (d.type) {
      case SettingType::Bool:
        *d.b = parseBool(*v, *d.b);
        break;
      case SettingType::Int: {
        // A named value first, then a number.
        bool named = false;
        for (size_t k = 0; k < d.choices.size(); ++k)
          if (iequals(trim(*v), d.choices[k])) {
            *d.i = static_cast<int>(k);
            named = true;
          }
        if (named) break;
        char* end = nullptr;
        long n = std::strtol(v->c_str(), &end, 10);
        if (end != v->c_str()) {
          if (d.max > d.min)
            n = std::clamp<long>(n, static_cast<long>(d.min),
                                 static_cast<long>(d.max));
          *d.i = static_cast<int>(n);
        }
        break;
      }
      case SettingType::Float: {
        char* end = nullptr;
        double x = std::strtod(v->c_str(), &end);
        if (end != v->c_str() && std::isfinite(x)) {
          float fx = static_cast<float>(x);
          if (d.max > d.min) fx = std::clamp(fx, d.min, d.max);
          *d.f = fx;
        }
        break;
      }
      case SettingType::String:
        *d.s = *v;
        break;
    }
  }
}

std::string formatSettingValue(const SettingDef& d) {
  switch (d.type) {
    case SettingType::Bool:
      return *d.b ? "yes" : "no";
    case SettingType::Int:
      if (!d.choices.empty())
        return d.choices[static_cast<size_t>(
            std::clamp<int>(*d.i, 0, static_cast<int>(d.choices.size()) - 1))];
      return std::to_string(*d.i);
    case SettingType::Float:
      return formatFloat(*d.f);
    case SettingType::String:
      return *d.s;
  }
  return {};
}

void storeSettingDefs(const std::vector<SettingDef>& defs, Ini& ini) {
  for (const SettingDef& d : defs)
    ini.set(d.section, d.key, formatSettingValue(d));
}

void loadSettings(const Ini& ini, Settings& s) {
  loadSettingDefs(ini, coreSettingDefs(s));
  if (const std::string* v = ini.get("events", "disabled")) {
    s.disabledEvents.clear();
    for (auto& e : splitList(*v)) s.disabledEvents.insert(e);
  }
  s.fontScale = std::clamp(s.fontScale, 0.6f, 2.0f);
  // Tab 4 was the Inspector, removed in 0.3.0.
  if (s.tab == 4 || s.tab < 0 || s.tab > 5) s.tab = 0;
  if (s.welcomeMax < s.welcomeMin) std::swap(s.welcomeMin, s.welcomeMax);
  if (s.refuelMaxKgs < s.refuelRateKgs) s.refuelMaxKgs = s.refuelRateKgs;
}

int settingsVersionOf(const Ini& ini) {
  if (const std::string* v = ini.get("general", "settings_version"))
    return std::atoi(v->c_str());
  return 1;
}

std::vector<std::string> migrateSettings(const Ini& ini, Settings& s) {
  std::vector<std::string> notes;
  if (settingsVersionOf(ini) < 2) {
    // 0.2.0 shipped 0.25 as the closed-door level. A file that still has it
    // gets the level that goes with the muffled voice.
    if (const std::string* v = ini.get("hearing", "floor");
        v && std::fabs(std::strtod(v->c_str(), nullptr) - 0.25) < 1e-6) {
      s.hearingFloor = 0.10f;
      notes.emplace_back(
          "[hearing] floor 0.25 (the old default) -> 0.1 "
          "(through the closed door, muffled)");
    }
  }
  if (settingsVersionOf(ini) < 3) {
    // 1.0.0-rc.5: the clock check became a window around the ETD.
    if (const std::string* v = ini.get("boarding", "max_wait_min");
        v && std::fabs(std::strtod(v->c_str(), nullptr) - 60) < 1e-6) {
      s.maxWaitMin = 180;
      notes.emplace_back(
          "[boarding] max_wait_min 60 (the old default) -> 180 (the clock "
          "check around the ETD)");
    }
    // Even loudness levelled every pack up and down; Boost quiet audio only
    // raises, and is off unless chosen.
    if (ini.get("hearing", "loudness"))
      notes.emplace_back(
          "[hearing] loudness (Even loudness) is now boost_quiet (Boost quiet "
          "audio), off: packs play at their own level");
    if (ini.get("cabin", "boarding_start"))
      notes.emplace_back(
          "[cabin] boarding_start removed: boarding starts on the turnaround "
          "service, a payload change or NO SMOKING flicked twice");
  }
  s.settingsVersion = kSettingsVersion;
  return notes;
}

std::vector<std::pair<std::string, std::string>> removedSettingKeys() {
  return {
      {"cabin", "boarding_start"},
      {"cabin", "boarding_on_call"},
      {"cabin", "boarding_expedite_s"},
      {"timing", "boarding_door_settle_s"},
      {"timing", "boarding_closed_hold_s"},
      {"timing", "turnaround_gap_s"},
      {"boarding", "jitter_s"},
      {"hearing", "loudness"},
  };
}

void storeSettings(const Settings& s, Ini& ini) {
  // The definitions point at variables they may change, so they are bound to
  // a copy.
  Settings copy = s;
  storeSettingDefs(coreSettingDefs(copy), ini);
  ini.set("events", "disabled",
          join(std::vector<std::string>(s.disabledEvents.begin(),
                                        s.disabledEvents.end()),
               ","));
}

namespace {

// Appends `text` as "# "-prefixed lines wrapped to at most 100 columns.
void commentWrapped(std::string& out, const std::string& text) {
  constexpr size_t kWidth = 98;  // 100 minus "# " prefix
  std::string line;
  size_t pos = 0;
  while (pos < text.size()) {
    size_t end = text.find(' ', pos);
    if (end == std::string::npos) end = text.size();
    const std::string word = text.substr(pos, end - pos);
    pos = end + 1;
    if (word.empty()) continue;
    if (!line.empty() && line.size() + 1 + word.size() > kWidth) {
      out += "# " + line + "\n";
      line.clear();
    }
    if (!line.empty()) line += ' ';
    line += word;
  }
  if (!line.empty()) out += "# " + line + "\n";
}

// Returns "Values: yes | no", "Values: ...", "Range: lo to hi", or empty.
std::string valuesText(const SettingDef& d) {
  if (d.type == SettingType::Bool) return "Values: yes | no";
  if (!d.choices.empty()) {
    std::string v = "Values: ";
    for (size_t k = 0; k < d.choices.size(); ++k)
      v += (k ? " | " : "") + std::string(d.choices[k]);
    return v;
  }
  if ((d.type == SettingType::Int || d.type == SettingType::Float) &&
      d.max > d.min)
    return "Range: " + formatFloat(d.min) + " to " + formatFloat(d.max);
  return {};
}

void banner(std::string& out, const std::string& title) {
  out += "\n# ===== " + title + " =====\n";
}

}  // namespace

std::string writeDocumentedIni(const std::vector<SettingDef>& defs,
                               const std::vector<SettingDef>& defaults,
                               const Ini& ini) {
  std::string out =
      "# Xnounce settings\n"
      "#\n"
      "# Xnounce reads this file once when X-Plane starts, and writes it again "
      "whenever a setting\n"
      "# changes in the Xnounce window. You can edit it in a text editor while "
      "X-Plane is closed.\n"
      "# Each setting has a comment above it: what it does, its values or "
      "range, and its default.\n"
      "# To go back to the defaults, set reset = yes under [general] below; "
      "the next start resets\n"
      "# every setting except the window's place, tab, theme and text size. "
      "Keys this version\n"
      "# doesn't use are kept at the end.\n";
  std::string section;  // the section of the last key written
  auto defaultOf = [&](size_t k) -> const SettingDef* {
    const SettingDef& d = defs[k];
    if (k < defaults.size() &&
        std::string_view(defaults[k].section) == d.section &&
        std::string_view(defaults[k].key) == d.key)
      return &defaults[k];
    for (const SettingDef& x : defaults)
      if (std::string_view(x.section) == d.section &&
          std::string_view(x.key) == d.key)
        return &x;
    return nullptr;
  };
  auto key = [&](size_t k, bool documented) {
    const SettingDef& d = defs[k];
    if (section != d.section) {
      section = d.section;
      out += "[" + section + "]\n";
    }
    if (documented) {
      if (*d.label)
        commentWrapped(out, std::string(d.label) +
                                (*d.help ? std::string(": ") + d.help : ""));
      std::string tail = valuesText(d);
      if (const SettingDef* def = defaultOf(k)) {
        const std::string v = formatSettingValue(*def);
        tail += (tail.empty() ? "" : ". ") + std::string("Default: ") +
                (v.empty() ? "(empty)" : v);
      }
      if (!tail.empty()) out += "# " + tail + "\n";
    }
    out += std::string(d.key) + " = " + formatSettingValue(d) + "\n";
    if (documented) out += "\n";
  };

  // The file's own switch first, where it is easy to find.
  banner(out, "This file");
  section.clear();
  for (size_t k = 0; k < defs.size(); ++k)
    if (defs[k].hidden && *defs[k].label) key(k, true);

  // Emit the Settings pages in UI order.
  for (int p = 0; p < kSettingPageCount; ++p) {
    const SettingPage page = static_cast<SettingPage>(p);
    std::string group =
        "\x01";  // Sentinel distinct from any groupName, including "".
    bool any = false;
    for (size_t k = 0; k < defs.size(); ++k) {
      const SettingDef& d = defs[k];
      if (d.hidden || d.page != page) continue;
      if (!any) {
        banner(out, std::string(settingPageName(page)) + " page");
        section.clear();
        any = true;
      }
      if (page == SettingPage::Aircraft && group != d.groupName) {
        group = d.groupName;
        out += "# ----- " + group + " -----\n";
        section.clear();
      }
      key(k, true);
    }
  }

  banner(out, "Announcements switched off");
  out += "[events]\n";
  std::string names;
  for (int k = 0; k < kAnnTypeCount; ++k)
    names +=
        (k ? ", " : "") + std::string(annTypeName(static_cast<AnnType>(k)));
  commentWrapped(out,
                 "Announcements Xnounce never plays, by their Fenix names, "
                 "separated by commas (Settings > Announcements). The names: " +
                     names + ".");
  const std::string* disabled = ini.get("events", "disabled");
  out += "disabled = " + (disabled ? *disabled : std::string()) + "\n";
  section = "events";

  banner(out,
         "Kept by Xnounce (the window's place and tab, the file's version)");
  section.clear();
  for (size_t k = 0; k < defs.size(); ++k)
    if (defs[k].hidden && !*defs[k].label) key(k, false);

  // Preserve unknown keys from other versions or manual edits.
  auto known = [&](std::string_view sec, std::string_view k) {
    if (iequals(sec, "events") && iequals(k, "disabled")) return true;
    for (const SettingDef& d : defs)
      if (iequals(d.section, sec) && iequals(d.key, k)) return true;
    return false;
  };
  bool otherBanner = false;
  for (const auto& [name, sect] : ini.sections()) {
    bool head = false;
    for (const auto& [k, v] : sect) {
      if (known(name, k)) continue;
      if (!otherBanner) {
        banner(out, "Other keys (not used by this version, kept)");
        otherBanner = true;
      }
      if (!head) {
        out += "[" + name + "]\n";
        head = true;
      }
      out += k + " = " + v + "\n";
    }
  }
  return out;
}

}  // namespace xn
