/// @file
/// Boarding lifecycle: start triggers, loading estimate, ETD doors-close time,
/// waiting stage, and departure delay (docs/VP_SPEC.md § 4.1a-c; D-1, D-18,
/// D-19, D-29, D-34, D-35).
#include <algorithm>
#include <cmath>
#include <cstdio>

#include "core/log.h"
#include "core/purser/purser.h"
#include "core/purser/purser_internal.h"

namespace xn {

using namespace purser_detail;

LoadingEstimate estimateLoading(int pax, double typeFactor, double jitter,
                                double fuelToLoadKg, double cargoKg,
                                const Settings& set) {
  // Longest of passenger, refuel, and cargo times, floored at boardingMinS
  // (docs/VP_SPEC.md § 4.1b).
  LoadingEstimate e;
  e.pax = (set.boardingBaseS + set.boardingPerPaxS * std::max(0, pax)) *
          typeFactor * jitter;
  e.refuel = std::max(0.0, fuelToLoadKg) / std::max(0.1f, set.refuelTruckKgs);
  e.cargo = std::max(0.0, cargoKg) / std::max(0.1f, set.cargoRateKgs);
  const double minLen = std::max(30.0f, set.boardingMinS);
  e.total = std::max({minLen, e.pax, e.refuel, e.cargo});
  return e;
}

double Purser::fuelToLoad(const SimState& s) const {
  if (!plan_.valid || plan_.rampFuelKg <= 0) return 0;
  return std::max(0.0, plan_.rampFuelKg - static_cast<double>(s.fuelKg));
}

double Purser::cargoToLoad(const SimState& s) const {
  if (s.cargoKg >= 0) return s.cargoKg;
  return plan_.valid && plan_.freightKg > 0 ? plan_.freightKg : 0.0;
}

double Purser::etdOnClock(const SimState& s, const Settings& set) {
  // Only use the plan's ETD when X-Plane's clock is within maxWaitMin of it;
  // otherwise assume the simulator clock is not set to the flight's time
  // (docs/VP_SPEC.md § 4.1a).
  if (!plan_.valid || s.zuluSec < 0) {
    if (f_.clockMismatch) {
      f_.clockMismatch = false;
      boardingNote_.clear();
    }
    return -1;
  }
  const double until = secondsUntil(plan_.etdSec, s.zuluSec);
  const bool off = std::fabs(until) > set.maxWaitMin * 60.0;
  if (off != f_.clockMismatch) {
    f_.clockMismatch = off;
    if (off) {
      boardingNote_ = "The SimBrief ETD " + zuluLabel(plan_.etdSec) + " is " +
                      hmm(std::fabs(until)) + (until > 0 ? " away" : " ago") +
                      ": is the X-Plane clock set to the flight's time? The "
                      "doors close when the aircraft is loaded.";
      note(s.t, boardingNote_);
    } else {
      boardingNote_.clear();
    }
  }
  return off ? -1 : s.t + until;
}

double Purser::closeTime(const Settings& set) const {
  if (f_.loadedAt >= kNever) return kNever;
  return f_.etdAt >= 0 ? std::max(f_.loadedAt, f_.etdAt - set.endBeforeEtdS)
                       : f_.loadedAt;
}

void Purser::boardingTriggers(const SimState& s, const Settings& set,
                              bool atGate) {
  // While the aircraft's turnaround service runs, it owns boarding triggers;
  // payload changes and NO SMOKING flicks are ignored (docs/VP_SPEC.md § 4.1c).
  if (s.svc.running) {
    if (s.svc.boardingStarted || s.svc.boardingComplete)
      startFollowedBoarding(s, set);
    return;
  }
  if (!atGate) return;
  if (payloadChanged_) {
    startBoarding(s, set, "payload change on " + terms().payloadPlace);
  } else if (doubleFlick_) {
    if (s.acPower)
      startBoarding(s, set, terms().noSmokingSwitch + " flicked twice");
    else
      logInfo("purser: %s flicked twice ignored: no AC power in the cabin",
              terms().noSmokingSwitch.c_str());
  }
}

void Purser::startBoarding(const SimState& s, const Settings& set,
                           const std::string& why) {
  f_.boarding = true;
  f_.trigger = why;
  f_.preMusic = false;
  f_.nextWelcome = s.t + randIn(20, 45);
  const int pax = s.pax > 0 ? s.pax : std::max(0, plan_.pax);
  const double jitter = randIn(1.0 - kBoardingJitter, 1.0 + kBoardingJitter);
  f_.est = estimateLoading(pax, type_.typeFactor, jitter, fuelToLoad(s),
                           cargoToLoad(s), set);
  f_.boardingStartAt = s.t;
  f_.boardingPlanSeqno = plan_.valid ? plan_.seqno : -1;
  f_.loadedAt = s.t + f_.est.total;
  f_.etdAt = etdOnClock(s, set);
  f_.closeAt = closeTime(set);
  std::string text =
      "boarding started (" + why + "), loaded in " + mmss(f_.loadedAt - s.t);
  if (f_.est.refuel > f_.est.pax || f_.est.cargo > f_.est.pax)
    text += f_.est.refuel >= f_.est.cargo ? " (refuelling)" : " (cargo)";
  if (f_.closeAt > f_.loadedAt)
    text += ", doors close in " + mmss(f_.closeAt - s.t);
  else if (f_.etdAt >= 0 && f_.closeAt > f_.etdAt - set.endBeforeEtdS + 30)
    text +=
        ", delayed " +
        std::to_string(static_cast<int>(std::lround(boardingDelay() / 60))) +
        " min";
  note(s.t, text);
}

void Purser::startFollowedBoarding(const SimState& s, const Settings& set) {
  f_.boarding = true;
  f_.boardingFollowed = true;
  f_.trigger = "the aircraft's turnaround service";
  f_.preMusic = false;
  f_.nextWelcome = s.t + randIn(20, 45);
  f_.boardingStartAt = s.t;
  f_.boardingPlanSeqno = plan_.valid ? plan_.seqno : -1;
  // Compute the loading estimate anyway as a fallback if the turnaround
  // service stops mid-boarding.
  const int pax = s.pax > 0 ? s.pax : std::max(0, plan_.pax);
  const double jitter = randIn(1.0 - kBoardingJitter, 1.0 + kBoardingJitter);
  f_.est = estimateLoading(pax, type_.typeFactor, jitter, fuelToLoad(s),
                           cargoToLoad(s), set);
  f_.loadedAt = f_.closeAt = kNever;
  f_.etdAt = etdOnClock(s, set);
  note(s.t,
       "boarding started (the aircraft's turnaround service): complete when "
       "the aircraft is loaded");
}

void Purser::watchClock(const SimState& s, const Settings& set) {
  // Re-evaluate ETD-based doors-close timing if X-Plane's Zulu clock jumps
  // during boarding (docs/VP_SPEC.md § 4.1a).
  if (s.zuluSec < 0) {
    lastZulu_ = lastZuluT_ = -1;
    return;
  }
  if (lastZulu_ >= 0 && lastZuluT_ >= 0) {
    const double expected = lastZulu_ + (s.t - lastZuluT_);
    const double jump = std::fabs(secondsUntil(s.zuluSec, expected));
    if (jump > kClockJumpS && f_.boarding && !f_.boardingComplete) {
      f_.etdAt = etdOnClock(s, set);
      if (!f_.boardingFollowed) f_.closeAt = closeTime(set);
      note(s.t, "the X-Plane clock jumped by " + mmss(jump) +
                    ": the doors-close time is evaluated again");
    }
  }
  lastZulu_ = s.zuluSec;
  lastZuluT_ = s.t;
}

void Purser::boardingProgress(const SimState& s, const Settings& set) {
  // If the aircraft's turnaround service starts after boarding was already
  // triggered manually, hand control to it so the loading estimate cannot
  // close doors early while the service is still preparing
  // (docs/VP_SPEC.md § 4.1c, D-29).
  if (!f_.boardingFollowed && s.svc.running) {
    f_.boardingFollowed = true;
    f_.loadedAt = f_.closeAt = kNever;
    f_.waiting = false;
    note(s.t,
         "the aircraft's turnaround service runs: boarding follows it, "
         "complete when the aircraft is loaded");
  }
  // If the turnaround service aborts mid-boarding, fall back to the loading
  // estimate timed from boarding start.
  if (f_.boardingFollowed && !s.svc.running) {
    f_.boardingFollowed = false;
    f_.loadedAt = f_.boardingStartAt + f_.est.total;
    f_.closeAt = closeTime(set);
    note(s.t, "the aircraft's turnaround service stopped: the doors close in " +
                  mmss(f_.closeAt - s.t));
  }
  // A new OFP mid-boarding extends loading for any extra refuelling and
  // re-evaluates ETD, leaving at least kRetimeMinS before doors close
  // (docs/VP_SPEC.md § 4.1b).
  if (!f_.boardingFollowed && plan_.valid &&
      plan_.seqno != f_.boardingPlanSeqno) {
    f_.boardingPlanSeqno = plan_.seqno;
    const double elapsed = s.t - f_.boardingStartAt;
    const LoadingEstimate e =
        estimateLoading(0, 0, 1, fuelToLoad(s), cargoToLoad(s), set);
    f_.est.refuel = elapsed + e.refuel;
    f_.est.total = std::max({f_.est.total, f_.est.refuel});
    f_.loadedAt = std::max(f_.loadedAt, s.t + e.refuel);
    f_.etdAt = etdOnClock(s, set);
    f_.closeAt = std::max(s.t + kRetimeMinS, closeTime(set));
    note(s.t, "new SimBrief plan during boarding: the doors close in " +
                  mmss(f_.closeAt - s.t));
  }
  // Loading finished before the doors-close time: hold in Waiting with music
  // continuing and welcome calls stopped (docs/VP_SPEC.md § 4.1b).
  if (!f_.boardingFollowed && !f_.waiting && s.t >= f_.loadedAt &&
      s.t < f_.closeAt) {
    f_.waiting = true;
    queue_.erase(std::remove_if(queue_.begin(), queue_.end(),
                                [](const Item& i) {
                                  return i.type == AnnType::BoardingWelcome;
                                }),
                 queue_.end());
    note(s.t,
         "everyone is aboard: the doors close in " + mmss(f_.closeAt - s.t) +
             (zulu_ >= 0
                  ? " (" + zuluLabel(std::round(zulu_ + (f_.closeAt - s.t))) +
                        ")"
                  : std::string()));
  }
  if (!f_.waiting && s.t >= f_.nextWelcome) {
    const bool already =
        std::any_of(
            queue_.begin(), queue_.end(),
            [](const Item& i) { return i.type == AnnType::BoardingWelcome; }) ||
        (current_ && current_->type == AnnType::BoardingWelcome);
    if (!already)
      enqueue(AnnType::BoardingWelcome, CallContext::Any, ExpireAtTakeoff);
    f_.nextWelcome = s.t + randIn(set.welcomeMin, set.welcomeMax);
  }
  // Fire DepartureDelayed at most once when boarding runs past ETD + delay
  // threshold (docs/VP_SPEC.md (D-35)).
  if (!f_.waiting && !f_.delayCalled && f_.etdAt >= 0 &&
      s.t >= f_.etdAt + set.delayCallAfterS) {
    f_.delayCalled = true;
    if (out_.peek(AnnType::DepartureDelayed, CallContext::Any))
      enqueue(AnnType::DepartureDelayed, CallContext::Any, ExpireAtTakeoff);
    else
      note(s.t, "boarding is still running " + mmss(s.t - f_.etdAt) +
                    " after the ETD: the pack has no DepartureDelayed");
  }
  // Door close events intentionally never complete boarding because some
  // aircraft (e.g. ToLiss AUTO doors) close doors on an independent timer
  // (docs/VP_SPEC.md (D-1)).
  std::string why;
  if (!f_.forceWhy.empty())
    why = f_.forceWhy;
  else if (f_.boardingFollowed && s.svc.boardingComplete)
    why = "the aircraft is loaded";
  else if (!f_.boardingFollowed && s.t >= f_.closeAt)
    why = f_.waiting ? "the doors-close time" : "everyone is aboard";
  else if (s.beacon)
    why = "beacon on";
  else if (s.gsKt > 1)
    why = "pushback";
  else if (s.enginesRunning > 0)
    why = "engine running";
  else if (s.slidesKnown && s.slidesArmed && !f_.slidesWere)
    why = "slides armed";
  if (why.empty()) return;
  note(s.t, "boarding complete (" + why + ")");
  if (!f_.clockMismatch) boardingNote_.clear();
  f_.boardingComplete = true;
  f_.waiting = false;
  f_.forceWhy.clear();
  queue_.erase(std::remove_if(queue_.begin(), queue_.end(),
                              [](const Item& i) {
                                return i.type == AnnType::BoardingWelcome;
                              }),
               queue_.end());
  enqueue(AnnType::BoardingComplete, CallContext::Any, ExpireAtTakeoff);
}

BoardingStage Purser::boardingStage() const {
  if (f_.boardingComplete) return BoardingStage::Complete;
  if (!f_.boarding) return BoardingStage::Idle;
  return f_.waiting ? BoardingStage::Waiting : BoardingStage::Loading;
}

double Purser::boardingDelay() const {
  if (!f_.boarding || f_.boardingComplete || f_.boardingFollowed ||
      f_.etdAt < 0 || f_.loadedAt >= kNever)
    return 0;
  return std::max(0.0, f_.loadedAt - (f_.etdAt - endBeforeEtd_));
}

double Purser::startBySec(const Settings& set) const {
  // Deterministic start-by deadline (jitter = 1.0) for the pre-boarding Status
  // hint (docs/VP_SPEC.md § 4.1a).
  if (f_.boarding || f_.boardingComplete || f_.armDoors || f_.takeoff ||
      !plan_.valid || zulu_ < 0 || f_.clockMismatch)
    return -1;
  if (std::fabs(secondsUntil(plan_.etdSec, zulu_)) > set.maxWaitMin * 60.0)
    return -1;
  const int pax = lastPax_ > 0 ? lastPax_ : std::max(0, plan_.pax);
  const double fuel =
      plan_.rampFuelKg > 0 ? std::max(0.0, plan_.rampFuelKg - lastFuelKg_) : 0;
  const double cargo = lastCargoKg_ >= 0
                           ? lastCargoKg_
                           : (plan_.freightKg > 0 ? plan_.freightKg : 0.0);
  const LoadingEstimate e =
      estimateLoading(pax, type_.typeFactor, 1.0, fuel, cargo, set);
  return secondOfDay(plan_.etdSec - set.endBeforeEtdS -
                     set.boardingPrepS * type_.typeFactor - e.total);
}

}  // namespace xn
