// Unit tests for SettingsStore: Xnounce.ini persistence, legacy FXAnnounce.ini
// migration, schema upgrades, reset behavior, and Settings page metadata.
#include <doctest/doctest.h>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <sstream>

#include "app/settings_store.h"
#include "core/files.h"
#include "core/strings.h"
#include "support/paths.h"

using namespace xn;

namespace {

// Loads a fixture INI and normalizes it via parse/serialize so comparisons do
// not depend on platform checkout line endings (LF vs CRLF).
std::string fixture(const char* name) {
  const std::string text = readTextFile(
      (std::filesystem::path(XN_TEST_DATA_DIR) / "fixtures" / name).string());
  return text.empty() ? text : Ini::parse(text).serialize();
}

std::string tmpFile(const char* name) {
  const std::filesystem::path p = xn::testing::tmpDir() / name;
  std::error_code ec;
  std::filesystem::remove(p, ec);
  return p.string();
}

// Every key and value of an ini, by section and key in lower case.
std::map<std::pair<std::string, std::string>, std::string> keysOf(
    const Ini& ini) {
  std::map<std::pair<std::string, std::string>, std::string> out;
  for (const auto& [sect, keys] : ini.sections())
    for (const auto& [key, value] : keys)
      out[{toLower(sect), toLower(key)}] = value;
  return out;
}

// Keys present in 0.3.1 that were removed in 1.0.0-rc.5 alongside the old
// boarding schedule, doors rule, and Even loudness
// (docs/VP_SPEC.md § 4.1a, D-18, D-31).
bool removedInRc5(const std::string& sect, const std::string& key) {
  if (sect == "boarding" && (key == "jitter_s" || key.find("_min") == 4 ||
                             key.find("_max") == 4 || key.find("_seats") == 4))
    return true;  // 4-char ICAO prefix keys (a319_min ... b739_seats).
  static const std::set<std::pair<std::string, std::string>> gone = {
      {"cabin", "boarding_start"},
      {"cabin", "boarding_expedite_s"},
      {"timing", "boarding_door_settle_s"},
      {"timing", "turnaround_gap_s"},
      {"hearing", "loudness"},
  };
  return gone.count({sect, key}) > 0;
}

// Keys excluded from exact 0.3.1 comparison because their default or meaning
// changed.
bool changedSince031(const std::string& sect, const std::string& key) {
  return (sect == "general" && key == "settings_version") ||
         (sect == "boarding" && key == "max_wait_min");
}

Ini savedIni(SettingsStore& store, const char* name) {
  const std::string path = tmpFile(name);
  REQUIRE(store.save(path));
  return Ini::parse(readTextFile(path));
}

std::string savedText(SettingsStore& store, const char* name) {
  const std::string path = tmpFile(name);
  REQUIRE(store.save(path));
  return readTextFile(path);
}

const SettingDef* defOf(const SettingsStore& store, const char* key) {
  for (const SettingDef& d : store.defs())
    if (std::string(d.key) == key) return &d;
  return nullptr;
}

// Every key of the 0.3.1 fixture that is still a setting has the same value
// in `saved`, and no removed key is left.
void sameAs031(const Ini& fixtureIni, const Ini& saved) {
  const auto want = keysOf(fixtureIni);
  const auto got = keysOf(saved);
  for (const auto& kv : want) {
    // Not a structured binding: CAPTURE captures in a lambda, and capturing
    // a structured binding is C++20.
    const auto& k = kv.first;
    const auto& v = kv.second;
    CAPTURE(k.first);
    CAPTURE(k.second);
    if (removedInRc5(k.first, k.second)) {
      CHECK(got.count(k) == 0);
    } else if (!changedSince031(k.first, k.second)) {
      REQUIRE(got.count(k) == 1);
      CHECK(got.at(k) == v);
    }
  }
}

}  // namespace

