// Unit tests for the pure parts of the Zibo / LevelUp 737 module: aircraft
// recognition (ZiboMod 4.05.35 and LevelUp 737NG 2.S1.51C identity strings),
// types, signal decoders, and options (docs/aircraft/zibo737.md).
#include <doctest/doctest.h>

#include "aircraft/zibo737/zibo737_identity.h"
#include "aircraft/zibo737/zibo737_options.h"
#include "aircraft/zibo737/zibo737_signals.h"
#include "aircraft/zibo737/zibo737_types.h"
#include "audio/pa_power.h"

using namespace xn;
using namespace xn::zibo737;

namespace {

LoadedAircraft acf(const char* path, const char* file, const char* icao,
                   const char* author, const char* studio) {
  LoadedAircraft a;
  a.acfPath = std::string(path) + file;
  a.acfFile = file;
  a.acfIcao = icao;
  a.author = author;
  a.studio = studio;
  return a;
}

const char* kZiboStudio = "Laminar Research modified by Zibo and Twkster";
const char* kLevelUpStudio = "LevelUp, Laminar Research, ZiboMod";

}  // namespace

TEST_CASE("737: the Zibo 737-800 and every LevelUp model are recognised") {
  const LoadedAircraft zibo = acf("/X-Plane 12/Aircraft/B737-800X/", "b738.acf",
                                  "B738", "Alex Unruh", kZiboStudio);
  const Recognition z = classify(zibo, true);
  CHECK(z.ours);
  CHECK(z.supported);
  CHECK(z.model == "Zibo 737-800");
  CHECK(z.dormantReason.empty());
  CHECK(classify(acf("/X-Plane 12/Aircraft/B737-800X/", "b738_4k.acf", "B738",
                     "Alex Unruh", kZiboStudio),
                 true)
            .model == "Zibo 737-800");

  const char* lu = "/X-Plane 12/Aircraft/737NG Series/";
  struct {
    const char* file;
    const char* icao;
    const char* model;
  } const models[] = {{"737_60NG.acf", "B736", "LevelUp 737-600"},
                      {"737_70NG.acf", "B737", "LevelUp 737-700"},
                      {"737_80NG.acf", "B738", "LevelUp 737-800"},
                      {"737_90NG.acf", "B739", "LevelUp 737-900"},
                      {"737_9ENG.acf", "B739", "LevelUp 737-900ER"}};
  for (const auto& m : models) {
    const Recognition r =
        classify(acf(lu, m.file, m.icao, "LevelUp", kLevelUpStudio), true);
    CHECK_MESSAGE(r.ours, m.file);
    CHECK_MESSAGE(r.supported, m.file);
    CHECK_MESSAGE(r.model == m.model, m.file);
  }
}

TEST_CASE("737: Laminar's own 737-800 and other aircraft are not ours") {
  // Laminar's default 737 has the same ICAO and author, but neither the Zibo
  // studio nor the Zibo flight-phase dataref.
  const LoadedAircraft laminar =
      acf("/X-Plane 12/Aircraft/Laminar Research/Boeing 737-800/", "b738.acf",
          "B738", "Alex Unruh", "Laminar Research");
  CHECK(makerOf(laminar) == Maker::Unknown);
  CHECK(!classify(laminar, false).ours);
  CHECK(!classify(laminar, true).ours);
  // Zibo aircraft whose systems plugin has not yet registered its datarefs.
  CHECK(!classify(acf("/X-Plane 12/Aircraft/B737-800X/", "b738.acf", "B738",
                      "Alex Unruh", kZiboStudio),
                  false)
             .ours);
  // LevelUp-authored aircraft that is not a 737NG model.
  CHECK(!classify(acf("/x/", "other.acf", "B752", "LevelUp", kLevelUpStudio),
                  true)
             .ours);
  CHECK(modelOf(acf("/x/", "a.acf", "A320", "", "")).empty());
}

TEST_CASE("737 types: models, tags, cabin sizes and wording") {
  CHECK(modelFrom("B736", "737_60NG.acf") == Model::B736);
  CHECK(modelFrom("B738", "b738.acf") == Model::B738);
  CHECK(modelFrom("B739", "737_90NG.acf") == Model::B739);
  CHECK(modelFrom("B739", "737_9ENG.acf") == Model::B739ER);
  CHECK(modelFrom("A320", "a320.acf") == Model::Unknown);
  const Options o;
  const AircraftType b738 = makeType(Model::B738, o);
  CHECK(b738.label == "737-800");
  CHECK(b738.tags == std::vector<std::string>{"B738"});
  CHECK(b738.specific == "B738");
  CHECK(b738.designators == std::vector<std::string>{"B738"});
  CHECK(b738.typeFactor == 1.0f);
  const AircraftType er = makeType(Model::B739ER, o);
  CHECK(er.label == "737-900ER");
  CHECK(er.tags == std::vector<std::string>{"B739"});
  CHECK(er.typeFactor > makeType(Model::B739, o).typeFactor);
  CHECK(makeType(Model::B736, o).typeFactor < b738.typeFactor);
  CHECK(b738.terms.fms == "FMC");
  CHECK(b738.terms.cabinCallButtons == "the overhead ATTEND button");
}

