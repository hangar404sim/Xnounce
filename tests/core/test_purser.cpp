// End-to-end purser state-machine tests using replay::StoryPlayer. Each Flight
// compares its recorded story against tests/golden/ (docs/DEVELOPING.md § 3).
#include <doctest/doctest.h>

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <sstream>

#include "aircraft/toliss/toliss_signals.h"
#include "aircraft/toliss/toliss_types.h"
#include "aircraft/trace_compat.h"
#include "core/purser/purser.h"
#include "core/recorder.h"
#include "replay.h"
#include "support/golden.h"
#include "support/paths.h"

using namespace xn;

namespace {

// Scripted flights model a ToLiss aircraft: tests set raw ToLiss values and
// each tick converts them to purser cues via
// src/aircraft/toliss/toliss_signals.h.
struct TolissSim : SimState {
  int ecamPhase = -1;
  int qpacPhase = -1;
  float throttleMax = toliss::kUnknownLever;
};

const toliss::Options& tolissDefaults() {
  static const toliss::Options o;
  return o;
}

AircraftType tolissType(toliss::Family f, bool neo) {
  return toliss::makeType(f, neo, tolissDefaults());
}

using FakeOut = replay::StoryPlayer;
using replay::eventLine;
using replay::nextLine;
using replay::statusLine;

struct Flight {
  FakeOut out;
  Settings set;
  TolissSim s;
  Purser purser{out, 42};
  double t = 0;
  bool settled = false;
  replay::Story story;
  replay::LogCapture logs;
  std::string storyName = xn::testing::nextGoldenName();
  std::string lastStatus;

  ~Flight() {
    story.raw("--- log ---");
    for (const std::string& l : logs.finish()) story.raw(l);
    xn::testing::checkGolden(story.text(), xn::testing::goldenDir(), storyName);
  }

  Flight() {
    story.raw("# " + xn::testing::currentTestName());
    out.story = &story;
    purser.setNoteSink([this](double, const std::string& text) {
      story.line(t, "note", text);
    });
    purser.setEventSink(
        [this](const TimelineRow& r) { story.line(t, "event", eventLine(r)); });
    out.clock = &t;
    out.durations[AnnType::SafetyBriefing] = 150;
    out.durations[AnnType::BoardingMusic] = 0;
    set.chainGap = 2;
    s.onGround = true;
    s.noSmoking = 1;  // Signs start lit so off->on flicks are detected
                      // (docs/VP_SPEC.md § 4.2).
    s.acPower = true;
    s.pax = 150;
    s.slidesKnown = true;
    s.sunPitchDeg = 30;
    s.fmsPhase = Phase::PreFlight;
    s.fmsPhaseRaw = 0;
    purser.setAircraft(tolissType(toliss::Family::A321, true));
  }
  // Applies `change`, then holds the state for `seconds`, ticking at 4 Hz.
  void run(double seconds, const std::function<void(TolissSim&)>& change = {}) {
    if (change) change(s);
    if (!settled) {
      // Purser delays initial state capture by 10 s for X-Plane settle
      // (docs/VP_SPEC.md § 4.4); advance past that window on the first run().
      settled = true;
      seconds += 10.25;
    }
    for (double e = 0; e < seconds; e += 0.25) {
      t += 0.25;
      s.t = t;
      if (s.zuluSec >= 0) s.zuluSec = secondOfDay(s.zuluSec + 0.25);
      s.cues = toliss::cuesFrom(s.ecamPhase, s.qpacPhase, s.throttleMax,
                                tolissDefaults().throttleFlxDetent);
      purser.tick(s, set);
      const std::string status = statusLine(purser);
      if (status != lastStatus) {
        lastStatus = status;
        story.line(t, "state", status);
        story.line(t, "next", nextLine(purser));
      }
    }
  }
  bool runUntil(const std::function<bool()>& pred, double maxSeconds) {
    for (double e = 0; e < maxSeconds; e += 0.25) {
      if (pred()) return true;
      run(0.25);
    }
    return pred();
  }
  void phase(Phase p) { s.fmsPhase = p, s.fmsPhaseRaw = static_cast<int>(p); }
  // One NO SMOKING flick (docs/VP_SPEC.md § 4.2).
  void flick() {
    run(1, [](TolissSim& x) { x.noSmoking = 0; });
    run(1, [](TolissSim& x) { x.noSmoking = 1; });
  }
  // Pilot boarding trigger (docs/VP_SPEC.md § 4.1a, D-34).
  void doubleFlick() {
    flick();
    flick();
  }
  int count(const std::string& label) const {
    return static_cast<int>(
        std::count(out.played.begin(), out.played.end(), label));
  }
  size_t indexOf(const std::string& label) const {
    return static_cast<size_t>(
        std::find(out.played.begin(), out.played.end(), label) -
        out.played.begin());
  }
  Outcome lastOutcome(AnnType type, CallContext c = CallContext::Any) const {
    const auto& tl = purser.timeline();
    for (auto r = tl.rbegin(); r != tl.rend(); ++r)
      if (r->type == type && r->context == c) return r->outcome;
    return Outcome::Queued;
  }

  void boardAndDepart() {
    run(30, [](TolissSim& x) { x.doorMax = 1, x.doorFwd = 1; });
    doubleFlick();
    run(600);  // Long enough for multiple BoardingWelcome intervals (2-6 min).
    run(20, [](TolissSim& x) { x.doorMax = 0, x.doorFwd = 0; });
    run(10, [](TolissSim& x) { x.beacon = true, x.seatbelt = true; });
    run(60, [](TolissSim& x) { x.gsKt = 2; });  // Pushback (engines off).
    run(60, [](TolissSim& x) { x.enginesRunning = 2, x.gsKt = 0; });
    s.gsKt = 15;  // Taxi until CabinSecured calls (or plays directly under
                  // docs/VP_SPEC.md (D-33)).
    runUntil(
        [&] {
          return purser.calling() || count("CabinSecured(takeoff)#ip") > 0;
        },
        600);
  }
  void answerCab() {
    run(5, [](TolissSim& x) { x.interphoneOn = true; });
    run(10, [](TolissSim& x) { x.interphoneOn = false; });
  }
  // Line-up signal via landing lights ON (docs/VP_SPEC.md (D-23)).
  void lineUp() {
    run(20, [](TolissSim& x) { x.landingLights = true; });
  }
  void takeoffAndClimb() {
    phase(Phase::Takeoff);
    run(30, [](TolissSim& x) { x.gsKt = 140; });
    run(20, [](TolissSim& x) {
      x.onGround = false, x.aglFt = 800, x.vsFpm = 2500;
    });
    phase(Phase::Climb);
    run(200, [](TolissSim& x) { x.aglFt = 8000; });
    run(30, [](TolissSim& x) { x.seatbelt = false, x.aglFt = 12000; });
    phase(Phase::Cruise);
    run(900,
        [](TolissSim& x) { x.aglFt = 36000, x.mslFt = 36000, x.vsFpm = 0; });
  }
  void descendAndLand() {
    phase(Phase::Descent);
    run(300, [](TolissSim& x) {
      x.vsFpm = -2000, x.aglFt = 20000, x.mslFt = 20000, x.seatbelt = true;
    });
    run(400, [](TolissSim& x) { x.aglFt = 9000, x.mslFt = 9000; });
    phase(Phase::Approach);
    run(300, [](TolissSim& x) {
      x.aglFt = 3000, x.mslFt = 3000, x.gearLeverDown = 1;
    });  // Gear down triggers CrewTakeSeats for landing
         // (docs/VP_SPEC.md (D-24)).
    run(30, [](TolissSim& x) { x.aglFt = 500; });
    phase(Phase::Done);
    run(20, [](TolissSim& x) {
      x.onGround = true, x.aglFt = 0, x.gsKt = 120, x.speedbrake = 1,
      x.landingLights = true;
    });
    run(150, [](TolissSim& x) {
      x.gsKt = 15, x.speedbrake = 0, x.landingLights = false;
    });
    run(30, [](TolissSim& x) {
      x.gsKt = 0, x.parkBrake = true, x.enginesRunning = 0, x.beacon = false;
    });
    run(400, [](TolissSim& x) { x.doorMax = 1, x.doorFwd = 1; });
  }
};

}  // namespace

TEST_CASE(
    "a cockpit that can't take the interphone: one chime, the message 2 s "
    "later (D-33)") {
  Flight f;
  AircraftType type = tolissType(toliss::Family::A321, true);
  type.cockpitTakesInterphone = false;
  f.purser.setAircraft(type);
  f.run(5);
  const int chimesBefore = f.out.chimes;
  f.boardAndDepart();  // Stops on the tick CabinSecured plays.
  REQUIRE(f.count("CabinSecured(takeoff)#ip") == 1);
  CHECK(!f.purser.calling());
  double queuedAt = -1;
  std::string detail;
  for (const auto& r : f.purser.timeline())
    if (r.type == AnnType::CabinSecured) queuedAt = r.t, detail = r.detail;
  CHECK(f.t - queuedAt == doctest::Approx(2.0).epsilon(0.15));
  CHECK(detail.find("no answer needed") != std::string::npos);
  f.run(120);  // Wait past normal 30 s retry interval to verify no retries.
  CHECK(f.out.chimes - chimesBefore == 1);
  CHECK(f.count("CabinSecured(takeoff)#ip") == 1);
}