TEST_CASE("settings store: a new file keeps every 0.3.1 default still in use") {
  // The fixtures were written by the settings code of 0.3.1 itself: once with
  // the defaults, once with every setting moved off its default.
  const std::string defaults = fixture("settings-0.3.1-defaults.ini");
  REQUIRE(!defaults.empty());
  SettingsStore fresh;
  const Ini ini = savedIni(fresh, "defaults.ini");
  sameAs031(Ini::parse(defaults), ini);
  CHECK(*ini.get("general", "settings_version") == "3");
  CHECK(*ini.get("boarding", "max_wait_min") == "180");
  // Settings added after 0.3.1 are written with their defaults.
  CHECK(*ini.get("hearing", "pa_system") == "modern");
  CHECK(*ini.get("hearing", "boost_quiet") == "no");
  CHECK(*ini.get("hearing", "pa_wear") == "0.7");
  CHECK(*ini.get("cabin", "preboard_music") == "no");
  CHECK(*ini.get("general", "reset") == "no");
  CHECK(ini.get("zibo737", "takeoff_lever") != nullptr);
}

TEST_CASE(
    "settings store: every value of a 0.3.1 file that is still a setting "
    "survives load and save") {
  const std::string changed = fixture("settings-0.3.1-changed.ini");
  REQUIRE(!changed.empty());
  SettingsStore store;
  const std::vector<std::string> notes = store.loadIni(Ini::parse(changed));
  // Only the removed boarding_start setting emits a user-facing migration note.
  REQUIRE(notes.size() == 1);
  CHECK(notes[0].find("boarding_start removed") != std::string::npos);
  const Ini ini = savedIni(store, "changed.ini");
  sameAs031(Ini::parse(changed), ini);
  // User-customized value is kept instead of resetting to the new default
  // (180).
  CHECK(*ini.get("boarding", "max_wait_min") == "273.1");
  // Spot-check in-memory fields to ensure values loaded into structs, not just
  // round-tripped through INI.
  CHECK(!store.core().enabled);
  CHECK(store.core().theme == 1);
  CHECK(store.core().disabledEvents.count("SafetyBriefing") == 1);
  CHECK(store.aircraft().toliss.acpPaIndex == 8);
  CHECK(store.aircraft().toliss.volumeOverrideRef == "x;volume_override_ref");
}

TEST_CASE("settings store: the file explains itself (1.0.0-rc.5)") {
  SettingsStore store;
  store.core().paVolume = 0.45f;
  const std::string text = savedText(store, "documented.ini");
  CHECK(text.rfind("# Xnounce settings", 0) == 0);
  const size_t sound = text.find("# ===== Sound page =====");
  const size_t boarding = text.find("# ===== Boarding page =====");
  const size_t advanced = text.find("# ===== Advanced page =====");
  REQUIRE(sound != std::string::npos);
  REQUIRE(boarding != std::string::npos);
  REQUIRE(advanced != std::string::npos);
  CHECK(sound < boarding);
  CHECK(boarding < advanced);
  CHECK(text.find("# PA volume: Cabin announcement volume.\n"
                  "# Range: 0 to 2. Default: 1\n"
                  "pa_volume = 0.45\n") != std::string::npos);
  CHECK(text.find("# Values: modern | worn | old | random. Default: modern\n"
                  "pa_system = modern\n") != std::string::npos);
  CHECK(text.find("# Values: yes | no. Default: no\nreset = no\n") !=
        std::string::npos);
  CHECK(text.find("# ----- ToLiss -----") != std::string::npos);
  CHECK(text.find("# ----- Zibo / LevelUp -----") != std::string::npos);
  // Listed in the [events] section help comments.
  CHECK(text.find("BoardingWelcome") != std::string::npos);
  std::istringstream lines(text);
  for (std::string line; std::getline(lines, line);) {
    CAPTURE(line);
    CHECK(line.size() <= 100);
  }
  SettingsStore again;
  CHECK(again.loadIni(Ini::parse(text)).empty());
  CHECK(again.core().paVolume == doctest::Approx(0.45f));
  CHECK(savedText(again, "documented-again.ini") == text);
}