TEST_CASE("737 signals: the FMC phase 0 before, during and after a flight") {
  Signals sig;
  SimState s;
  CHECK(sig.phase(0, s) == Phase::PreFlight);
  s.enginesRunning = 2;
  s.gsKt = 60;
  CHECK(sig.phase(0, s) == Phase::Takeoff);  // Rolling with engines running.
  s.onGround = false;
  s.aglFt = 400;
  CHECK(!sig.phase(0, s));  // Airborne phase 0 leaves estimation to the purser.
  CHECK(sig.phase(1, s) == Phase::Climb);
  CHECK(sig.phase(2, s) == Phase::Cruise);
  CHECK(sig.phase(3, s) == Phase::Cruise);
  CHECK(sig.phase(4, s) == Phase::Cruise);
  CHECK(sig.phase(5, s) == Phase::Descent);
  CHECK(sig.phase(6, s) == Phase::Approach);
  CHECK(sig.phase(7, s) == Phase::Approach);
  CHECK(sig.phase(8, s) == Phase::GA);
  CHECK(!sig.phase(9, s));

  // After a flight, phase 0 decodes as Done until the engines stop at the
  // stand.
  Raw r;
  r.flightPhase = 2;
  s.aglFt = 30000;
  sig.apply(r, s);
  SimState g;
  g.enginesRunning = 2;
  g.gsKt = 20;
  r.flightPhase = 0;
  sig.apply(r, g);
  CHECK(g.fmsPhase == Phase::Done);
  g = SimState();
  g.enginesRunning = 0;
  sig.apply(r, g);
  CHECK(g.fmsPhase == Phase::PreFlight);
}

TEST_CASE("737 signals: signs, lights, doors, passengers and power") {
  Signals sig;
  Raw r;
  r.flightPhase = 0;
  r.seatbeltSwitch = 1;  // AUTO, with seatbeltLight left unknown (-1).
  r.noSmokingSwitch = 1;
  r.gearHandle = 1;
  r.retractableLights = {1, 1};  // 1 = extended, 2 = on.
  r.fixedLights = {0, 0};
  r.positionLight = -1;  // -1 = STEADY, 1 = STROBE & STEADY.
  r.doors = {0.4f, 0, 1, 0};
  r.pax = 152;
  r.bus1 = r.bus2 = 1;
  r.genOff1 = r.genOff2 = 1;
  r.apuBus1 = r.apuBus2 = 1;
  SimState s;
  sig.apply(r, s);
  CHECK(s.seatbelt);        // AUTO with gear down lights the sign.
  CHECK(s.noSmoking == 1);  // NO SMOKING also lights in AUTO with gear down.
  CHECK(!s.landingLights);
  CHECK(s.strobeOn == 0);
  CHECK(s.gearLeverDown == 1);
  CHECK(s.doorFwd == doctest::Approx(0.4f));
  CHECK(s.doorMax == 1.0f);
  CHECK(s.doorCount == 4);
  CHECK(!s.slidesKnown);
  CHECK(s.pax == 152);
  CHECK(s.acPower);
  CHECK(s.acSource == 22);  // Encoded as bus1 * 10 + bus2 (2 = APU on both).

  r.gearHandle = 0;
  r.seatbeltLight = 0;  // Published light state overrides the switch heuristic.
  r.retractableLights = {2, 1};
  r.positionLight = 1;
  r.genOff1 = 0;  // Engine generator 1 takes bus 1 (acSource becomes 32).
  s = SimState();
  sig.apply(r, s);
  CHECK(!s.seatbelt);
  CHECK(s.noSmoking == 0);
  CHECK(s.landingLights);
  CHECK(s.strobeOn == 1);
  CHECK(s.acSource == 32);

  r.bus1 = r.bus2 = 0;
  s = SimState();
  sig.apply(r, s);
  CHECK(!s.acPower);
  CHECK(s.acSource == 0);
  CHECK(busSource(1, 1, 0) == 1);  // Powered with neither gen nor APU -> GPU.
  CHECK(busSource(-1, 0, 0) == -1);
}

TEST_CASE("737 signals: the EFB's load: passengers and cargo (1.0.0-rc.5)") {
  Signals sig;
  Raw r;
  SimState none;
  sig.apply(r, none);
  CHECK(none.payload == -1);  // -1 = unknown when neither pax nor cargo is set.
  CHECK(none.cargoKg == -1);
  r.pax = 150;
  r.cargo1 = 1200;
  r.cargo2 = 800;
  SimState s;
  sig.apply(r, s);
  CHECK(s.cargoKg == doctest::Approx(2000));
  CHECK(s.payload == doctest::Approx(2150));
  r.cargo1 = r.cargo2 = -1;  // Older EFB tablet without cargo datarefs.
  SimState paxOnly;
  sig.apply(r, paxOnly);
  CHECK(paxOnly.cargoKg == -1);
  CHECK(paxOnly.payload == doctest::Approx(150));
}

