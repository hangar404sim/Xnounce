/// @file
/// The SimBrief flight plan (OFP) that simbrief_hub publishes: parsing it, the
/// origin check, following it through the flight, and what boarding takes
/// from it: the ETD, the load and the fuel (docs/VP_SPEC.md § 4.1a–b, § 4.2a).
/// Reading the datarefs lives in `src/sim/simbrief_source.h`.
#pragma once

#include <optional>
#include <string>

#include "core/aircraft_type.h"
#include "core/settings.h"

namespace xn {

/// The `sbh/*` datarefs as text, as simbrief_hub publishes them.
struct OfpText {
  int seqno = 0;       ///< 0 until the first download.
  bool stale = false;  ///< The last download failed.
  std::string estOut;  ///< The ETD, UTC epoch seconds.
  std::string icaoAirline, flightNumber, origin, destination, aircraftIcao;
  std::string paxCount, maxPassengers;
  /// The planned ramp fuel and the freight, in the OFP's `units`.
  std::string fuelPlanRamp, freight;
  std::string units;  ///< "kgs" or "lbs".
};

struct Ofp {
  int seqno = 0;
  bool stale = false;
  long long estOut = 0;  ///< The ETD, UTC epoch seconds.
  std::string callsign;  ///< "DLH400"; may be empty.
  std::string origin, destination, aircraftIcao;
  int pax = -1;    ///< -1 when the OFP doesn't say.
  int seats = -1;  ///< -1 when the OFP doesn't say.
  /// Planned ramp fuel and freight in kg, or -1 when absent
  /// (docs/VP_SPEC.md § 4.1b).
  double rampFuelKg = -1, freightKg = -1;
};

std::optional<Ofp> parseOfp(const OfpText& t, std::string* why = nullptr);

/// Great-circle distance in nautical miles between coordinates in degrees.
double distanceNm(double lat1, double lon1, double lat2, double lon2);

/// Checks that the OFP starts where the aircraft is. Returns an empty string
/// when it does, else why not. `originFound` is false when X-Plane doesn't
/// know the origin's code.
std::string checkOfp(const Ofp& ofp, bool originFound, double originLat,
                     double originLon, double acLat, double acLon,
                     const Settings& set);

struct OfpPlace {
  bool found = false;
  double lat = 0, lon = 0;
};

/// Follows the OFP through the flight (docs/VP_SPEC.md § 4.2a): checked
/// against the origin before takeoff, kept from takeoff on and followed by
/// distance (en route, returning, arrived). A newer OFP that arrives in flight
/// is the next leg's and is checked once the aircraft is on the ground.
class OfpTracker {
 public:
  enum class Stage { NoOfp, AtOrigin, NotHere, EnRoute, Returning, Arrived };

  /// One check at sim time `t`. `tookOff` is the purser's state. Once the OFP
  /// is latched, the aircraft is back at its origin only after
  /// `Settings::ofpBackAtOriginS` on the ground near it below 30 kt, so the
  /// takeoff roll stays en route (docs/VP_SPEC.md § 4.2a).
  void update(const std::optional<Ofp>& ofp, const OfpPlace& origin,
              const OfpPlace& dest, double lat, double lon, bool onGround,
              double gsKt, double t, bool tookOff, const Settings& set);
  void reset() { *this = OfpTracker{}; }

  bool usable() const { return usable_; }
  bool currentIsLatched() const { return currentLatched_; }
  bool latched() const { return latched_.has_value(); }
  Stage stage() const { return stage_; }
  const std::string& why() const { return why_; }
  /// The Status line of the flight being flown ("DLH400 EDDM-EGLL: en route
  /// to EGLL, 312 NM"), or empty.
  std::string status() const;

 private:
  struct Latched {
    Ofp ofp;
    OfpPlace origin, dest;
    double maxOrigin = 0, minDest = 1e12;
  };
  std::optional<Latched> latched_;
  int flownSeqno_ = -1;
  Stage stage_ = Stage::NoOfp;
  bool usable_ = false, currentLatched_ = false;
  std::string why_, next_;
  double distOrigin_ = -1, distDest_ = -1;
  // Sim time when the latched flight became slow on the ground at origin, or
  // -1.
  double slowAtOriginSince_ = -1;
};

/// Seconds since midnight, in [0, 86400).
double secondOfDay(double s);
/// Seconds from `nowSec` to `atSec`, wrapped to -12 h … +12 h. X-Plane has no
/// year, so times of day are compared.
double secondsUntil(double atSec, double nowSec);

/// What boarding takes from the OFP (docs/VP_SPEC.md § 4.1a–b): the ETD the
/// doors close for, the load and the fuel.
struct BoardingPlan {
  bool valid = false;
  double etdSec = 0;  ///< UTC seconds since midnight.
  int seqno = 0;
  int pax = 0;  ///< The aircraft's passengers, else the OFP's.
  /// Planned ramp fuel and freight in kg, or -1 when absent
  /// (docs/VP_SPEC.md § 4.1b).
  double rampFuelKg = -1, freightKg = -1;
  std::string summary;  ///< The plan in words, or why there is none.
};
BoardingPlan makeBoardingPlan(const Ofp& ofp, int pax);

std::string zuluLabel(double sec);

}  // namespace xn