TEST_CASE("a normal flight plays every call in order") {
  Flight f;
  f.run(5);
  f.boardAndDepart();
  CHECK(f.count("BoardingWelcome") >= 2);
  CHECK(f.count("BoardingComplete") == 1);
  CHECK(f.count("ArmDoors") == 1);
  CHECK(f.count("PreSafetyBriefing") == 1);
  CHECK(f.count("SafetyBriefing") == 1);
  CHECK(f.count("CrewTakeSeats(takeoff)") ==
        0);  // Waits for line-up signal (docs/VP_SPEC.md (D-23)).
  CHECK(f.out.chimes >= 1);
  REQUIRE(f.purser.calling());
  f.run(5, [](TolissSim& x) { x.interphoneOn = true; });
  CHECK(f.count("CabinSecured(takeoff)#ip") == 1);
  f.run(10, [](TolissSim& x) { x.interphoneOn = false; });
  CHECK(f.purser.packLocked());
  CHECK(f.purser.stageLabel() == "Cabin secured, waiting for line-up");
  f.lineUp();
  CHECK(f.count("CrewTakeSeats(takeoff)") == 1);
  CHECK(f.count("CabinDim(takeoff)") == 0);  // Daylight (sunPitchDeg = 30).

  f.takeoffAndClimb();
  CHECK(f.count("AfterTakeoff") == 1);
  CHECK(f.count("SeatbeltSignOff") == 1);
  CHECK(f.count("CabinService") == 1);
  CHECK(f.indexOf("AfterTakeoff") < f.indexOf("SeatbeltSignOff"));

  f.descendAndLand();
  CHECK(f.count("DescentStarted") == 1);
  CHECK(
      f.count("SeatbeltSignOn") ==
      0);  // Suppressed within 3 min of DescentStarted (docs/VP_SPEC.md § 4.1).
  CHECK(f.count("CrewTakeSeats(landing)") == 1);
  CHECK(f.lastOutcome(AnnType::CabinSecured, CallContext::Landing) ==
        Outcome::Unanswered);  // descendAndLand() never answers the call.
  CHECK(f.count("AfterLanding") == 1);
  CHECK(f.count("DisarmDoors") == 1);
  CHECK(f.count("DeboardingStarted") == 1);
  CHECK(f.count("DeboardingComplete") == 1);

  // Boarding music toggles on/off once for boarding and once for deboarding.
  REQUIRE(f.out.music.size() >= 4);
  CHECK(f.out.music[0].second == true);
  CHECK(f.out.music[1].second == false);
  CHECK(f.out.music[2].second == true);
  CHECK(f.out.music[3].second == false);

  const std::vector<std::string> order = {"BoardingComplete",
                                          "ArmDoors",
                                          "PreSafetyBriefing",
                                          "SafetyBriefing",
                                          "CabinSecured(takeoff)#ip",
                                          "CrewTakeSeats(takeoff)",
                                          "AfterTakeoff",
                                          "CabinService",
                                          "DescentStarted",
                                          "CrewTakeSeats(landing)",
                                          "AfterLanding",
                                          "DisarmDoors",
                                          "DeboardingStarted",
                                          "DeboardingComplete"};
  for (size_t k = 1; k < order.size(); ++k)
    CHECK_MESSAGE(f.indexOf(order[k - 1]) < f.indexOf(order[k]), order[k]);
}

TEST_CASE(
    "unanswered cabin call: chime plus 3 retries, then the cabin gives up") {
  Flight f;
  f.run(5);
  f.boardAndDepart();
  REQUIRE(f.purser.calling());
  const int before = f.out.chimes;
  f.run(200);
  CHECK(f.out.chimes - before == 3);
  CHECK(f.lastOutcome(AnnType::CabinSecured, CallContext::Takeoff) ==
        Outcome::Unanswered);
  CHECK(f.count("CabinSecured(takeoff)#ip") == 0);
}

TEST_CASE(
    "takeoff thrust stops the safety briefing and drops the pre-takeoff "
    "calls") {
  Flight f;
  f.run(5);
  f.run(30, [](TolissSim& x) { x.doorMax = 1; });
  f.doubleFlick();
  f.run(60);
  f.run(20, [](TolissSim& x) {
    x.doorMax = 0, x.beacon = true, x.enginesRunning = 2, x.gsKt = 2;
  });
  // Briefing starts after movement (docs/VP_SPEC.md (D-22)).
  REQUIRE(f.runUntil([&] { return f.count("SafetyBriefing") == 1; }, 200));
  f.phase(Phase::Takeoff);
  f.run(10, [](TolissSim& x) { x.gsKt = 60; });
  CHECK(f.out.stops >= 1);
  CHECK(f.lastOutcome(AnnType::SafetyBriefing) == Outcome::Stopped);
  f.run(20, [](TolissSim& x) { x.onGround = false, x.aglFt = 1000; });
  f.phase(Phase::Climb);
  f.run(100, [](TolissSim& x) { x.aglFt = 5000; });
  CHECK(f.count("CrewTakeSeats(takeoff)") == 0);
  CHECK(f.count("AfterTakeoff") == 1);
}

TEST_CASE("missing sounds are skipped and the chain continues") {
  Flight f;
  f.out.missing = {AnnType::PreSafetyBriefing, AnnType::BoardingWelcome,
                   AnnType::CabinSecured};
  f.run(5);
  f.boardAndDepart();
  f.lineUp();
  CHECK(f.count("SafetyBriefing") == 1);
  CHECK(f.count("CrewTakeSeats(takeoff)") == 1);
  CHECK(f.out.chimes ==
        0);  // Missing CabinSecured suppresses the cockpit call altogether.
  CHECK(f.lastOutcome(AnnType::PreSafetyBriefing) == Outcome::NoSound);
}

TEST_CASE("disabled events are skipped") {
  Flight f;
  f.set.disabledEvents = {"SafetyBriefing"};
  f.run(5);
  f.boardAndDepart();
  f.answerCab();
  f.lineUp();
  CHECK(f.count("SafetyBriefing") == 0);
  CHECK(f.lastOutcome(AnnType::SafetyBriefing) == Outcome::Disabled);
  CHECK(f.count("CrewTakeSeats(takeoff)") == 1);
}

TEST_CASE("darkness adds the cabin dim calls") {
  Flight f;
  f.s.sunPitchDeg = -10;
  f.run(5);
  f.boardAndDepart();
  f.answerCab();
  f.lineUp();
  CHECK(f.count("CabinDim(takeoff)") == 1);
  CHECK(f.indexOf("CrewTakeSeats(takeoff)") < f.indexOf("CabinDim(takeoff)"));
}

TEST_CASE("decompression pre-empts everything and cancels cabin service") {
  Flight f;
  f.run(5);
  f.boardAndDepart();
  f.phase(Phase::Takeoff);
  f.run(10, [](TolissSim& x) { x.gsKt = 140; });
  f.run(10, [](TolissSim& x) { x.onGround = false, x.aglFt = 1000; });
  f.phase(Phase::Climb);
  f.run(100, [](TolissSim& x) { x.aglFt = 20000; });
  f.phase(Phase::Cruise);
  f.run(60, [](TolissSim& x) { x.aglFt = 35000, x.mslFt = 35000; });
  f.run(30, [](TolissSim& x) { x.paxMasks = true; });
  CHECK(f.count("Decompression") == 1);
  f.run(900);
  CHECK(f.count("CabinService") == 0);
}

TEST_CASE(
    "starting airborne in cruise: no departure calls, the descent still "
    "comes") {
  Flight f;
  f.s.onGround = false;
  f.s.aglFt = 35000;
  f.s.mslFt = 35000;
  f.phase(Phase::Cruise);
  f.run(60);
  CHECK(f.out.played.empty());
  f.phase(Phase::Descent);
  f.run(200, [](TolissSim& x) { x.vsFpm = -1500, x.aglFt = 25000; });
  CHECK(f.count("DescentStarted") == 1);
  CHECK(f.count("ArmDoors") == 0);
  CHECK(f.count("AfterTakeoff") == 0);
}

TEST_CASE(
    "starting on the runway with engines running skips boarding and the "
    "briefing") {
  Flight f;
  f.s.enginesRunning = 2;
  f.s.gsKt = 5;
  f.s.beacon = true;
  f.run(120);
  CHECK(f.out.played.empty());
}

TEST_CASE("go-around drops pending landing calls without repeating them") {
  Flight f;
  f.s.onGround = false;
  f.s.aglFt = 12000;
  f.s.mslFt = 12000;
  f.phase(Phase::Cruise);
  f.run(10);
  f.phase(Phase::Descent);
  f.run(150, [](TolissSim& x) { x.vsFpm = -1000, x.aglFt = 8000; });
  REQUIRE(f.count("DescentStarted") == 1);
  f.phase(Phase::Approach);
  f.run(2, [](TolissSim& x) { x.aglFt = 2000; });
  f.phase(Phase::GA);
  f.run(60, [](TolissSim& x) { x.aglFt = 1500, x.vsFpm = 2000; });
  f.phase(Phase::Approach);
  f.run(400, [](TolissSim& x) { x.aglFt = 2500, x.vsFpm = -800; });
  CHECK(f.count("CrewTakeSeats(landing)") <= 1);
}

