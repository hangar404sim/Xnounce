#include "aircraft/zibo737/zibo737_options.h"

#include <algorithm>

namespace xn::zibo737 {

std::vector<SettingDef> settingDefs(Options& o) {
  using namespace setting;
  std::vector<SettingDef> all;
  for (SettingDef d :
       {number("zibo737", "cockpit_depth_m", "Cockpit depth (m)",
               "The camera counts as in the cabin when it is this far aft of "
               "the pilot's eye point (the cockpit's rear wall).",
               &o.cockpitDepthM, 0.5f, 20),
        number("zibo737", "takeoff_lever", "Takeoff thrust lever",
               "A thrust lever at or above this ratio counts as takeoff "
               "thrust.",
               &o.takeoffLever, 0.5f, 1.0f),
        flag("zibo737", "act_doors", "Cabin crew: doors",
             "The cabin crew closes the doors (stowing the airstairs first) "
             "when boarding is complete, and opens the forward left door for "
             "deboarding. Off: Xnounce never moves a door.",
             &o.actDoors),
        flag("zibo737", "act_lights", "Cabin crew: cabin lights",
             "The cabin crew sets the cabin lights: white bright by day; at "
             "night dimmed for takeoff and landing, the night cruise preset "
             "in flight and white medium for the cabin service.",
             &o.actLights),
        choice("zibo737", "night_cruise_lights", "Night cruise lights",
               "The cabin lights in darkness between takeoff and landing, "
               "when the cabin crew sets the lights.",
               &o.nightCruiseLights, {"cruise", "night", "sleep"},
               {"Cruise", "Night", "Sleep"}),
        flag("zibo737", "act_chime", "Cabin crew: aircraft's chime",
             "The cabin's call to the cockpit sounds the aircraft's own "
             "chime. Only the Zibo has one a plugin can sound; the LevelUp "
             "keeps X-Plane's chime.",
             &o.actChime),
        flag("zibo737", "silence_aircraft_pa",
             "Silence the aircraft's cabin announcements",
             "Silences the aircraft's own cabin crew announcements (safety "
             "demo, seatbelts, cabin secure, taxi-in...), so they don't play "
             "over Xnounce's. The captain's messages still play, and Xnounce "
             "waits for them. Changes nothing else on the aircraft.",
             &o.silenceAircraftPa)}) {
    d.page = SettingPage::Aircraft;
    all.push_back(std::move(d));
  }
  for (SettingDef& d : all) {
    d.group = "zibo737";
    d.groupName = "Zibo / LevelUp";
  }
  return all;
}

void normalize(Options&) {}

}  // namespace xn::zibo737
