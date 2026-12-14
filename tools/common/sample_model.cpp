#include "sample_model.h"

#include <string>

namespace xn::sample {

namespace {

void addFiles(Pack& p, const std::vector<std::string>& names, int copies = 1) {
  for (int c = 0; c < copies; ++c)
    for (const std::string& f : names) {
      auto sf = parseSoundFileName(f);
      if (!sf) continue;
      sf->relPath = copies > 1 ? "sub" + std::to_string(c) + "/" + f : f;
      sf->path = p.root + "/" + sf->relPath;
      p.files.push_back(*sf);
    }
}

}  // namespace

PackLibrary bigLibrary() {
  const std::vector<std::string> names = {
      "BoardingWelcome[Refueling][Evening].ogg",
      "CrewSeatsLanding[1].ogg",
      "MyCustom~Duty free.ogg",
      "SafetyBriefing[A21N][WiFi].ogg",
      "BoardingStarted.ogg",
      "CallCabinSecureTakeoff.ogg",
      "AfterLanding[Morning].ogg",
      "DescentSeatbelts.ogg"};
  PackLibrary lib;
  for (int k = 0; k < 4; ++k) {
    Pack p;
    p.name = k == 0 ? "DLH" : "P" + std::to_string(k);
    p.root = "/packs/" + p.name;
    // 8 filenames per copy: 1,000 files in DLH, 56 in each of the others.
    addFiles(p, names, k == 0 ? 125 : 7);
    lib.packs.push_back(p);
  }
  return lib;
}

void fillBench(ui::UiModel& m) {
  m.active = true;
  m.aircraftGroup = "toliss";
  m.aircraftName = "ToLiss";
  m.stage = "Cruise";
  m.playing = "Cabin crew safety check";
  m.now.file = "DLH/SafetyBriefing[A21N][WiFi].ogg";
  m.now.pos = 62;
  m.now.dur = 288;
  m.flight.state = 1;
  m.flight.callsign = "DLH400";
  m.flight.origin = "EDDM";
  m.flight.destination = "EGLL";
  m.flight.routeFrac = 0.4f;
  for (int k = 0; k < 12; ++k)
    m.pending.push_back({"Descent", "DescentStarted", 600.0 + k, "", ""});
  for (int k = 0; k < 200; ++k)
    m.events.push_back(
        {13 * 3600.0 + k * 10, 15 * 3600.0 + k * 10, "Boarding welcome",
         "BoardingWelcome", k % 3 ? "played" : "no sound in pack",
         k % 3 ? "DLH/BoardingWelcome[Evening].ogg" : "pack DLH has no file",
         k % 3});
  for (int k = 0; k < 400; ++k) {
    LogLine l;
    l.time = "12:00:00";
    l.level = k % 7 ? LogLevel::Info : LogLevel::Warn;
    l.msg = k % 7 ? "purser: stage Cruise, next DescentStarted in 12:30 after "
                    "the seatbelt sign goes on"
                  : "no file for WifiAnnouncement in pack DLH";
    l.count = 1;
    m.log.push_back(l);
  }
  for (int k = 0; k < 30; ++k)
    m.liveInputs.push_back({"Input " + std::to_string(k), "value"});
}

PackLibrary pictureLibrary() {
  const std::vector<std::string> common = {
      "BoardingMusic.ogg",
      "BoardingWelcome[Morning].ogg",
      "BoardingWelcome[Afternoon].ogg",
      "BoardingWelcome[Evening].ogg",
      "BoardingComplete.ogg",
      "ArmDoors.ogg",
      "PreSafetyBriefing.ogg",
      "SafetyBriefing.ogg",
      "SafetyBriefing[Overwater].ogg",
      "CrewTakeSeats[Takeoff].ogg",
      "CabinSecured[Takeoff][Interphone].ogg",
      "AfterTakeoff.ogg",
      "CabinService[WiFi].ogg",
      "SeatbeltSignOn.ogg",
      "SeatbeltSignOff.ogg",
      "Turbulence.ogg",
      "DescentStarted.ogg",
      "CabinSecured[Landing][Interphone].ogg",
      "CrewTakeSeats[Landing].ogg",
      "AfterLanding.ogg",
      "DisarmDoors.ogg",
      "DeboardingStarted.ogg",
      "DeboardingComplete.ogg"};
  PackLibrary lib;
  for (const char* name : {"BAW", "DAL", "DLH", "EJU", "UAL"}) {
    Pack p;
    p.name = name;
    p.root = std::string("/AirlinePacks/") + name;
    addFiles(p, common);
    lib.packs.push_back(p);
  }
  return lib;
}

void fillBoarding737(ui::UiModel& m) {
  m.active = true;
  m.aircraftGroup = "zibo737";
  m.aircraftName = "LevelUp";
  m.aircraft = "LevelUp 737-900ER";
  m.livery = "Delta Air Lines (N806DN)";
  m.pack = "DAL";
  m.customTags = "WiFi";
  m.stage = "Boarding";
  m.boardingFrac = 0.46f;
  // -1: Airside Services controls completion rather than an Xnounce timer.
  m.boardingLeftSec = -1;
  m.boardingPax = 180;
  m.music = "DAL/BoardingMusic.ogg";
  m.flight.state = 1;
  m.flight.callsign = "DAL342";
  m.flight.airline = "Delta Air Lines";
  m.flight.origin = "KATL";
  m.flight.destination = "KMCO";
  m.flight.etd = "20:05Z";
  m.flight.routeFrac = 0.0f;
  m.flight.toGoNm = 351;
  m.crewActions = {
      {"Doors", true, true, "close at BoardingComplete"},
      {"Cabin lights", true, true, "white bright"},
  };
  m.pending = {
      {"Boarding welcome", "BoardingWelcome", 192, "", ""},
      {"Boarding complete", "BoardingComplete", -1,
       "when Airside Services has loaded the aircraft", ""},
      {"Arm doors", "ArmDoors", -1, "on beacon, pushback or engine start", ""},
  };
  m.events = {
      {19 * 3600.0 + 31 * 60, 15 * 3600.0 + 31 * 60, "Boarding welcome",
       "BoardingWelcome", "played", "DAL/BoardingWelcome[Afternoon].ogg", 0},
      {19 * 3600.0 + 26 * 60, 15 * 3600.0 + 26 * 60, "Boarding welcome",
       "BoardingWelcome", "played", "DAL/BoardingWelcome[Afternoon].ogg", 0},
  };
  m.liveInputs = {
      {"FMC phase", "PreFlight (0)"},
      {"Purser phase", "PreFlight"},
      {"Flight number", "DAL342"},
      {"On ground", "yes"},
      {"Beacon / seatbelts", "off / on"},
      {"Passenger doors", "most open 100%, L1 100%"},
      {"Passengers", "83"},
      {"AC power", "yes"},
      {"Airside Services", "boarding the passengers"},
  };
  for (const char* line :
       {"purser: boarding started (the aircraft's turnaround service): "
        "complete when the aircraft is loaded",
        "audio: music: DAL/BoardingMusic.ogg",
        "purser: BoardingWelcome playing: "
        "DAL/BoardingWelcome[Afternoon].ogg"}) {
    LogLine l;
    l.time = "19:26:04";
    l.level = LogLevel::Info;
    l.msg = line;
    l.count = 1;
    m.log.push_back(l);
  }
}

}  // namespace xn::sample