TEST_CASE("advance: boarding straight to BoardingComplete, then timers") {
  Flight f;
  f.run(5);
  f.run(30, [](TolissSim& x) { x.doorMax = 1; });
  f.doubleFlick();
  f.run(60);
  REQUIRE(f.purser.stageLabel() == "Boarding");
  f.purser.advance();
  f.run(15);
  CHECK(f.count("BoardingComplete") == 1);
  f.run(20, [](TolissSim& x) { x.doorMax = 0, x.beacon = true; });
  REQUIRE(f.count("ArmDoors") == 1);
  f.purser.advance();  // Skips the PreSafetyBriefing delay.
  f.run(5);
  CHECK(f.count("PreSafetyBriefing") == 1);
  f.purser.skip();
  f.run(5);
  CHECK(f.lastOutcome(AnnType::PreSafetyBriefing) == Outcome::Stopped);
  CHECK(f.count("SafetyBriefing") == 1);
}

TEST_CASE("no AC power: nothing plays until power is on") {
  Flight f;
  f.s.acPower = false;
  f.run(5);
  f.run(200, [](TolissSim& x) { x.doorMax = 1; });
  f.doubleFlick();
  CHECK(f.out.played.empty());
  CHECK(f.out.music.empty());
  CHECK(f.purser.stageLabel() == "At the gate");
  f.run(10, [](TolissSim& x) { x.acPower = true; });
  f.doubleFlick();
  f.run(200);
  CHECK(f.count("BoardingWelcome") >= 1);
}

TEST_CASE(
    "power: a transfer leaves the announcement playing, a loss drops it "
    "(Run1(XN), D-13)") {
  Flight f;
  f.out.durations[AnnType::BoardingWelcome] = 60;
  f.run(5, [](TolissSim& x) { x.doorMax = 1; });
  f.doubleFlick();
  REQUIRE(f.runUntil([&] { return f.count("BoardingWelcome") == 1; }, 120));
  f.run(5);
  // Power transfer (< 3 s, e.g. GPU to APU): announcement keeps playing
  // (docs/VP_SPEC.md (D-13)).
  f.run(2, [](TolissSim& x) { x.acPower = false; });
  f.run(5, [](TolissSim& x) { x.acPower = true; });
  CHECK(f.lastOutcome(AnnType::BoardingWelcome) == Outcome::Playing);
  CHECK(f.out.stops == 0);
  // Sustained power loss (>= 3 s): announcement is dropped and counts as
  // played.
  f.run(4, [](TolissSim& x) { x.acPower = false; });
  CHECK(f.lastOutcome(AnnType::BoardingWelcome) == Outcome::PowerLost);
  CHECK(f.out.stops == 1);
  f.run(30, [](TolissSim& x) { x.acPower = true; });
  CHECK(f.count("BoardingWelcome") ==
        1);  // Dropped announcement does not immediately replay on recovery.
}

TEST_CASE("turnaround: the next boarding starts on a trigger, not on its own") {
  Flight f;
  f.set.turnaround = true;
  f.run(5);
  f.boardAndDepart();
  f.run(5, [](TolissSim& x) { x.interphoneOn = true; });
  f.run(5, [](TolissSim& x) { x.interphoneOn = false; });
  f.takeoffAndClimb();
  f.descendAndLand();
  REQUIRE(f.count("DeboardingComplete") == 1);
  CHECK(!f.purser.packLocked());
  CHECK(f.purser.stageLabel() == "At the gate");
  const int welcomes = f.count("BoardingWelcome");
  f.run(400);
  CHECK(f.count("BoardingWelcome") == welcomes);
  f.doubleFlick();
  f.run(60);
  CHECK(f.count("BoardingWelcome") > welcomes);
}

// Boarding start triggers (docs/VP_SPEC.md § 4.1a, D-18, D-34).

TEST_CASE(
    "boarding starts on NO SMOKING flicked twice, never on an open door or a "
    "cabin call (D-18, D-34)") {
  Flight f;
  f.run(5);
  f.run(180, [](TolissSim& x) { x.doorMax = 1, x.doorFwd = 1; });
  CHECK(f.out.played.empty());
  CHECK(f.out.music.empty());
  CHECK(f.purser.nextLabel().find("NO SMOKING flicked twice") !=
        std::string::npos);
  f.purser.cabinCall();
  f.run(30);
  CHECK(f.purser.stageLabel() == "At the gate");
  f.doubleFlick();
  CHECK(f.purser.stageLabel() == "Boarding");
  f.run(60);
  CHECK(f.count("BoardingWelcome") == 1);
  REQUIRE(!f.out.music.empty());
  CHECK(f.out.music.back().second);
}

TEST_CASE(
    "double flick: one flick, two too far apart, a slow one or no AC power "
    "start nothing") {
  Flight f;
  f.run(5);
  f.flick();
  f.run(30);
  f.flick();  // Beyond the 20 s double-flick window.
  CHECK(f.purser.stageLabel() == "At the gate");
  f.run(30);
  f.run(15, [](TolissSim& x) {
    x.noSmoking = 0;
  });  // Exceeds the 10 s max flick duration.
  f.run(1, [](TolissSim& x) { x.noSmoking = 1; });
  f.flick();
  CHECK(f.purser.stageLabel() == "At the gate");
  f.run(30);

  Flight g;
  g.s.acPower = false;
  g.run(5);
  g.doubleFlick();
  g.run(10, [](TolissSim& x) { x.acPower = true; });
  CHECK(g.purser.stageLabel() == "At the gate");
  g.doubleFlick();
  CHECK(g.purser.stageLabel() == "Boarding");
}

TEST_CASE("Advance starts boarding at the gate") {
  Flight f;
  f.run(5);
  f.purser.advance();
  f.run(60);
  CHECK(f.purser.stageLabel() == "Boarding");
}

TEST_CASE(
    "payload: a change at the gate starts boarding; the load the aircraft "
    "restores when it loads doesn't (D-34)") {
  Flight f;
  f.s.payload = 0;
  f.run(5);
  f.run(10, [](TolissSim& x) {
    x.payload = 12000;
  });  // Restored state during the 30 s settle window.
  f.run(60);
  CHECK(f.purser.stageLabel() == "At the gate");
  f.run(5, [](TolissSim& x) { x.payload = 12000.3f; });  // Below deadband.
  CHECK(f.purser.stageLabel() == "At the gate");
  f.run(5, [](TolissSim& x) { x.payload = 15000; });  // Pilot payload entry.
  CHECK(f.purser.stageLabel() == "Boarding");
  f.run(60);
  CHECK(f.count("BoardingWelcome") == 1);
}

// Aircraft turnaround service integration (docs/VP_SPEC.md § 4.1c, D-29).

TEST_CASE(
    "turnaround service: a boarding started by a double flick switches to "
    "following it; loaded is BoardingComplete at once (Run3(XN))") {
  Flight f;
  f.run(5);
  f.run(30, [](TolissSim& x) { x.doorMax = 1, x.doorFwd = 1; });
  f.doubleFlick();
  REQUIRE(f.purser.stageLabel() == "Boarding");
  f.run(300);
  f.run(120, [](TolissSim& x) {
    x.svc.running = true, x.svc.preparing = true, x.svc.state = 1;
  });
  f.run(5, [](TolissSim& x) {
    x.svc.preparing = false, x.svc.boardingStarted = true, x.svc.state = 3;
  });
  CHECK(f.purser.boardingEndsAt() >
        1e11);  // kNever sentinel: estimate dropped once service leads.
  f.purser.cabinCall();  // Single cabin call is ignored while service leads.
  f.run(1500);           // Exceeds old loading estimate; service ends boarding.
  CHECK(f.count("BoardingComplete") == 0);
  REQUIRE(!f.out.music.empty());
  CHECK(f.out.music.back().second);
  f.run(15, [](TolissSim& x) { x.svc.boardingComplete = true; });
  CHECK(f.count("BoardingComplete") == 1);

  Flight g;  // Service already preparing: double flick is ignored.
  g.run(5);
  g.run(10, [](TolissSim& x) {
    x.svc.running = true, x.svc.preparing = true, x.svc.state = 1;
  });
  g.doubleFlick();
  CHECK(g.purser.stageLabel() == "At the gate");
  g.run(5, [](TolissSim& x) {
    x.svc.preparing = false, x.svc.boardingStarted = true, x.svc.state = 3;
  });
  CHECK(g.purser.stageLabel() == "Boarding");
  g.run(60);
  for (int k = 0; k < 3; ++k) {  // Three calls within 5 s override the service.
    g.purser.cabinCall();
    g.run(1);
  }
  g.run(15);
  CHECK(g.count("BoardingComplete") == 1);
}

// Loading estimate, waiting, and departure delay (docs/VP_SPEC.md § 4.1b,
// D-19, D-21, D-35).

namespace {

double hms(int h, int m, int s = 0) { return h * 3600.0 + m * 60.0 + s; }

BoardingPlan etdPlan(double etdSec, int seqno = 1, int pax = 0) {
  BoardingPlan p;
  p.valid = true;
  p.seqno = seqno;
  p.etdSec = secondOfDay(etdSec);
  p.pax = pax;
  p.summary = "test plan";
  return p;
}

}  // namespace

