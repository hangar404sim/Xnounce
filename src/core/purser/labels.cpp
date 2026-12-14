/// @file
/// What the purser tells the window: the stage and the "coming up" list.
#include <algorithm>
#include <cmath>

#include "core/log.h"
#include "core/purser/purser.h"
#include "core/purser/purser_internal.h"

namespace xn {

using namespace purser_detail;

std::string Purser::stageLabel() const {
  if (f_.decompression && f_.touchdownAt < 0) return "Decompression";
  if (f_.flightComplete) return "Flight complete";
  if (f_.deboarding)
    return f_.deboardComplete ? "Deboarding complete" : "Deboarding";
  if (f_.disarm) return "At the stand";
  if (f_.touchdownAt >= 0) return "Landed, taxiing in";
  if (f_.flown || f_.takeoff) {
    switch (phase_) {
      case Phase::Takeoff:
        return "Takeoff";
      case Phase::Climb:
        return "Climb";
      case Phase::Cruise:
        return "Cruise";
      case Phase::Descent:
        return "Descent";
      case Phase::Approach:
        return f_.landingCallsQueued     ? "Approach, crew seated"
               : f_.landingSecuredQueued ? "Approach, cabin secured"
                                         : "Approach";
      case Phase::GA:
        return "Go-around";
      default:
        return "Airborne";
    }
  }
  if (f_.takeoffCallsQueued) return "Crew seated for takeoff";
  if (f_.takeoffSecuredQueued) return "Cabin secured, waiting for line-up";
  if (f_.safetyFinished) return "Cabin check before takeoff";
  if (f_.safetyQueued) return "Safety briefing";
  if (f_.armDoors) return "Doors armed";
  if (f_.boardingComplete) return "Boarding complete";
  if (f_.boarding) {
    if (f_.waiting)
      return zulu_ >= 0
                 ? "Everyone aboard, doors close " +
                       zuluLabel(std::round(zulu_ + (f_.closeAt - now_)))
                 : "Everyone aboard, doors close in " + mmss(f_.closeAt - now_);
    const double late = boardingDelay();
    if (late >= 60)
      return "Boarding, delayed " +
             std::to_string(static_cast<int>(std::lround(late / 60))) + " min";
    return "Boarding";
  }
  return "At the gate";
}

std::vector<PendingItem> Purser::pending() const {
  std::vector<std::pair<double, PendingItem>> v;
  const double t = now_;
  auto timed = [&](double at, PendingItem it) {
    it.inSec = std::max(0.0, at - t);
    v.emplace_back(at, std::move(it));
  };
  // Sort keys t + 1e6 (active stage conditions) and t + 2e6 (idle milestones)
  // order condition-gated entries after timed ones.
  auto waits = [&](double rank, PendingItem it) {
    it.inSec = -1;
    v.emplace_back(t + rank, std::move(it));
  };
  auto ann = [](AnnType a, CallContext c = CallContext::Any,
                std::string note = {}, std::string cond = {}) {
    PendingItem it;
    it.type = a;
    it.context = c;
    it.note = std::move(note);
    it.condition = std::move(cond);
    return it;
  };
  auto milestone = [](std::string what, std::string cond = {}) {
    PendingItem it;
    it.what = std::move(what);
    it.condition = std::move(cond);
    return it;
  };
  for (const Item& i : queue_)
    timed(std::max(i.notBefore, t), ann(i.type, i.ctx));
  if (f_.boarding && !f_.boardingComplete) {
    if (!f_.waiting) timed(f_.nextWelcome, ann(AnnType::BoardingWelcome));
    if (f_.boardingFollowed) {
      waits(1e6, ann(AnnType::BoardingComplete, CallContext::Any, {},
                     "when the aircraft's turnaround service has loaded the "
                     "aircraft"));
    } else {
      // Omit "Everyone aboard" when loading finishes at or after doors-close
      // time (docs/VP_SPEC.md § 4.1b).
      if (!f_.waiting && f_.loadedAt + 1 < f_.closeAt)
        timed(f_.loadedAt, milestone("Everyone aboard"));
      timed(f_.closeAt,
            ann(AnnType::BoardingComplete, CallContext::Any, "doors close"));
      // Predict DepartureDelayed only when the active pack provides it
      // (docs/VP_SPEC.md (D-35)).
      if (!f_.delayCalled && f_.etdAt >= 0 &&
          f_.closeAt > f_.etdAt + delayCallAfter_ &&
          out_.peek(AnnType::DepartureDelayed, CallContext::Any))
        timed(f_.etdAt + delayCallAfter_, ann(AnnType::DepartureDelayed));
      waits(1e6, ann(AnnType::BoardingComplete, CallContext::Any, {},
                     f_.waiting ? "sooner on a cabin call, beacon, pushback or "
                                  "engine start"
                                : "sooner on beacon, pushback, engine start or "
                                  "three cabin calls; a cabin call halves the "
                                  "loading"));
    }
  }
  if (!f_.armDoors && f_.boardingComplete)
    waits(1e6, ann(AnnType::ArmDoors, CallContext::Any, {},
                   "on beacon, pushback or engine start"));
  if (f_.hotStart)
    waits(2e6,
          milestone("Boarding", "after the engines are shut down at the gate"));
  if (f_.flightComplete)
    waits(2e6, milestone("Next flight",
                         "with a new SimBrief OFP from this airport (or switch "
                         "on Settings > Announcements > Turnaround)"));
  if (!f_.boarding && !f_.boardingComplete && !f_.armDoors && !f_.takeoff &&
      svc_.running) {
    waits(2e6, milestone("Boarding", svc_.stage.empty()
                                         ? "when the aircraft's turnaround "
                                           "service boards the passengers"
                                         : svc_.stage));
  } else if (!f_.boarding && !f_.boardingComplete && !f_.armDoors &&
             !f_.takeoff && !f_.hotStart && !f_.flightComplete) {
    const std::string how = "starts on a payload change on " +
                            terms().payloadPlace + ", or " +
                            terms().noSmokingSwitch + " flicked twice";
    waits(2e6,
          milestone(startBy_ >= 0 ? "Start boarding by " + zuluLabel(startBy_)
                                  : std::string("Boarding"),
                    how));
  }
  if (f_.armDoorsFinished && !f_.safetyQueued && !f_.takeoff) {
    if (f_.movedAt >= 0)
      timed(safetyDue(), ann(AnnType::PreSafetyBriefing));
    else
      waits(1e6, ann(AnnType::PreSafetyBriefing, CallContext::Any, {},
                     "when the aircraft moves (pushback or taxi)"));
  }
  if (f_.takeoffCheckDone >= 0 && !f_.takeoffSecuredQueued)
    timed(f_.takeoffCheckDone, ann(AnnType::CabinSecured, CallContext::Takeoff,
                                   "when the cabin check ends"));
  if (f_.takeoffSecuredQueued && !f_.takeoffCallsQueued && !f_.takeoff)
    waits(1e6, ann(AnnType::CrewTakeSeats, CallContext::Takeoff, {},
                   f_.lineup
                       ? "after the line-up signal"
                       : "on line-up: landing lights ON, strobe ON, or "
                         "a " +
                             terms().noSmokingSwitch + " flick while taxiing"));
  if (f_.afterTakeoffDue >= 0 && !f_.afterTakeoff)
    timed(f_.afterTakeoffDue, ann(AnnType::AfterTakeoff));
  if (f_.cabinServiceDue >= 0 && !f_.cabinService)
    timed(f_.cabinServiceDue, ann(AnnType::CabinService));
  if (f_.descentDue >= 0 && !f_.descentStarted)
    timed(f_.descentDue, ann(AnnType::DescentStarted));
  if (f_.landingCheckDone >= 0 && !f_.landingSecuredQueued)
    timed(f_.landingCheckDone, ann(AnnType::CabinSecured, CallContext::Landing,
                                   "when the cabin check ends, in the approach "
                                   "or below the ready height"));
  if (f_.landingSecuredQueued && !f_.landingCallsQueued && !f_.seatsLanding)
    waits(1e6,
          ann(AnnType::CrewTakeSeats, CallContext::Landing, {},
              "on a " + terms().noSmokingSwitch + " flick or the gear down"));
  if (f_.deboarding && !f_.deboardComplete)
    timed(f_.deboardDone, ann(AnnType::DeboardingComplete));
  std::stable_sort(v.begin(), v.end(), [](const auto& a, const auto& b) {
    return a.first < b.first;
  });
  std::vector<PendingItem> out;
  out.reserve(v.size());
  for (auto& p : v) out.push_back(std::move(p.second));
  return out;
}

std::vector<std::string> Purser::pendingLabels() const {
  std::vector<std::string> out;
  for (const PendingItem& p : pending()) {
    std::string line = p.type ? annFenixLabel(*p.type, p.context) : p.what;
    if (!p.note.empty()) line += ", " + p.note;
    if (p.inSec >= 0)
      line += p.inSec > 0 ? " in " + mmss(p.inSec) : std::string(" now");
    else if (!p.condition.empty())
      line += " " + p.condition;
    out.push_back(std::move(line));
  }
  return out;
}

std::string Purser::nextLabel() const {
  const auto p = pendingLabels();
  return p.empty() ? std::string("-") : p.front();
}

std::string Purser::nowLabel() const {
  if (!current_) return "-";
  std::string s = annTypeName(current_->type);
  if (current_->ctx != CallContext::Any)
    s += std::string(" (") + contextName(current_->ctx) + ")";
  if (call_.active && !call_.talking)
    s += ": cabin calling, attempt " + std::to_string(call_.attempt + 1);
  return s;
}

}  // namespace xn
