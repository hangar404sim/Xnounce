#include "app/settings_store.h"

#include <cstring>
#include <filesystem>
#include <fstream>

#include "core/files.h"
#include "core/strings.h"

namespace xn {

namespace {

std::vector<SettingDef> allDefs(Settings& core, AircraftOptions& aircraft) {
  std::vector<SettingDef> defs = coreSettingDefs(core);
  for (SettingDef& d : aircraftSettingDefs(aircraft)) {
    // Insert before the first shared setting (empty group) in the same INI
    // section, or append when the section belongs solely to the aircraft.
    auto at = defs.end();
    for (auto it = defs.begin(); it != defs.end(); ++it)
      if (!*it->group && std::strcmp(it->section, d.section) == 0) {
        at = it;
        break;
      }
    defs.insert(at, std::move(d));
  }
  return defs;
}

}  // namespace

SettingsStore::SettingsStore() { defs_ = allDefs(core_, aircraft_); }

std::vector<std::string> SettingsStore::loadIni(const Ini& ini) {
  ini_ = ini;
  loadSettings(ini_, core_);
  loadAircraftOptions(ini_, aircraft_);
  std::vector<std::string> notes = migrateAircraftOptions(ini_, aircraft_);
  for (std::string& n : migrateSettings(ini_, core_))
    notes.push_back(std::move(n));
  // Erase deprecated keys after migration has read them so they do not persist
  // on save.
  std::vector<std::pair<std::string, std::string>> gone = removedSettingKeys();
  for (auto& k : removedAircraftOptionKeys()) gone.push_back(std::move(k));
  for (const auto& [sec, key] : gone) ini_.erase(sec, key);
  // `reset = yes`, set by hand in the file (docs/ARCHITECTURE.md § 5).
  if (core_.resetRequested) {
    resetToDefaults();
    core_.resetRequested = false;
    notes.emplace_back(
        "[general] reset = yes: every setting is back to its default");
  }
  return notes;
}

SettingsStore::Loaded SettingsStore::load(const std::string& path,
                                          const std::string& legacyPath) {
  Loaded result;
  std::error_code ec;
  result.fromLegacy =
      !std::filesystem::exists(std::filesystem::u8path(path), ec) &&
      std::filesystem::is_regular_file(std::filesystem::u8path(legacyPath), ec);
  result.migrated =
      loadIni(Ini::parse(readTextFile(result.fromLegacy ? legacyPath : path)));
  return result;
}

bool SettingsStore::save(const std::string& path) {
  storeSettingDefs(defs_, ini_);
  ini_.set("events", "disabled",
           join(std::vector<std::string>(core_.disabledEvents.begin(),
                                         core_.disabledEvents.end()),
                ","));
  std::error_code ec;
  const auto p = std::filesystem::u8path(path);
  std::filesystem::create_directories(p.parent_path(), ec);
  std::ofstream out(p, std::ios::binary | std::ios::trunc);
  if (!out) return false;
  // Build default-valued defs in the exact same order as `defs_` so
  // writeDocumentedIni() can print each key's default in its comment.
  Settings core;
  AircraftOptions aircraft;
  const std::vector<SettingDef> defaults = allDefs(core, aircraft);
  out << writeDocumentedIni(defs_, defaults, ini_);
  return static_cast<bool>(out);
}

void SettingsStore::resetToDefaults() {
  const Settings keep = core_;
  core_ = Settings{};
  aircraft_ = AircraftOptions{};
  core_.windowVisible = keep.windowVisible;
  core_.winLeft = keep.winLeft;
  core_.winTop = keep.winTop;
  core_.winRight = keep.winRight;
  core_.winBottom = keep.winBottom;
  core_.tab = keep.tab;
  core_.theme = keep.theme;
  core_.fontScale = keep.fontScale;
}

}  // namespace xn