TEST_CASE("loading estimate: the longest of passengers, fuel and cargo") {
  Settings set;
  const LoadingEstimate pax = estimateLoading(150, 1.0, 1.0, 0, 0, set);
  CHECK(pax.pax == doctest::Approx(1200));  // 300 s base + 6 s/pax * 150.
  CHECK(pax.total == doctest::Approx(1200));
  const LoadingEstimate fuel = estimateLoading(150, 1.0, 1.0, 25000, 0, set);
  CHECK(fuel.refuel == doctest::Approx(2500));  // 25,000 kg at 10 kg/s.
  CHECK(fuel.total == doctest::Approx(2500));
  const LoadingEstimate cargo = estimateLoading(150, 1.0, 1.0, 0, 6000, set);
  CHECK(cargo.cargo == doctest::Approx(2400));  // 6,000 kg at 2.5 kg/s.
  CHECK(cargo.total == doctest::Approx(2400));
  CHECK(estimateLoading(0, 0.5, 1.0, 0, 0, set).total ==
        doctest::Approx(300));  // Clamped to 300 s minimum.
}

TEST_CASE(
    "payload watch: armed after 30 s steady at the gate, fires once per "
    "change") {
  PayloadWatch w;
  CHECK(!w.update(0, 100, true));
  CHECK(!w.update(10, 200, true));  // Still settling (< 30 s steady).
  CHECK(w.baseline() < 0);
  CHECK(!w.update(39, 200, true));
  CHECK(!w.update(41, 200, true));  // Steady 31 s (>= 30 s): armed.
  CHECK(w.baseline() == doctest::Approx(200));
  CHECK(!w.update(42, 200.2f, true));  // Below 0.5 noise deadband.
  CHECK(w.update(43, 210, true));
  CHECK(!w.update(44, 220, true));   // Firing disarms until steady again.
  CHECK(!w.update(50, 220, false));  // Ineligible: tracks without arming.
  CHECK(!w.update(90, 300, false));
  CHECK(!w.update(91, 300, true));
  CHECK(!w.update(120, 300, true));
  CHECK(w.update(125, 0, true));    // Re-armed at t=120 (steady since t=90).
  CHECK(!w.update(126, -1, true));  // Negative payload means unknown.
}

TEST_CASE(
    "loading estimate: without a plan the doors close when everyone is "
    "aboard; beacon, pushback, engines or slides end it sooner") {
  // 150 pax on A321 (typeFactor 1.25): (300 + 6 * 150) * 1.25 = 1500 s +/- 15%
  // -> [1275, 1725] s.
  Flight f;
  f.run(5);
  f.run(20, [](TolissSim& x) { x.doorMax = 1, x.doorFwd = 1; });
  f.doubleFlick();
  REQUIRE(f.purser.stageLabel() == "Boarding");
  const double len = f.purser.boardingEndsAt() - f.t;
  CHECK(len > 1275 - 10);
  CHECK(len < 1725);
  CHECK(f.purser.nextLabel().find("BoardingWelcome") != std::string::npos);
  bool listed = false;
  for (const std::string& p : f.purser.pendingLabels())
    listed = listed || p.rfind("BoardingComplete, doors close in ", 0) == 0;
  CHECK(listed);
  const double end = f.purser.boardingEndsAt();
  REQUIRE(f.runUntil([&] { return f.count("BoardingComplete") == 1; }, 1800));
  CHECK(f.t == doctest::Approx(end).epsilon(0.002));

  const std::function<void(TolissSim&)> enders[] = {
      [](TolissSim& x) { x.beacon = true; },
      [](TolissSim& x) { x.gsKt = 2; },
      [](TolissSim& x) { x.enginesRunning = 1; },
      [](TolissSim& x) { x.slidesArmed = true; },
  };
  for (const auto& end : enders) {
    Flight g;
    g.run(5);
    g.run(60, [](TolissSim& x) { x.doorMax = 1; });
    g.doubleFlick();
    REQUIRE(g.purser.stageLabel() == "Boarding");
    g.run(20, end);
    CHECK(g.count("BoardingComplete") == 1);
    CHECK(g.indexOf("BoardingComplete") < g.indexOf("ArmDoors"));
  }
}

TEST_CASE(
    "loading estimate: loaded early, the cabin waits with the music until the "
    "ETD - 10 min; a cabin call then closes the doors (D-19, D-21)") {
  Flight f;
  f.s.zuluSec = hms(12, 0);
  f.purser.setBoardingPlan(etdPlan(hms(13, 0)));
  f.run(5);
  f.run(20, [](TolissSim& x) { x.doorMax = 1, x.doorFwd = 1; });
  f.doubleFlick();
  REQUIRE(f.purser.stageLabel() == "Boarding");
  const double loaded =
      f.purser.boardingStartedAt() + f.purser.loadingEstimate().total;
  const double close = f.t + (hms(12, 50) - f.s.zuluSec);
  CHECK(f.purser.boardingEndsAt() == doctest::Approx(close).epsilon(0.0005));
  REQUIRE(f.runUntil(
      [&] { return f.purser.stageLabel().rfind("Everyone aboard", 0) == 0; },
      2000));
  CHECK(f.t == doctest::Approx(loaded).epsilon(0.002));
  CHECK(f.purser.stageLabel() == "Everyone aboard, doors close 12:50Z");
  const int welcomes = f.count("BoardingWelcome");
  f.run(600);
  CHECK(f.count("BoardingWelcome") ==
        welcomes);  // Welcomes pause while waiting (docs/VP_SPEC.md § 4.1b).
  REQUIRE(!f.out.music.empty());
  CHECK(f.out.music.back().second);
  CHECK(f.count("BoardingComplete") == 0);
  REQUIRE(f.runUntil([&] { return f.count("BoardingComplete") == 1; }, 1500));
  CHECK(f.s.zuluSec == doctest::Approx(hms(12, 50)).epsilon(0.0002));

  Flight g;  // Cabin call while waiting closes doors immediately.
  g.s.zuluSec = hms(12, 0);
  g.purser.setBoardingPlan(etdPlan(hms(13, 0)));
  g.run(5);
  g.doubleFlick();
  REQUIRE(g.runUntil(
      [&] { return g.purser.boardingStage() == BoardingStage::Waiting; },
      2000));
  g.purser.cabinCall();
  g.run(10);
  CHECK(g.count("BoardingComplete") == 1);
  CHECK(g.s.zuluSec < hms(12, 45));
}

TEST_CASE(
    "loading estimate: loaded late, boarding is delayed; DepartureDelayed "
    "once at the ETD + 10 min, when the pack has it (D-19, D-35)") {
  Flight f;
  f.s.zuluSec = hms(12, 0);
  f.purser.setBoardingPlan(etdPlan(hms(12, 5)));
  f.run(5);
  f.doubleFlick();
  REQUIRE(f.purser.stageLabel().rfind("Boarding, delayed ", 0) == 0);
  CHECK(f.purser.boardingDelay() > 20 * 60);
  // Delayed past ETD - 10 min: doors close when loading finishes.
  CHECK(f.purser.boardingEndsAt() ==
        doctest::Approx(f.purser.boardingStartedAt() +
                        f.purser.loadingEstimate().total));
  REQUIRE(f.runUntil([&] { return f.count("DepartureDelayed") == 1; }, 1300));
  CHECK(f.s.zuluSec == doctest::Approx(hms(12, 15)).epsilon(0.0002));
  REQUIRE(f.runUntil([&] { return f.count("BoardingComplete") == 1; }, 1500));
  CHECK(f.count("DepartureDelayed") == 1);

  Flight g;  // Pack lacks DepartureDelayed: only a note; Status stays delayed.
  g.out.missing = {AnnType::DepartureDelayed};
  g.s.zuluSec = hms(12, 0);
  g.purser.setBoardingPlan(etdPlan(hms(12, 5)));
  g.run(5);
  g.doubleFlick();
  REQUIRE(g.runUntil([&] { return g.s.zuluSec > hms(12, 16); }, 1300));
  CHECK(g.count("DepartureDelayed") == 0);
  CHECK(g.purser.stageLabel().rfind("Boarding, delayed ", 0) == 0);
}

TEST_CASE("loading estimate: refuelling or cargo can take longest") {
  Flight f;
  f.s.zuluSec = hms(12, 0);
  BoardingPlan p = etdPlan(hms(13, 30));
  p.rampFuelKg = 30000;
  f.purser.setBoardingPlan(p);
  f.s.fuelKg = 5000;
  f.run(5);
  f.doubleFlick();
  CHECK(f.purser.loadingEstimate().refuel == doctest::Approx(2500));
  CHECK(f.purser.loadingEstimate().total == doctest::Approx(2500));

  Flight g;
  g.s.cargoKg = 6000;
  g.run(5);
  g.doubleFlick();
  CHECK(g.purser.loadingEstimate().cargo == doctest::Approx(2400));
  CHECK(g.purser.loadingEstimate().total == doctest::Approx(2400));
}

TEST_CASE(
    "start-by hint: before boarding, the time to start boarding for the doors "
    "to close on time (§ 4.1a)") {
  Flight f;
  f.s.zuluSec = hms(12, 0);
  f.purser.setBoardingPlan(etdPlan(hms(13, 0), 1, 150));
  f.run(5);
  const double factor = tolissType(toliss::Family::A321, true).typeFactor;
  const double by = f.purser.startBySec(f.set);
  // ETD - 10 min margin - (5 min prep + 20 min estimate for 150 pax) * factor.
  CHECK(by == doctest::Approx(hms(13, 0) - 600 - 300 * factor - 1200 * factor));
  CHECK(f.purser.nextLabel().find("Start boarding by " + zuluLabel(by)) == 0);
  f.doubleFlick();
  CHECK(f.purser.startBySec(f.set) < 0);

  Flight g;  // No SimBrief plan: no start-by hint.
  g.run(5);
  CHECK(g.purser.startBySec(g.set) < 0);
  CHECK(g.purser.nextLabel().rfind("Boarding starts on a payload change", 0) ==
        0);
}

