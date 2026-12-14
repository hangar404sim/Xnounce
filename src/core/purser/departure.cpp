/// @file
/// Gate-to-takeoff sequence: boarding (`boarding.cpp`), ArmDoors, safety
/// briefing, takeoff cabin check, and line-up calls (docs/VP_SPEC.md § 4.1;
/// D-6, D-22, D-23).
#include <algorithm>

#include "core/log.h"
#include "core/purser/purser.h"
#include "core/purser/purser_internal.h"

namespace xn {

using namespace purser_detail;

void Purser::departure(const SimState& s, const Settings& set) {
  if (f_.takeoff) return;
  // Detect takeoff thrust from the earliest reliable aircraft or groundspeed
  // cue (docs/VP_SPEC.md § 4.1).
  std::string why;
  if (s.onGround) {
    const bool rolling = s.gsKt > 5;
    if (s.fmsPhase && *s.fmsPhase == Phase::Takeoff && rolling)
      why = terms().fms + " takeoff phase";
    else if (s.cues.leversAtTakeoff == 1 && rolling && s.enginesRunning > 0)
      why = terms().leversAtTakeoff;
    else if (s.cues.takeoffPower == 1)
      why = terms().takeoffPowerCue;
    else if (s.enginesRunning > 0 && s.gsKt > 40)
      why = "engines running above 40 kt";
  } else if (f_.flown) {
    why = "airborne";
  }
  if (!why.empty()) {
    f_.takeoff = true;
    boardingNote_.clear();
    note(s.t, "takeoff thrust (" + why + ")");
    // Sterile cabin at takeoff: abort any ringing call or active playback
    // (docs/VP_SPEC.md (D-6)).
    if (current_) {
      if (call_.active && !call_.talking) {
        finishCurrent(Outcome::Expired, "takeoff");
      } else {
        out_.stop();
        finishCurrent(Outcome::Stopped, "takeoff thrust");
      }
    }
    dropWhere(ExpireAtTakeoff, Outcome::Expired);
    // Log missed CrewTakeSeats explicitly since it is only queued on a line-up
    // signal (docs/VP_SPEC.md (D-23)).
    if (f_.takeoffSecuredQueued && !f_.takeoffCallsQueued)
      log(s.t, AnnType::CrewTakeSeats, CallContext::Takeoff, Outcome::Expired,
          "no line-up signal before takeoff thrust");
    f_.boardingComplete = f_.armDoors = true;
    return;
  }

  const bool atGate = s.onGround && s.enginesRunning == 0 && s.gsKt < 1;
  // Recover from a hot start once parked at the gate with engines shut down
  // (docs/VP_SPEC.md § 4.4).
  if (f_.hotStart && !f_.flown && atGate && (s.parkBrake || s.chocks)) {
    freshFlight(s);
    note(s.t, "engines shut down at the gate: boarding can start");
    return;
  }

  if (!f_.boarding && !f_.boardingComplete && !f_.armDoors)
    boardingTriggers(s, set, atGate);
  if (f_.boarding && !f_.boardingComplete) boardingProgress(s, set);

  // Once triggered, ArmDoors waits up to armDoorsWait for open doors to close
  // unless the aircraft starts moving (docs/VP_SPEC.md § 4.1).
  if (!f_.armDoors) {
    const bool slidesRising = s.slidesKnown && s.slidesArmed && !f_.slidesWere;
    if (s.beacon || s.gsKt > 1 || s.enginesRunning > 0 || slidesRising) {
      if (!f_.boarding) f_.boardingComplete = true;
      if (f_.armWaitSince < 0) f_.armWaitSince = s.t;
      if (s.doorMax < 0.05f || s.t - f_.armWaitSince >= set.armDoorsWait ||
          s.gsKt > 1) {
        f_.armDoors = true;
        enqueue(AnnType::ArmDoors, CallContext::Any, ExpireAtTakeoff);
      }
    }
  }

  // First ground movement after boarding anchors the safety briefing timer
  // (docs/VP_SPEC.md (D-22)).
  if (f_.boardingComplete && f_.movedAt < 0 && s.onGround && s.gsKt > 1) {
    f_.movedAt = s.t;
    f_.safetyAfterMove =
        randIn(set.preSafetyAfterMoveMin, set.preSafetyAfterMoveMax);
    logInfo(
        "purser: the aircraft is moving: the safety briefing follows in about "
        "%.0f s",
        f_.safetyAfterMove);
  }
  if (f_.armDoors && !f_.taxied && s.onGround && s.enginesRunning > 0 &&
      s.gsKt > kTaxiKt) {
    f_.taxied = true;
    logInfo("purser: taxiing (a NO SMOKING flick is now the line-up signal)");
  }

  if (f_.armDoorsFinished && !f_.safetyQueued && f_.movedAt >= 0 &&
      s.t >= safetyDue()) {
    f_.safetyQueued = true;
    enqueue(AnnType::PreSafetyBriefing, CallContext::Any, ExpireAtTakeoff);
    enqueue(AnnType::SafetyBriefing, CallContext::Any, ExpireAtTakeoff);
  }

  // Level-triggered line-up signals; the third signal (NO SMOKING flick once
  // taxied) is edge-triggered in onFlick() (docs/VP_SPEC.md (D-23)).
  if (f_.armDoors && !f_.lineup && !f_.takeoffCallsQueued && s.onGround) {
    if (s.landingLights)
      signalLineup(s, set, "landing lights ON");
    else if (s.strobeOn == 1)
      signalLineup(s, set, "strobe ON");
  }

  if (f_.safetyFinished && f_.takeoffCheckDone < 0) {
    const double d = checkDuration(s.pax, set);
    f_.takeoffCheckDone = s.t + (f_.expediteTakeoffCheck
                                     ? std::min<double>(d, set.expediteSeconds)
                                     : d);
  }
  if (f_.takeoffCheckDone >= 0 && !f_.takeoffSecuredQueued &&
      s.t >= f_.takeoffCheckDone) {
    f_.takeoffSecuredQueued = true;
    enqueue(AnnType::CabinSecured, CallContext::Takeoff, ExpireAtTakeoff);
  }
  if (f_.takeoffSecuredQueued && f_.lineup && !f_.takeoffCallsQueued) {
    f_.takeoffCallsQueued = true;
    enqueue(AnnType::CrewTakeSeats, CallContext::Takeoff, ExpireAtTakeoff);
    if (dark(s, set))
      enqueue(AnnType::CabinDim, CallContext::Takeoff, ExpireAtTakeoff);
  }
}

}  // namespace xn