TEST_CASE(
    "settings store: removed keys leave the file, unknown keys stay, reset = "
    "yes restores the defaults (1.0.0-rc.5)") {
  SettingsStore store;
  const std::vector<std::string> notes = store.loadIni(Ini::parse(
      "[general]\nsettings_version = 2\nmaster_volume = 0.4\n[cabin]\n"
      "boarding_start = doors\n[hearing]\nloudness = yes\nmy_own = 7\n"
      "[boarding]\nmax_wait_min = 60\n[zibo737]\ncabin_view_aft_m = 2.5\n"));
  CHECK(notes.size() == 3);  // loudness, boarding_start, max_wait_min
  CHECK(!store.core().boostQuiet);
  CHECK(store.core().maxWaitMin == doctest::Approx(180));
  const std::string text = savedText(store, "pruned.ini");
  CHECK(text.find("boarding_start") == std::string::npos);
  CHECK(text.find("loudness =") == std::string::npos);
  CHECK(text.find("cabin_view_aft_m = 2.5\n[") == std::string::npos);
  CHECK(text.find("# ===== Other keys (not used by this version, kept) =====\n"
                  "[hearing]\nmy_own = 7\n") != std::string::npos);

  SettingsStore reset;
  const std::vector<std::string> r = reset.loadIni(Ini::parse(
      "[general]\nsettings_version = 3\nreset = yes\nmaster_volume = 0.4\n"
      "[ui]\ntheme = white\n"));
  REQUIRE(r.size() == 1);
  CHECK(r[0].find("reset = yes") != std::string::npos);
  CHECK(reset.core().masterVolume == doctest::Approx(1.0f));
  CHECK(reset.core().theme == 1);  // Reset preserves UI appearance settings.
  CHECK(!reset.core().resetRequested);
  CHECK(*savedIni(reset, "reset.ini").get("general", "reset") == "no");
}

TEST_CASE("settings store: 0.2.0 defaults are upgraded once") {
  // A 0.2.0 file has every key and no settings_version.
  SettingsStore store;
  const std::vector<std::string> notes = store.loadIni(Ini::parse(
      "[hearing]\nfloor = 0.25\n[toliss]\nacp_pa_index = 7\nacp_cab_index = "
      "6\n"));
  CHECK(notes.size() == 2);
  CHECK(store.aircraft().toliss.acpPaIndex == 15);
  CHECK(store.aircraft().toliss.acpCabIndex == 6);
  CHECK(store.core().hearingFloor == doctest::Approx(0.10f));
  CHECK(store.core().settingsVersion == kSettingsVersion);

  // Non-default user values are preserved by the 0.2.0 migration.
  SettingsStore mine;
  CHECK(
      mine.loadIni(Ini::parse(
                       "[hearing]\nfloor = 0.3\n[toliss]\nacp_pa_index = 12\n"))
          .empty());
  CHECK(mine.aircraft().toliss.acpPaIndex == 12);
  CHECK(mine.core().hearingFloor == doctest::Approx(0.3f));

  // Files at the current settings_version are not migrated even with old
  // values.
  SettingsStore now;
  CHECK(now.loadIni(Ini::parse("[general]\nsettings_version = 3\n[hearing]\n"
                               "floor = 0.25\n[toliss]\nacp_pa_index = 7\n"))
            .empty());
  CHECK(now.aircraft().toliss.acpPaIndex == 7);
  CHECK(now.core().hearingFloor == doctest::Approx(0.25f));
}

TEST_CASE("settings store: FXAnnounce.ini is read once and never changed") {
  const std::string path = tmpFile("Xnounce.ini");
  const std::string legacy = tmpFile("FXAnnounce.ini");
  {
    // Binary mode preserves LF line endings on Windows for exact comparison.
    std::ofstream out(legacy, std::ios::binary);
    out << "[general]\nsettings_version = 2\nmaster_volume = 0.5\n";
  }
  SettingsStore store;
  SettingsStore::Loaded loaded = store.load(path, legacy);
  CHECK(loaded.fromLegacy);
  CHECK(store.core().masterVolume == doctest::Approx(0.5f));
  REQUIRE(store.save(path));
  CHECK(readTextFile(legacy) ==
        "[general]\nsettings_version = 2\nmaster_volume = 0.5\n");

  // Once Xnounce.ini exists, FXAnnounce.ini is ignored.
  {
    // Binary mode preserves LF line endings on Windows for exact comparison.
    std::ofstream out(legacy, std::ios::binary);
    out << "[general]\nsettings_version = 2\nmaster_volume = 0.2\n";
  }
  SettingsStore again;
  loaded = again.load(path, legacy);
  CHECK(!loaded.fromLegacy);
  CHECK(again.core().masterVolume == doctest::Approx(0.5f));

  SettingsStore none;
  loaded = none.load(tmpFile("missing.ini"), tmpFile("missing-too.ini"));
  CHECK(!loaded.fromLegacy);
  CHECK(none.core().masterVolume == doctest::Approx(1.0f));
}