TEST_CASE(
    "clock check: an ETD over 180 min from the X-Plane clock isn't used; "
    "setting the clock uses it again") {
  Flight f;
  f.s.zuluSec = hms(14, 0);
  f.purser.setBoardingPlan(etdPlan(hms(22, 0)));
  f.run(5);
  CHECK(f.purser.boardingNote().find("8:00 h away") != std::string::npos);
  CHECK(f.purser.startBySec(f.set) < 0);
  f.doubleFlick();
  REQUIRE(f.purser.stageLabel() == "Boarding");
  const double len = f.purser.boardingEndsAt() - f.t;
  CHECK(len > 1275 - 10);  // Ignores mismatched ETD; uses loading estimate
                           // (1500 s +/- 15%).
  CHECK(len < 1725);
  CHECK(f.purser.boardingNote().find("X-Plane clock") != std::string::npos);

  Flight g;
  g.s.zuluSec = hms(14, 0);
  g.purser.setBoardingPlan(etdPlan(hms(22, 0)));
  g.run(10);
  REQUIRE(!g.purser.boardingNote().empty());
  g.s.zuluSec = hms(21, 0);
  g.run(5);
  CHECK(g.purser.boardingNote().empty());
  CHECK(g.purser.startBySec(g.set) >= 0);
}

TEST_CASE("boarding music survives a power transfer, not a power loss") {
  // Power loss < 3 s is treated as a transfer (cut-out silences audio without
  // stopping the playlist); >= 3 s stops music until power returns
  // (docs/VP_SPEC.md (D-31)).
  Flight f;
  f.run(5);
  f.run(30, [](TolissSim& x) { x.doorMax = 1, x.doorFwd = 1; });
  f.doubleFlick();
  f.run(60);
  REQUIRE(f.purser.stageLabel() == "Boarding");
  REQUIRE(!f.out.music.empty());
  REQUIRE(f.out.music.back().second);
  const size_t changes = f.out.music.size();
  f.run(2, [](TolissSim& x) { x.acPower = false; });
  f.run(10, [](TolissSim& x) { x.acPower = true; });
  CHECK(f.out.music.size() == changes);
  f.run(5, [](TolissSim& x) { x.acPower = false; });
  REQUIRE(f.out.music.size() == changes + 1);
  CHECK(!f.out.music.back().second);
  f.run(2, [](TolissSim& x) { x.acPower = true; });
  CHECK(f.out.music.back().second);
}

TEST_CASE(
    "music: the player losing the music gets it back on the next tick "
    "(Run3(XN))") {
  Flight f;
  f.run(5);
  f.doubleFlick();
  f.run(30);
  REQUIRE(f.out.musicOn());
  f.out.dropMusic();
  f.run(0.25);
  CHECK(f.out.musicOn());
  CHECK(f.out.music.back().second);
}

TEST_CASE(
    "music before boarding (D-36): off by default; on, from AC power with a "
    "door open or the turnaround service preparing, into boarding") {
  Flight f;
  f.run(5);
  f.run(60, [](TolissSim& x) { x.doorMax = 1; });
  CHECK(f.out.music.empty());

  Flight g;
  g.set.preboardMusic = true;
  g.s.acPower = false;
  g.run(5);
  g.run(30, [](TolissSim& x) { x.doorMax = 1; });
  CHECK(g.out.music.empty());
  g.run(10, [](TolissSim& x) { x.acPower = true; });
  REQUIRE(g.out.music.size() == 1);
  CHECK(g.out.music.back().second);
  g.doubleFlick();
  g.run(60);
  CHECK(g.out.music.size() ==
        1);  // Boarding continues the existing music stream without restarting.
  CHECK(g.count("BoardingWelcome") == 1);

  Flight h;  // Departure (beacon on) stops pre-boarding music.
  h.set.preboardMusic = true;
  h.run(5);
  h.run(30, [](TolissSim& x) { x.doorMax = 1; });
  REQUIRE(h.out.musicOn());
  h.run(10, [](TolissSim& x) { x.beacon = true; });
  CHECK(!h.out.musicOn());

  Flight
      k;  // Turnaround service preparation starts music even with doors shut.
  k.set.preboardMusic = true;
  k.run(5);
  CHECK(!k.out.musicOn());
  k.run(10, [](TolissSim& x) {
    x.svc.running = true, x.svc.preparing = true, x.svc.state = 1;
  });
  CHECK(k.out.musicOn());
}

TEST_CASE(
    "Run1: ToLiss AUTO closing L1 mid-boarding, then AUTO -> OPEN, doesn't end "
    "boarding") {
  // Regression test (docs/VP_SPEC.md (D-1)): ToLiss AUTO doors close L1 ~13 min
  // after aircraft load even mid-boarding, and the pilot may reopen L1
  // manually. Door events must never prematurely trigger BoardingComplete,
  // shift the doors-close time, or stop boarding music.
  Flight f;
  f.purser.setAircraft(tolissType(toliss::Family::A320, true));
  f.s.zuluSec = hms(3, 12, 9);
  f.s.pax = 121;
  f.s.acPower = false;
  f.purser.setBoardingPlan(etdPlan(hms(4, 0), 1, 121));
  f.run(105, [](TolissSim& x) { x.doorMax = 1, x.doorFwd = 1; });
  f.run(569, [](TolissSim& x) { x.acPower = true; });
  CHECK(f.out.played.empty());
  f.doubleFlick();
  f.run(116);
  REQUIRE(f.purser.stageLabel() == "Boarding");
  const double end = f.purser.boardingEndsAt();
  f.run(6, [](TolissSim& x) {
    x.doorMax = 0, x.doorFwd = 0;
  });  // ToLiss AUTO closes L1.
  f.run(21);
  f.run(30, [](TolissSim& x) {
    x.doorMax = 1, x.doorFwd = 1;
  });  // Pilot manually reopens L1.
  f.run(300, [](TolissSim& x) {
    x.doorMax = 0, x.doorFwd = 0;
  });  // L1 closes again.
  CHECK(f.count("BoardingComplete") == 0);
  CHECK(f.purser.boardingEndsAt() == doctest::Approx(end));
  REQUIRE(!f.out.music.empty());
  CHECK(f.out.music.back().second);
  REQUIRE(f.runUntil([&] { return f.count("BoardingComplete") == 1; }, 2400));
  CHECK(f.t == doctest::Approx(end).epsilon(0.001));
  f.run(60, [](TolissSim& x) {
    x.doorMax = 1;
  });  // Reopening a door after BoardingComplete must not restart boarding.
  CHECK(f.purser.stageLabel() == "Boarding complete");
  f.run(20, [](TolissSim& x) { x.beacon = true; });
  f.run(150, [](TolissSim& x) { x.doorMax = 0; });
  CHECK(f.count("ArmDoors") == 1);
  CHECK(f.count("BoardingComplete") == 1);
}

// Pilot signals: cabin calls and NO SMOKING flicks (docs/VP_SPEC.md § 4.3a,
// D-21, D-23, D-25, D-35, D-37).

TEST_CASE(
    "a cabin call during boarding halves the loading time; three within 5 s "
    "complete it (D-21)") {
  Flight f;
  f.run(5);
  f.run(120, [](TolissSim& x) { x.doorMax = 1; });
  f.doubleFlick();
  f.run(60);
  REQUIRE(f.purser.stageLabel() == "Boarding");
  const double left = f.purser.boardingEndsAt() - f.t;
  f.purser.cabinCall();
  f.run(0.25);
  CHECK(f.purser.boardingEndsAt() - f.t ==
        doctest::Approx(left / 2).epsilon(0.01));
  CHECK(f.count("BoardingComplete") == 0);
  f.run(30);
  CHECK(f.count("BoardingComplete") == 0);
  for (int k = 0; k < 3; ++k) {
    f.purser.cabinCall();
    f.run(1);
  }
  CHECK(f.runUntil([&] { return f.count("BoardingComplete") == 1; }, 20));
  CHECK(f.count("ArmDoors") ==
        0);  // ArmDoors still requires beacon, movement, or engines.
}

TEST_CASE(
    "a NO SMOKING flick during the safety briefing makes the cabin check "
    "quick (Fenix expedite)") {
  Flight f;
  f.set.expediteSeconds = 10;
  f.run(5);
  f.run(20, [](TolissSim& x) {
    x.beacon = true, x.enginesRunning = 2, x.gsKt = 2;
  });
  REQUIRE(f.runUntil([&] { return f.count("SafetyBriefing") == 1; }, 200));
  const double briefingStart = f.t;
  f.flick();  // Has not taxied (> 5 kt), so flick expedites check rather than
              // signalling line-up.
  // Fixture briefing is 150 s, plus <= 10 s expedited check and chain gap.
  REQUIRE(f.runUntil([&] { return f.purser.calling(); }, 400));
  CHECK(f.t - briefingStart < 150 + 10 + 4);
  CHECK(f.count("CrewTakeSeats(takeoff)") == 0);
  CHECK(f.lastOutcome(AnnType::SafetyBriefing) ==
        Outcome::Played);  // Expedite lets the active briefing finish.
}