TEST_CASE("737 signals: takeoff power, lift-off and touchdown cues") {
  Signals sig(0.85f);
  Raw r;
  r.flightPhase = 0;
  r.airGround = 1;
  r.apTakeoff = 1;
  r.throttleMax = 0.9f;
  r.landed = 0;
  SimState s;
  sig.apply(r, s);
  CHECK(s.cues.takeoffPower == 1);
  CHECK(s.cues.leversAtTakeoff == 1);
  CHECK(s.cues.liftoff == 0);
  CHECK(s.cues.touchdown == 0);
  CHECK(s.cues.phaseKnown);
  r.airGround = 0;
  s = SimState();
  s.onGround = false;
  s.aglFt = 300;
  sig.apply(r, s);
  CHECK(s.cues.takeoffPower == 0);  // TO/GA airborne is not a takeoff cue.
  CHECK(s.cues.liftoff == 1);
  CHECK(s.cues.liftoffLabel == "air/ground sensor");
  CHECK(!s.cues.phaseKnown);  // Airborne phase 0 gives no phase opinion.
  r.flightPhase = 6;
  r.airGround = 1;
  r.landed = 1;
  r.throttleMax = 0;
  s = SimState();
  sig.apply(r, s);
  CHECK(s.cues.touchdown == 1);
  CHECK(s.cues.leversAtTakeoff == 0);
}

TEST_CASE(
    "737 options: every cabin action is off by default, silencing the "
    "aircraft's announcements is on (VP_SPEC § 4.7, D-32)") {
  zibo737::Options o;
  CHECK(!o.actDoors);
  CHECK(!o.actLights);
  CHECK(!o.actChime);
  CHECK(o.silenceAircraftPa);
  CHECK(o.nightCruiseLights == 1);  // 1 = Night preset.
  CHECK(o.cockpitDepthM == doctest::Approx(1.2f));
  int found = 0;
  for (const SettingDef& d : zibo737::settingDefs(o)) {
    const std::string key = d.key;
    if (key == "act_doors" || key == "act_lights" || key == "act_chime" ||
        key == "night_cruise_lights" || key == "silence_aircraft_pa") {
      ++found;
      CHECK(d.page == SettingPage::Aircraft);
      CHECK(std::string(d.section) == "zibo737");
    }
  }
  CHECK(found == 5);
}

TEST_CASE("737 signals: the aircraft's own captain message holds the queue") {
  zibo737::Signals sig;
  zibo737::Raw r;
  SimState s;
  sig.apply(r, s);
  CHECK(s.aircraftPaPlaying == -1);  // Unknown (-1) when msgPlaying was unset.
  r.msgPlaying = 55;
  sig.apply(r, s);
  CHECK(s.aircraftPaPlaying == 1);
  r.msgPlaying = 0;
  sig.apply(r, s);
  CHECK(s.aircraftPaPlaying == 0);
}

TEST_CASE(
    "737 signals: the LevelUp's dim GEN OFF BUS lights still give the source "
    "(Run1(XN))") {
  // Regression guard: with dimmed panel lighting on the LevelUp 737, lit
  // gen_off_bus annunciators read ~0.05. Treating 0.05 as unlit misclassified
  // ground power as engine generators and prevented PA power cut-outs on
  // GPU-to-APU transfers (docs/aircraft/zibo737.md § 2).
  CHECK(annunciatorLit(0.05f) == 1);
  CHECK(annunciatorLit(1.0f) == 1);
  CHECK(annunciatorLit(0.0f) == 0);
  CHECK(annunciatorLit(-1.0f) == -1);
  Signals sig;
  Raw r;
  r.bus1 = r.bus2 = 1;
  r.genOff1 = r.genOff2 = annunciatorLit(0.05f);
  r.apuBus1 = r.apuBus2 = 0;
  SimState gpu;
  sig.apply(r, gpu);
  CHECK(gpu.acSource == 11);  // Ground power on both buses.
  r.apuBus1 = r.apuBus2 = 1;
  SimState apu;
  sig.apply(r, apu);
  CHECK(apu.acSource == 22);
  // Verify the resulting 11 -> 22 transfer triggers a PA power cut-out.
  PaPowerCut cut(3);
  double t = 0;
  for (; t < 5; t += 0.02) cut.update(t, true, gpu.acSource, true);
  for (; t < 5.2; t += 0.02) cut.update(t, true, apu.acSource, true);
  CHECK(cut.gain() == 0.0f);
}

TEST_CASE("737 signals: the PA microphone selected is the cockpit listening") {
  Signals sig;
  Raw r;
  SimState s;
  sig.apply(r, s);
  CHECK(!s.paListen);  // Unknown paMic (-1) leaves paListen false.
  r.paMic = 1;
  sig.apply(r, s);
  CHECK(s.paListen);
  CHECK(s.paListenVol == 1.0f);
  r.paMic = 0;
  sig.apply(r, s);
  CHECK(!s.paListen);
}
