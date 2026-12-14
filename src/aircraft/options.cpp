#include "aircraft/options.h"

namespace xn {

std::vector<SettingDef> aircraftSettingDefs(AircraftOptions& o) {
  std::vector<SettingDef> defs = toliss::settingDefs(o.toliss);
  for (SettingDef& d : zibo737::settingDefs(o.zibo737))
    defs.push_back(std::move(d));
  return defs;
}

void loadAircraftOptions(const Ini& ini, AircraftOptions& o) {
  loadSettingDefs(ini, aircraftSettingDefs(o));
  toliss::normalize(o.toliss);
  zibo737::normalize(o.zibo737);
}

void storeAircraftOptions(const AircraftOptions& o, Ini& ini) {
  // SettingDefs hold mutable pointers to their target fields, so bind them to
  // a temporary copy to keep `o` const.
  AircraftOptions copy = o;
  storeSettingDefs(aircraftSettingDefs(copy), ini);
}

std::vector<std::string> migrateAircraftOptions(const Ini& ini,
                                                AircraftOptions& o) {
  return toliss::migrate(ini, o.toliss);
}

std::vector<std::pair<std::string, std::string>> removedAircraftOptionKeys() {
  // zibo737.cabin_view_aft_m was renamed to cockpit_depth_m in 1.0.0-rc.3;
  // per-model boarding lead times and seats were removed along with the
  // SimBrief boarding schedule in 1.0.0-rc.5 (docs/VP_SPEC.md § 4.1a).
  std::vector<std::pair<std::string, std::string>> keys = {
      {"zibo737", "cabin_view_aft_m"}};
  for (const char* m : {"a319", "a320", "a321", "b736", "b737", "b738", "b739"})
    for (const char* k : {"_min", "_max", "_seats"})
      keys.emplace_back("boarding", std::string(m) + k);
  return keys;
}

}  // namespace xn