TEST_CASE(
    "a NO SMOKING flick during the cabin check before takeoff hurries it; a "
    "cabin call doesn't") {
  Flight f;
  f.out.durations[AnnType::SafetyBriefing] = 20;
  f.run(5);
  f.run(20, [](TolissSim& x) {
    x.beacon = true, x.enginesRunning = 2, x.gsKt = 2;
  });
  REQUIRE(f.runUntil(
      [&] { return f.lastOutcome(AnnType::SafetyBriefing) == Outcome::Played; },
      300));
  f.run(5);  // Normal cabin check takes ~2 min for 150 pax on A321.
  REQUIRE(!f.purser.calling());
  f.purser.cabinCall();  // Cabin calls do not expedite pre-takeoff checks
                         // (docs/VP_SPEC.md § 4.3a).
  f.run(20);
  REQUIRE(!f.purser.calling());
  f.flick();
  CHECK(f.runUntil([&] { return f.purser.calling(); }, 20));
}

TEST_CASE(
    "a cabin call in the descent expedites the cabin check before landing") {
  Flight f;
  f.s.onGround = false;
  f.s.aglFt = 30000;
  f.s.mslFt = 30000;
  f.phase(Phase::Cruise);
  f.run(10);
  f.phase(Phase::Descent);
  f.run(5, [](TolissSim& x) { x.vsFpm = -2000; });
  f.purser.cabinCall();  // Arrives before DescentStarted; expedites the check
                         // that follows it.
  REQUIRE(f.runUntil(
      [&] { return f.lastOutcome(AnnType::DescentStarted) == Outcome::Played; },
      200));
  f.run(1, [](TolissSim& x) {
    x.aglFt = 9000;
  });  // Below 10,000 ft AGL ready height (docs/VP_SPEC.md § 4.1).
  CHECK(f.runUntil([&] { return f.purser.calling(); }, 25));
}

TEST_CASE(
    "a cabin call in the climb or cruise is Turbulence, at most every 2 min; "
    "SeatbeltSignOn without the file (D-35)") {
  Flight f;
  f.s.onGround = false;
  f.s.aglFt = 30000;
  f.s.mslFt = 30000;
  f.phase(Phase::Cruise);
  f.run(10);
  f.purser.cabinCall();
  f.run(10);
  CHECK(f.count("Turbulence") == 1);
  f.purser.cabinCall();
  f.run(10);
  CHECK(f.count("Turbulence") == 1);
  f.run(110);
  f.purser.cabinCall();
  f.run(10);
  CHECK(f.count("Turbulence") == 2);

  Flight g;
  g.out.missing = {AnnType::Turbulence};
  g.s.onGround = false;
  g.s.aglFt = 30000;
  g.s.mslFt = 30000;
  g.phase(Phase::Cruise);
  g.run(10);
  g.purser.cabinCall();
  g.run(10);
  CHECK(g.count("Turbulence") == 0);
  CHECK(g.count("SeatbeltSignOn") == 1);
}

TEST_CASE(
    "cruise: a NO SMOKING flick is the top of descent: DescentStarted now, the "
    "cabin service dropped (D-37)") {
  Flight f;
  f.s.onGround = false;
  f.s.aglFt = 20000;
  f.s.mslFt = 20000;
  f.phase(Phase::Climb);
  f.run(10);
  f.flick();  // Flick in Climb after AfterTakeoff has no effect
              // (docs/VP_SPEC.md § 4.3a).
  CHECK(f.out.played.empty());
  f.phase(Phase::Cruise);
  f.run(60, [](TolissSim& x) { x.aglFt = 36000, x.mslFt = 36000; });
  f.flick();
  f.run(10);
  CHECK(f.count("DescentStarted") == 1);
  CHECK(f.lastOutcome(AnnType::CabinService) == Outcome::Skipped);
  f.run(900);
  CHECK(f.count("CabinService") == 0);
  f.phase(Phase::Descent);
  f.run(1, [](TolissSim& x) { x.vsFpm = -2000, x.aglFt = 9000; });
  REQUIRE(f.runUntil([&] { return f.purser.calling(); }, 300));
  CHECK(f.count("DescentStarted") ==
        1);  // Entering Phase::Descent does not repeat DescentStarted.
  f.answerCab();
  f.flick();
  f.run(10);
  CHECK(f.count("CrewTakeSeats(landing)") == 1);
}

// ToLiss takeoff/touchdown cross-checks and uninitialized-FMS phase estimation
// (docs/VP_SPEC.md § 4.1, § 4.2, D-20).

TEST_CASE(
    "takeoff thrust from the thrust levers when the FMGS stays at PreFlight") {
  Flight f;
  f.run(5);
  f.run(30, [](TolissSim& x) { x.doorMax = 1; });
  f.doubleFlick();
  f.run(60);
  f.run(20, [](TolissSim& x) {
    x.doorMax = 0, x.beacon = true, x.enginesRunning = 2, x.gsKt = 2;
  });
  f.run(75);
  REQUIRE(f.count("SafetyBriefing") == 1);
  f.run(5, [](TolissSim& x) {
    x.gsKt = 8, x.throttleMax = 0.88f;
  });  // Thrust levers at FLX detent while rolling; FMS stays PreFlight.
  CHECK(f.lastOutcome(AnnType::SafetyBriefing) == Outcome::Stopped);
}

TEST_CASE("takeoff thrust from the ECAM flight phase") {
  Flight f;
  f.run(5);
  f.run(30, [](TolissSim& x) { x.doorMax = 1; });
  f.doubleFlick();
  f.run(60);
  f.run(20, [](TolissSim& x) {
    x.doorMax = 0, x.beacon = true, x.enginesRunning = 2, x.gsKt = 2;
  });
  f.run(75);
  REQUIRE(f.count("SafetyBriefing") == 1);
  f.run(2, [](TolissSim& x) {
    x.ecamPhase = 3;
  });  // ECAM phase 3 = takeoff power set, before ground roll.
  CHECK(f.lastOutcome(AnnType::SafetyBriefing) == Outcome::Stopped);
}

TEST_CASE("thrust levers below the FLX detent are not takeoff thrust") {
  Flight f;
  f.run(5);
  f.run(30, [](TolissSim& x) { x.doorMax = 1; });
  f.doubleFlick();
  f.run(60);
  f.run(20, [](TolissSim& x) {
    x.doorMax = 0, x.beacon = true, x.enginesRunning = 2, x.gsKt = 2;
  });
  f.run(75);
  REQUIRE(f.count("SafetyBriefing") == 1);
  f.run(10, [](TolissSim& x) {
    x.gsKt = 15, x.throttleMax = 0.3f;
  });  // Taxi thrust (below FLX detent).
  CHECK(f.lastOutcome(AnnType::SafetyBriefing) == Outcome::Playing);
}

TEST_CASE(
    "no FMGS: an estimated phase still gives AfterTakeoff, CabinService and "
    "DescentStarted") {
  Flight f;
  f.run(5);
  f.boardAndDepart();
  f.run(5, [](TolissSim& x) { x.interphoneOn = true; });
  f.run(5, [](TolissSim& x) { x.interphoneOn = false; });
  // FMS phase stays at PreFlight (0) all flight; QPAC phase hints and altitude
  // drive phase estimation (docs/VP_SPEC.md (D-20)).
  f.run(30, [](TolissSim& x) {
    x.gsKt = 140, x.throttleMax = 0.88f, x.ecamPhase = 4;
  });
  f.run(20, [](TolissSim& x) {
    x.onGround = false, x.aglFt = 800, x.vsFpm = 2500, x.ecamPhase = 5,
    x.qpacPhase = 6;
  });
  CHECK(
      !f.purser.phaseEstimated());  // Estimator activates after 30 s airborne.
  f.run(200, [](TolissSim& x) {
    x.aglFt = 8000, x.mslFt = 8000, x.qpacPhase = 8, x.throttleMax = 0.7f;
  });
  CHECK(f.purser.phaseEstimated());
  CHECK(f.count("AfterTakeoff") == 1);
  f.run(300, [](TolissSim& x) { x.aglFt = 30000, x.mslFt = 30000; });
  f.run(900, [](TolissSim& x) {
    x.vsFpm = 0, x.aglFt = 34000, x.mslFt = 34000;
  });  // Level flight infers Cruise without an FMS cruise altitude.
  CHECK(f.purser.phase() == Phase::Cruise);
  CHECK(f.count("CabinService") == 1);
  f.run(300, [](TolissSim& x) {
    x.vsFpm = -2000, x.aglFt = 20000, x.mslFt = 20000;
  });
  CHECK(f.purser.phase() == Phase::Descent);
  CHECK(f.count("DescentStarted") == 1);
  f.run(400, [](TolissSim& x) {
    x.aglFt = 3000, x.mslFt = 3000, x.qpacPhase = 9, x.gearLeverDown = 1;
  });
  CHECK(f.purser.phase() == Phase::Approach);
  CHECK(f.count("CrewTakeSeats(landing)") == 1);
}