TEST_CASE("settings store: reset keeps the window and the theme") {
  SettingsStore store;
  store.core().masterVolume = 0.3f;
  store.core().theme = 1;
  store.core().winLeft = 40;
  store.core().tab = 3;
  store.aircraft().toliss.acpPaIndex = 9;
  store.resetToDefaults();
  CHECK(store.core().masterVolume == doctest::Approx(1.0f));
  CHECK(store.aircraft().toliss.acpPaIndex == 15);
  CHECK(store.core().theme == 1);
  CHECK(store.core().winLeft == 40);
  CHECK(store.core().tab == 3);
}

TEST_CASE(
    "settings store: 0.3.0 window keys, the Inspector tab id and the Settings "
    "pages (ARCHITECTURE 7)") {
  Settings s;
  CHECK(s.theme == 0);
  CHECK(s.showTimeline);
  CHECK(!s.showLog);
  s.theme = 1;
  s.showTimeline = false;
  s.showLog = true;
  s.fontScale = 1.4f;
  Ini ini;
  storeSettings(s, ini);
  CHECK(*ini.get("ui", "theme") == "white");
  Settings back;
  loadSettings(ini, back);
  CHECK(back.theme == 1);
  CHECK(!back.showTimeline);
  CHECK(back.showLog);
  // Regression guard: 0.2.x wrote font_scale but never loaded it back.
  CHECK(back.fontScale == doctest::Approx(1.4f));

  Settings t;
  // Tab 4 was the removed Inspector tab; falls back to Status (0)
  // (docs/ARCHITECTURE.md § 7).
  loadSettings(Ini::parse("[ui]\ntab = 4\n"), t);
  CHECK(t.tab == 0);
  loadSettings(Ini::parse("[ui]\ntab = 5\n"), t);
  CHECK(t.tab == 5);

  // Every visible page must be populated, and no help text may reference
  // removed Inspector or probe features.
  SettingsStore store;
  int perPage[kSettingPageCount] = {};
  for (const SettingDef& d : store.defs()) {
    if (d.hidden) continue;
    const int k = static_cast<int>(d.page);
    REQUIRE(k >= 0);
    REQUIRE(k < kSettingPageCount);
    ++perPage[k];
    CHECK_MESSAGE(std::string(d.help).find("Inspector") == std::string::npos,
                  d.key);
    CHECK_MESSAGE(std::string(d.help).find("probe") == std::string::npos,
                  d.key);
  }
  for (int k = 0; k < kSettingPageCount; ++k)
    CHECK_MESSAGE(perPage[k] > 0, settingPageName(static_cast<SettingPage>(k)));
  auto pageOf = [&](const char* key) {
    const SettingDef* d = defOf(store, key);
    return d ? d->page : SettingPage::Count;
  };
  CHECK(pageOf("enabled") == SettingPage::Announcements);
  CHECK(pageOf("master_volume") == SettingPage::Sound);
  CHECK(pageOf("pa_bus") == SettingPage::Advanced);
  CHECK(pageOf("show_log") == SettingPage::Advanced);
  CHECK(pageOf("welcome_min_s") == SettingPage::Boarding);
  CHECK(pageOf("preboard_music") == SettingPage::Boarding);
  CHECK(pageOf("boarding_prep_s") == SettingPage::Boarding);
  CHECK(pageOf("pa_wear") == SettingPage::Sound);
  // Volume sliders that expose a Test button (docs/ARCHITECTURE.md § 7).
  CHECK(defOf(store, "pa_volume")->test == static_cast<int>(TestSound::Pa));
  CHECK(defOf(store, "chime_volume")->test ==
        static_cast<int>(TestSound::Chime));
  CHECK(defOf(store, "master_volume")->test == -1);
  CHECK(pageOf("expedite_s") == SettingPage::Timing);
  CHECK(pageOf("acp_pa_index") == SettingPage::Aircraft);
  CHECK(pageOf("theme") == SettingPage::Display);
  // Aircraft-specific settings declare a group; shared settings leave it empty.
  CHECK(std::string(defOf(store, "acp_pa_index")->group) == "toliss");
  CHECK(std::string(defOf(store, "acp_pa_index")->groupName) == "ToLiss");
  CHECK(std::string(defOf(store, "enabled")->group).empty());
  // SettingDef pointers must bind directly to the store's owned fields.
  *defOf(store, "acp_pa_index")->i = 11;
  CHECK(store.aircraft().toliss.acpPaIndex == 11);
}
