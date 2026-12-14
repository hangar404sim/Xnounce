/// @file
/// Pilot-to-cabin signals: cabin call buttons, NO SMOKING flicks, and line-up,
/// top-of-descent, and seats-for-landing cues (docs/VP_SPEC.md § 4.2, § 4.3a;
/// D-21, D-23, D-24, D-25, D-35, D-37).
#include <algorithm>

#include "core/log.h"
#include "core/purser/purser.h"
#include "core/purser/purser_internal.h"

namespace xn {

using namespace purser_detail;

void Purser::signalLineup(const SimState& s, const Settings& set,
                          const std::string& why) {
  f_.lineup = true;
  std::string text = "line-up signal (" + why + ")";
  // Hurry an in-progress cabin check or flag it to run short once the briefing
  // ends (docs/VP_SPEC.md (D-23)).
  if (!f_.takeoffSecuredQueued) {
    f_.expediteTakeoffCheck = true;
    if (f_.takeoffCheckDone >= 0)
      f_.takeoffCheckDone =
          std::min<double>(f_.takeoffCheckDone, s.t + set.expediteSeconds);
    text += ": the cabin check is hurried";
  }
  note(s.t, text);
}

void Purser::signalSeatsLanding(const SimState& s, const Settings& set,
                                const std::string& why) {
  f_.seatsLanding = true;
  std::string text = "seats-for-landing signal (" + why + ")";
  if (!f_.landingSecuredQueued) {
    f_.expediteLandingCheck = true;
    if (f_.landingCheckDone >= 0)
      f_.landingCheckDone =
          std::min<double>(f_.landingCheckDone, s.t + set.expediteSeconds);
    text += ": the cabin check is hurried";
  }
  note(s.t, text);
}

void Purser::signalAfterTakeoff(const SimState& s, const std::string& why) {
  // Immediate "crew may leave their seats" cue (docs/VP_SPEC.md (D-25)).
  f_.climbEntered = true;
  f_.afterTakeoffDue = s.t;
  note(s.t, "crew may leave their seats (" + why + "): AfterTakeoff now");
}

void Purser::signalTopOfDescent(const SimState& s) {
  // Pilot top-of-descent cue: play DescentStarted immediately, enter descent
  // for landing checks, and drop any unplayed CabinService as on normal
  // descent entry (docs/VP_SPEC.md (D-37)).
  f_.descentEntered = true;
  f_.descentAt = s.t;
  f_.descentDue = s.t;
  for (auto it = queue_.begin(); it != queue_.end();) {
    if (it->type == AnnType::CabinService) {
      log(s.t, it->type, it->ctx, Outcome::Skipped, "top of descent signalled");
      f_.cabinServiceAt = -1;
      it = queue_.erase(it);
    } else {
      ++it;
    }
  }
  if (!f_.cabinService) {
    f_.cabinService = true;
    if (f_.cabinServiceDue >= 0)
      log(s.t, AnnType::CabinService, CallContext::Any, Outcome::Skipped,
          "top of descent signalled first");
  }
  note(s.t, "top of descent (" + terms().noSmokingSwitch +
                " flick in the cruise): DescentStarted now");
}

bool Purser::detectFlick(const SimState& s, const Settings& set) {
  if (s.noSmoking < 0) {
    f_.nsLast = -1;
    f_.nsOffAt = -1;
    return false;
  }
  bool flick = false;
  if (f_.nsLast == 1 && s.noSmoking == 0) {
    f_.nsOffAt = s.t;
  } else if (f_.nsLast == 0 && s.noSmoking == 1) {
    flick = f_.nsOffAt >= 0 && s.t - f_.nsOffAt <= set.nsFlickMaxS;
    f_.nsOffAt = -1;
  }
  f_.nsLast = s.noSmoking;
  return flick;
}

void Purser::onFlick(const SimState& s, const Settings& set) {
  // Stage-dependent NO SMOKING flick handling; numbered cases follow
  // docs/VP_SPEC.md § 4.3a.
  const char* sw = terms().noSmokingSwitch.c_str();
  const bool airborne = !s.onGround;
  if (f_.hotStart && f_.movedAt < 0 && s.onGround) {
    logInfo(
        "purser: %s flick: started with engines running; shut the engines "
        "down at the gate to board",
        sw);
    return;
  }
  // 1. At the gate before boarding: latch a double flick for
  // boardingTriggers() to validate (docs/VP_SPEC.md § 4.1a). While the
  // aircraft's turnaround service runs, it owns the switch
  // (docs/VP_SPEC.md § 4.1c).
  if (!f_.takeoff && !f_.boarding && !f_.boardingComplete && !f_.armDoors) {
    if (s.svc.running) {
      logInfo(
          "purser: %s flick: the aircraft's turnaround service leads the "
          "boarding",
          sw);
      return;
    }
    if (f_.lastFlickAt >= 0 && s.t - f_.lastFlickAt <= set.nsDoubleFlickS) {
      f_.lastFlickAt = -1;
      doubleFlick_ = true;
    } else {
      f_.lastFlickAt = s.t;
      logInfo(
          "purser: %s flick: flick it again within %.0f s to start boarding",
          sw, static_cast<double>(set.nsDoubleFlickS));
    }
    return;
  }
  if (!f_.takeoff && f_.boarding && !f_.boardingComplete) {
    logInfo("purser: %s flick during boarding: nothing to signal", sw);
    return;
  }
  // 2 & 3. After ArmDoors on the ground: expedite the takeoff cabin check;
  // once taxied, treat as the line-up signal (docs/VP_SPEC.md (D-23)).
  if (!f_.takeoff && f_.armDoors && !f_.takeoffCallsQueued) {
    if (f_.taxied) {
      if (!f_.lineup)
        signalLineup(s, set, std::string(sw) + " flick while taxiing");
      else
        logInfo("purser: %s flick: the line-up signal was already given", sw);
      return;
    }
    if (f_.takeoffSecuredQueued) {
      logInfo(
          "purser: %s flick: the cabin is secured; a flick once taxiing is "
          "the line-up signal",
          sw);
    } else if (f_.takeoffCheckDone >= 0) {
      f_.takeoffCheckDone =
          std::min<double>(f_.takeoffCheckDone, s.t + set.expediteSeconds);
      note(s.t, std::string(sw) +
                    " flick: the cabin check before takeoff "
                    "is hurried");
    } else {
      f_.expediteTakeoffCheck = true;
      note(s.t, std::string(sw) +
                    " flick: the cabin check after the safety "
                    "briefing will be quick");
    }
    return;
  }
  if (f_.flown && airborne) {
    // 4. Climb before AfterTakeoff: crew may leave seats
    // (docs/VP_SPEC.md (D-25)).
    if (!f_.afterTakeoff && !f_.descentEntered) {
      signalAfterTakeoff(s, std::string(sw) + " flick");
      return;
    }
    // 5. Cruise: top-of-descent signal (docs/VP_SPEC.md (D-37)).
    if (!f_.descentEntered) {
      if (phase_ == Phase::Cruise) {
        signalTopOfDescent(s);
      } else {
        logInfo(
            "purser: %s flick in the climb after AfterTakeoff: nothing to "
            "signal (in the cruise it is the top of descent)",
            sw);
      }
      return;
    }
    // 6. Descent: seats for landing (docs/VP_SPEC.md (D-24)).
    if (!f_.seatsLanding && !f_.landingCallsQueued) {
      signalSeatsLanding(s, set, std::string(sw) + " flick");
      return;
    }
  }
  logInfo("purser: %s flick: nothing to signal now", sw);
}

void Purser::callTurbulence(const SimState& s, const Settings& set) {
  // On-request Turbulence call with SeatbeltSignOn fallback
  // (docs/VP_SPEC.md § 4.3a, D-35).
  const double since = s.t - turbulenceAt_;
  if (since < set.turbulenceCooldownS) {
    logInfo(
        "purser: cabin call: Turbulence was called %s ago; the next one may "
        "come in %s",
        mmss(since).c_str(), mmss(set.turbulenceCooldownS - since).c_str());
    return;
  }
  turbulenceAt_ = s.t;
  if (out_.peek(AnnType::Turbulence, CallContext::Any)) {
    note(s.t, "cabin call in the climb or cruise: Turbulence");
    enqueue(AnnType::Turbulence, CallContext::Any, ExpireOnGround);
  } else {
    note(s.t,
         "cabin call in the climb or cruise: Turbulence (no file in the pack: "
         "SeatbeltSignOn instead)");
    enqueue(AnnType::SeatbeltSignOn, CallContext::Any, ExpireOnGround);
  }
}

void Purser::onCabinCall(const SimState& s, const Settings& set) {
  // Stage-dependent cabin call handling; a call never starts boarding
  // (docs/VP_SPEC.md § 4.3a).
  callTimes_.push_back(s.t);
  while (!callTimes_.empty() && s.t - callTimes_.front() > kTripleCallS)
    callTimes_.pop_front();
  const bool triple = callTimes_.size() >= 3;
  if (f_.hotStart && f_.movedAt < 0 && s.onGround) {
    logInfo(
        "purser: cabin call: started with engines running; shut the engines "
        "down at the gate to board");
    return;
  }
  if (!f_.takeoff && f_.boarding && !f_.boardingComplete) {
    // Three calls within kTripleCallS, or one while waiting, close doors now
    // (docs/VP_SPEC.md (D-21)).
    if (triple) {
      callTimes_.clear();
      f_.forceWhy = "three cabin calls";
      return;
    }
    if (f_.waiting) {
      f_.forceWhy = "cabin call while everyone is aboard";
      return;
    }
    if (f_.boardingFollowed) {
      logInfo(
          "purser: cabin call: the aircraft's turnaround service boards the "
          "passengers; three calls within 5 s complete boarding");
      return;
    }
    const double left = f_.loadedAt - s.t;
    if (left <= 1) {
      logInfo("purser: cabin call: the aircraft is loaded anyway");
      return;
    }
    f_.loadedAt = s.t + left / 2;
    f_.closeAt = closeTime(set);
    std::string text = "cabin call: loaded in " + mmss(left / 2);
    if (f_.closeAt > f_.loadedAt + 1)
      text += ", doors close in " + mmss(f_.closeAt - s.t);
    note(s.t, text);
    return;
  }
  if (!f_.takeoff && !f_.boarding && !f_.boardingComplete && !f_.armDoors &&
      s.onGround) {
    logInfo(
        "purser: cabin call: a cabin call doesn't start boarding; load the "
        "aircraft on %s or flick %s twice",
        terms().payloadPlace.c_str(), terms().noSmokingSwitch.c_str());
    return;
  }
  if (f_.flown && !s.onGround && !f_.descentEntered) {
    callTurbulence(s, set);
    return;
  }
  if (f_.flown && !s.onGround && f_.descentEntered &&
      !f_.landingSecuredQueued) {
    if (f_.landingCheckDone >= 0) {
      f_.landingCheckDone =
          std::min<double>(f_.landingCheckDone, s.t + set.expediteSeconds);
      note(s.t, "cabin call: the cabin check before landing is hurried");
    } else {
      f_.expediteLandingCheck = true;
      note(s.t, "cabin call: the cabin check before landing will be quick");
    }
    return;
  }
  logInfo("purser: cabin call: nothing to do now");
}

}  // namespace xn