TEST_CASE("touchdown from the ECAM flight phase drops the landing calls") {
  Flight f;
  f.s.onGround = false;
  f.s.aglFt = 9000;
  f.s.mslFt = 9000;
  f.phase(Phase::Descent);
  f.run(150, [](TolissSim& x) { x.vsFpm = -1000; });
  f.phase(Phase::Approach);
  f.run(5, [](TolissSim& x) { x.aglFt = 20; });
  f.run(5, [](TolissSim& x) {
    x.ecamPhase = 8;
  });  // ECAM phase 8 (touchdown) fires before onGround becomes true.
  f.run(150, [](TolissSim& x) {
    x.onGround = true, x.aglFt = 0, x.gsKt = 20, x.ecamPhase = 9;
  });
  CHECK(f.count("AfterLanding") == 1);
}

// Departure pacing, line-up/landing signals, hot starts, settle, and
// turnaround (docs/VP_SPEC.md § 4.1–4.4).

TEST_CASE(
    "the safety briefing waits for the aircraft to move: 20-40 s after, and 60 "
    "s after ArmDoors (D-22)") {
  Flight f;
  f.run(5);
  f.run(30, [](TolissSim& x) { x.doorMax = 1; });
  f.doubleFlick();
  f.run(60);
  f.run(20, [](TolissSim& x) {
    x.doorMax = 0, x.beacon = true;
  });  // Beacon on at gate (no pushback movement yet).
  REQUIRE(f.count("ArmDoors") == 1);
  f.run(600);
  CHECK(f.count("PreSafetyBriefing") == 0);
  bool listed = false;
  for (const std::string& l : f.purser.pendingLabels())
    listed = listed || l.find("when the aircraft moves") != std::string::npos;
  CHECK(listed);
  const double push = f.t;
  f.run(0.25, [](TolissSim& x) { x.gsKt = 2; });
  REQUIRE(f.runUntil([&] { return f.count("PreSafetyBriefing") == 1; }, 60));
  CHECK(f.t - push >= 20 - 0.5);
  CHECK(f.t - push <= 40 + 0.5);

  Flight
      g;  // Immediate pushback still respects the 60 s minimum after ArmDoors.
  g.run(5);
  g.run(30, [](TolissSim& x) { x.doorMax = 1; });
  g.doubleFlick();
  g.run(60);
  g.run(0.25, [](TolissSim& x) { x.doorMax = 0, x.beacon = true, x.gsKt = 2; });
  const double armed = g.t;
  REQUIRE(g.runUntil([&] { return g.count("PreSafetyBriefing") == 1; }, 200));
  CHECK(g.t - armed >=
        60 + 8 - 1);  // Default 8 s clip duration for ArmDoors plus 60 s delay.
}

TEST_CASE(
    "line-up: strobe ON (not AUTO) or a NO SMOKING flick once taxiing fire "
    "seats for takeoff (D-23)") {
  Flight f;
  f.run(5);
  f.boardAndDepart();
  f.answerCab();
  f.run(30, [](TolissSim& x) {
    x.strobeOn = 0;
  });  // Strobe at AUTO (not ON) does not count.
  CHECK(f.count("CrewTakeSeats(takeoff)") == 0);
  f.run(10, [](TolissSim& x) { x.strobeOn = 1; });
  CHECK(f.count("CrewTakeSeats(takeoff)") == 1);

  Flight g;  // boardAndDepart() reaches 15 kt taxi speed, so flick signals
             // line-up.
  g.run(5);
  g.boardAndDepart();
  g.answerCab();
  REQUIRE(g.count("CrewTakeSeats(takeoff)") == 0);
  g.flick();
  g.run(10);
  CHECK(g.count("CrewTakeSeats(takeoff)") == 1);
}

TEST_CASE(
    "line-up: an early signal hurries the cabin check; seats follow "
    "CabinSecured (D-23)") {
  Flight f;
  f.set.expediteSeconds = 10;
  f.run(5);
  f.run(20, [](TolissSim& x) {
    x.beacon = true, x.enginesRunning = 2, x.gsKt = 2;
  });
  REQUIRE(f.runUntil([&] { return f.count("SafetyBriefing") == 1; }, 200));
  const double start = f.t;
  f.run(5, [](TolissSim& x) { x.landingLights = true; });
  REQUIRE(f.runUntil([&] { return f.purser.calling(); }, 400));
  CHECK(f.t - start < 150 + 10 + 4);
  CHECK(f.lastOutcome(AnnType::SafetyBriefing) ==
        Outcome::Played);  // Early line-up signal lets the briefing finish.
  CHECK(f.count("CrewTakeSeats(takeoff)") ==
        0);  // Waits until CabinSecured is answered.
  f.answerCab();
  CHECK(f.runUntil([&] { return f.count("CrewTakeSeats(takeoff)") == 1; }, 30));
}

TEST_CASE(
    "line-up: without a signal before takeoff thrust, CrewTakeSeats expires "
    "(D-23)") {
  Flight f;
  f.run(5);
  f.boardAndDepart();
  f.answerCab();
  f.phase(Phase::Takeoff);
  f.run(10, [](TolissSim& x) { x.gsKt = 60; });
  CHECK(f.count("CrewTakeSeats(takeoff)") == 0);
  CHECK(f.lastOutcome(AnnType::CrewTakeSeats, CallContext::Takeoff) ==
        Outcome::Expired);
}

TEST_CASE(
    "climb: a NO SMOKING flick means crew may leave their seats: AfterTakeoff "
    "now; a cabin call there is Turbulence (D-25, D-35)") {
  for (int useCall = 0; useCall < 2; ++useCall) {
    Flight f;
    f.run(5);
    f.boardAndDepart();
    f.answerCab();
    f.lineUp();
    f.phase(Phase::Takeoff);  // Hold FMS in Takeoff so AfterTakeoff can only
                              // come from the pilot flick.
    f.run(30, [](TolissSim& x) { x.gsKt = 140; });
    f.run(20, [](TolissSim& x) {
      x.onGround = false, x.aglFt = 2200, x.vsFpm = 2000;
    });
    REQUIRE(f.count("AfterTakeoff") == 0);
    if (useCall)
      f.purser.cabinCall();
    else
      f.flick();
    f.run(10);
    CHECK(f.count("AfterTakeoff") == (useCall ? 0 : 1));
    CHECK(f.count("Turbulence") == (useCall ? 1 : 0));
  }
}

TEST_CASE(
    "landing: CabinSecured in the approach window; seats on a NO SMOKING "
    "flick, not a slow one (D-24)") {
  Flight f;
  f.s.onGround = false;
  f.s.aglFt = 12000;
  f.s.mslFt = 12000;
  f.s.gearLeverDown = 0;
  f.phase(Phase::Cruise);
  f.run(10);
  f.phase(Phase::Descent);
  f.run(150, [](TolissSim& x) { x.vsFpm = -1000, x.aglFt = 8000; });
  REQUIRE(f.count("DescentStarted") == 1);
  REQUIRE(f.runUntil([&] { return f.purser.calling(); }, 300));
  f.answerCab();
  CHECK(f.count("CabinSecured(landing)#ip") == 1);
  f.run(60);
  CHECK(f.count("CrewTakeSeats(landing)") == 0);
  f.run(20, [](TolissSim& x) {
    x.noSmoking = 0;
  });  // Exceeds the 10 s max flick duration.
  f.run(5, [](TolissSim& x) { x.noSmoking = 1; });
  CHECK(f.count("CrewTakeSeats(landing)") == 0);
  f.run(3, [](TolissSim& x) { x.noSmoking = 0; });
  f.run(10, [](TolissSim& x) { x.noSmoking = 1; });
  CHECK(f.count("CrewTakeSeats(landing)") == 1);
}

TEST_CASE(
    "landing: below 1,000 ft the gear down no longer brings the seats call "
    "(D-24)") {
  Flight f;
  f.s.onGround = false;
  f.s.aglFt = 12000;
  f.s.mslFt = 12000;
  f.s.gearLeverDown = 0;
  f.phase(Phase::Cruise);
  f.run(10);
  f.phase(Phase::Descent);
  f.run(150, [](TolissSim& x) { x.vsFpm = -1000, x.aglFt = 8000; });
  REQUIRE(f.runUntil([&] { return f.purser.calling(); }, 300));
  f.answerCab();
  f.phase(Phase::Approach);
  f.run(30, [](TolissSim& x) { x.aglFt = 800; });
  f.run(30, [](TolissSim& x) { x.gearLeverDown = 1; });
  CHECK(f.count("CrewTakeSeats(landing)") == 0);
}

TEST_CASE(
    "APPhase back to PreFlight after engine shutdown is not an uninitialized "
    "FMGS (Run2)") {
  Flight f;
  f.run(5);
  f.boardAndDepart();
  f.answerCab();
  f.lineUp();
  f.takeoffAndClimb();
  f.descendAndLand();
  f.phase(Phase::PreFlight);  // ToLiss resets APPhase to PreFlight on engine
                              // shutdown (docs/VP_SPEC.md § 4.2).
  f.run(120);
  CHECK(!f.purser.phaseEstimated());
}

