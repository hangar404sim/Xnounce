/// @file
/// The SimBrief flight plan through a flight: reading it, checking that it
/// belongs to where the aircraft is, following it once airborne, and turning
/// it into the boarding plan (docs/VP_SPEC.md § 4.1a, § 4.2a).
///
/// The plan comes from the simbrief_hub plugin and the airport positions from
/// X-Plane's navigation data. Both sit behind `FlightPlanSource`, so the
/// service itself needs no X-Plane and can be tested with a stand-in.
#pragma once

#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "core/aircraft_type.h"
#include "core/settings.h"
#include "core/sim_state.h"
#include "core/simbrief.h"

namespace xn {

/// Where the flight plan and the airports come from.
class FlightPlanSource {
 public:
  virtual ~FlightPlanSource() = default;
  /// Looks for a new plan. True when `text()` changed.
  virtual bool poll(double now) = 0;
  /// Forgets what was read (a new aircraft was loaded).
  virtual void reset() = 0;
  /// The simbrief_hub plugin is running.
  virtual bool installed() const = 0;
  virtual const OfpText& text() const = 0;
  /// Position of the airport with exactly this ICAO code, searched near the
  /// given point. False when X-Plane doesn't know the code.
  virtual bool findAirport(const std::string& icao, double nearLat,
                           double nearLon, double& lat, double& lon) = 0;
};

class FlightPlanService {
 public:
  /// Both arguments must outlive the service.
  FlightPlanService(FlightPlanSource& source, const Settings& settings);

  /// Receives lines for the flight trace, with the purser clock.
  void setEventSink(std::function<void(double, const std::string&)> sink) {
    sink_ = std::move(sink);
  }

  /// An aircraft was activated: forget the plan and start over.
  void reset();
  /// The flight was reset (teleport, new situation): check the plan again
  /// right away and forget how far the aircraft had flown.
  void resetFlight();

  /// One tick: reads a new plan, checks it against the aircraft's position
  /// and updates the boarding plan.
  /// @param tookOff The purser's "took off" state. A plan accepted at
  ///        takeoff stays this flight's plan from then on.
  /// @param flyingIcao ICAO designator of the loaded aircraft, for the log
  ///        line about a plan made for another type.
  void tick(const SimState& sim, bool tookOff, const AircraftType& type,
            const std::string& flyingIcao);

  /// Freezes the boarding plan's passenger count once boarding starts so
  /// incremental passenger counts during boarding do not shift the boarding
  /// duration estimate.
  void setBoardingBegun(bool begun) { boardingBegun_ = begun; }

  /// ETD and planned load derived from the active OFP. When invalid, `summary`
  /// explains why.
  const BoardingPlan& plan() const { return plan_; }
  /// The plan's callsign while the plan may choose the Airline Pack: it
  /// passed its check, or it is this flight's plan. Otherwise empty.
  std::string callsign() const {
    return ofp_ && (ofpOk_ || tracker_.currentIsLatched()) ? ofp_->callsign
                                                           : std::string();
  }
  /// Lines that describe the current state, for the start of a new trace.
  std::vector<std::string> traceIntro() const;

  bool installed() const { return source_.installed(); }
  const std::optional<Ofp>& ofp() const { return ofp_; }
  /// Why there is no plan. Empty when there is one.
  const std::string& noPlanReason() const { return ofpWhy_; }
  /// True when the current plan passed its origin check.
  bool accepted() const { return ofpOk_; }
  /// Why the plan failed its check. Empty when it passed.
  const std::string& rejection() const { return ofpCheck_; }
  const OfpTracker& tracker() const { return tracker_; }
  /// Origin airport coordinates; `found` is false until resolved.
  const OfpPlace& origin() const { return originPlace_; }
  /// Destination airport coordinates; `found` is false until resolved.
  const OfpPlace& destination() const { return destPlace_; }
  /// True when `origin()` and `destination()` belong to the current plan.
  bool placesCurrent() const { return ofp_ && originSeqno_ == ofp_->seqno; }

 private:
  void readPlan(const AircraftType& type, const std::string& flyingIcao);
  void check(const SimState& sim, bool tookOff, bool force);
  void updateBoardingPlan(const SimState& sim);
  void event(double t, const std::string& what) {
    if (sink_) sink_(t, what);
  }

  FlightPlanSource& source_;
  const Settings& settings_;
  std::function<void(double, const std::string&)> sink_;

  std::optional<Ofp> ofp_;
  std::string ofpWhy_;
  bool ofpOk_ = false;
  std::string ofpCheck_;
  OfpPlace originPlace_, destPlace_;
  /// Plan seqno the cached airport positions belong to, or -1 if none.
  int originSeqno_ = -1;
  /// Purser clock time when airport lookup for `originSeqno_` began, or -1.
  double lookupSince_ = -1;
  /// True while retrying a missed origin lookup (docs/VP_SPEC.md § 4.2a).
  bool lookupPending_ = false;
  bool boardingBegun_ = false;
  /// Frozen passenger count kept while boarding is in progress, or -1.
  int boardingPax_ = -1;
  OfpTracker tracker_;
  bool lastTookOff_ = false;
  double nextCheck_ = -1;
  BoardingPlan plan_;
  /// Latest boarding plan summary, emitted at the start of a new trace.
  std::string planLogged_;
  /// Last logged summary; suppresses duplicate log and trace lines.
  std::string planLogKey_;
  int loggedSeqno_ = -1;
};

}  // namespace xn