TEST_CASE(
    "hot start: parked with engines running skips boarding until they are shut "
    "down at the gate") {
  Flight f;
  f.s.enginesRunning = 2;
  f.s.parkBrake = true;
  f.run(5);
  CHECK(f.purser.boardingNote().find("Shut the engines down at the gate") !=
        std::string::npos);
  f.doubleFlick();
  f.run(60, [](TolissSim& x) { x.doorMax = 1, x.doorFwd = 1; });
  CHECK(f.count("BoardingWelcome") == 0);
  CHECK(f.count("PreSafetyBriefing") ==
        0);  // Even after skipping boarding, PreSafetyBriefing waits for
             // movement (docs/VP_SPEC.md (D-22)).
  f.run(30, [](TolissSim& x) { x.enginesRunning = 0; });
  CHECK(f.purser.boardingNote().empty());
  CHECK(f.purser.stageLabel() == "At the gate");
  f.doubleFlick();
  CHECK(f.purser.stageLabel() == "Boarding");
}

TEST_CASE(
    "settle: groundspeed while X-Plane settles the aircraft is not taken for "
    "movement") {
  Flight f;
  f.settled = true;  // Bypass Flight::run()'s auto-advance to exercise the
                     // 10 s settle window.
  f.run(2, [](TolissSim& x) {
    x.gsKt = 3;
  });  // Spurious groundspeed during the initial 10 s settle after load.
  f.run(20, [](TolissSim& x) { x.gsKt = 0; });
  CHECK(f.purser.stageLabel() == "At the gate");
  f.run(30, [](TolissSim& x) { x.doorMax = 1, x.doorFwd = 1; });
  f.doubleFlick();
  CHECK(f.purser.stageLabel() == "Boarding");
}

TEST_CASE(
    "turnaround off: flight complete; a new SimBrief OFP from here starts the "
    "next flight (D-26)") {
  Flight f;  // set.turnaround is false by default.
  f.purser.setBoardingPlan(etdPlan(
      hms(23, 35),
      1));  // s.zuluSec stays unset (-1), tracking seqno without timing doors.
  f.run(5);
  f.boardAndDepart();
  f.answerCab();
  f.lineUp();
  f.purser.setBoardingPlan(
      BoardingPlan{});  // Clears plan in flight, matching leaving origin.
  f.takeoffAndClimb();
  f.descendAndLand();
  REQUIRE(f.count("DeboardingComplete") == 1);
  f.run(10);
  CHECK(f.purser.flightComplete());
  CHECK(f.purser.stageLabel() == "Flight complete");
  CHECK(f.purser.packLocked());
  const int welcomes = f.count("BoardingWelcome");
  f.run(600);
  CHECK(f.count("BoardingWelcome") == welcomes);
  f.purser.setBoardingPlan(
      etdPlan(hms(23, 35), 1));  // Same seqno (1) does not start a new flight.
  f.run(30);
  CHECK(f.purser.flightComplete());
  f.purser.setBoardingPlan(
      etdPlan(hms(23, 35), 2));  // New seqno (2) resets for the next leg.
  f.run(5);
  CHECK(!f.purser.flightComplete());
  CHECK(!f.purser.packLocked());
  CHECK(f.purser.stageLabel() == "At the gate");
  f.doubleFlick();
  CHECK(f.purser.stageLabel() == "Boarding");
}

TEST_CASE("replay of recorded traces from the local test data") {
  namespace fs = std::filesystem;
  const fs::path runs = xn::testing::localDir("traces");
  std::error_code ec;
  if (runs.empty()) {
    MESSAGE("no local traces (XN_LOCAL_DATA): skipped");
    return;
  }
  int traces = 0;
  for (const auto& e : fs::recursive_directory_iterator(runs, ec)) {
    if (!e.is_regular_file() ||
        e.path().string().find(".xntrace.csv") == std::string::npos)
      continue;
    std::ifstream in(e.path(), std::ios::binary);
    std::stringstream ss;
    ss << in.rdbuf();
    const std::vector<TraceRow> rows = readTraceCompat(ss.str());
    if (rows.empty()) continue;
    ++traces;
    const replay::Result result =
        replay::replayTrace(rows, "replay of " + e.path().filename().string());
    xn::testing::checkGolden(result.story,
                             fs::path(XN_LOCAL_DATA_DIR) / "golden",
                             e.path().stem().stem().string());
    // Older traces reflect earlier trigger rules (e.g., AUTO door ending
    // boarding), so verify flight-sequence invariants rather than exact parity
    // with recorded calls.
    std::vector<std::string> replayed;
    for (const std::string& label : result.played)
      replayed.push_back(label.substr(0, label.find_first_of("#")));
    const std::string name = e.path().filename().string();
    int legs = 1, boardingComplete = 0, armDoors = 0;
    bool afterComplete = false;
    // A trace can start after boarding (the plugin was loaded late), so the
    // order of ArmDoors is checked only in a leg whose boarding was replayed:
    // every leg after a turnaround, and the first leg once boarding was seen.
    bool boardingSeen = false;
    for (const std::string& type : replayed) {
      if (type == "DeboardingComplete") {
        ++legs;
        afterComplete = false;
        boardingSeen = true;
      }
      if (type == "BoardingWelcome") boardingSeen = true;
      if (type == "BoardingComplete") {
        ++boardingComplete;
        afterComplete = true;
        boardingSeen = true;
      }
      if (type == "ArmDoors") {
        ++armDoors;
        const std::string msg = name + ": ArmDoors before BoardingComplete";
        if (boardingSeen) CHECK_MESSAGE(afterComplete, msg);
      }
      if (type == "BoardingWelcome") {
        const std::string msg =
            name + ": BoardingWelcome after BoardingComplete";
        CHECK_MESSAGE(!afterComplete, msg);
      }
    }
    const std::string once =
        name + ": BoardingComplete or ArmDoors more than once per leg";
    CHECK_MESSAGE(boardingComplete <= legs, once);
    CHECK_MESSAGE(armDoors <= legs, once);
    const std::string summary =
        name + ": recorded " + std::to_string(result.recorded.size()) +
        " announcement types, replayed " + std::to_string(replayed.size()) +
        " announcements";
    MESSAGE(summary);
    if (std::getenv("XN_REPLAY_TIMELINE")) {  // Optional diagnostic dump.
      std::string text = name + " replayed:\n";
      for (const std::string& line : result.summary) text += "  " + line + "\n";
      MESSAGE(text);
    }
  }
  const std::string done = std::to_string(traces) + " recorded traces replayed";
  MESSAGE(done);
}

TEST_CASE(
    "the Coming-up list is structured; timeline rows carry zulu and local time "
    "(Timeline tab, 0.3.0)") {
  Flight f;
  f.s.zuluSec = 13 * 3600 + 30 * 60;
  f.s.localTimeSec = 15 * 3600 + 30 * 60;
  f.run(5);
  f.run(20, [](TolissSim& x) { x.doorMax = 1, x.doorFwd = 1; });
  f.doubleFlick();
  REQUIRE(f.purser.stageLabel() == "Boarding");
  const auto items = f.purser.pending();
  const auto lines = f.purser.pendingLabels();
  REQUIRE(items.size() == lines.size());
  REQUIRE(!items.empty());
  // Invariant: timed items first (ascending inSec), then conditional items
  // (inSec < 0).
  bool seenCondition = false;
  double last = -1;
  for (const PendingItem& p : items) {
    if (p.inSec < 0) {
      seenCondition = true;
      CHECK(!p.condition.empty());
    } else {
      CHECK(!seenCondition);
      CHECK(p.inSec >= last);
      last = p.inSec;
    }
  }
  CHECK(seenCondition);
  REQUIRE(items.front().type);
  CHECK(*items.front().type == AnnType::BoardingWelcome);
  CHECK(annLabel(*items.front().type, items.front().context) ==
        "Boarding welcome");
  bool sooner = false;
  for (const PendingItem& p : items)
    sooner = sooner || (p.type == AnnType::BoardingComplete && p.inSec < 0);
  CHECK(sooner);

  REQUIRE(f.runUntil([&] { return !f.purser.timeline().empty(); }, 600));
  const TimelineRow& r = f.purser.timeline().back();
  CHECK(r.zuluSec > 13 * 3600 + 30 * 60);
  CHECK(r.zuluSec < 14 * 3600);
  CHECK(r.localSec >= 15 * 3600 + 30 * 60);  // Flight::run() advances zuluSec
                                             // but holds localTimeSec fixed.
  CHECK(r.localSec < 16 * 3600);
}

TEST_CASE("announcement labels and where they are heard (0.3.0)") {
  for (int k = 0; k < kAnnTypeCount; ++k) {
    const AnnType t = static_cast<AnnType>(k);
    const std::string label = annTypeLabel(t);
    CHECK(!label.empty());
    CHECK(label != "?");
    CHECK(label.find_first_of("ABCDEFGHIJKLMNOPQRSTUVWXYZ", 1) ==
          std::string::npos);  // Sentence case: no uppercase after index 0.
    CHECK(std::string(heardOn(t, defaultMode(t))).size() > 0);
  }
  CHECK(annLabel(AnnType::CrewTakeSeats, CallContext::Landing) ==
        "Crew take seats (landing)");
  CHECK(annFenixLabel(AnnType::CrewTakeSeats, CallContext::Landing) ==
        "CrewTakeSeats (landing)");
  CHECK(std::string(heardOn(AnnType::CabinSecured, Mode::Interphone)) ==
        "Interphone");
  CHECK(std::string(heardOn(AnnType::BoardingMusic, Mode::Manual)) == "Music");
  CHECK(std::string(heardOn(AnnType::SafetyBriefing, Mode::Prerecorded)) ==
        "Cabin PA");
}
