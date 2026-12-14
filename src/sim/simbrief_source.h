/// @file
/// Reads the OFP published by the optional simbrief_hub plugin (`sbh/*`) and
/// looks up airports in X-Plane's navigation data (docs/VP_SPEC.md § 4.2a).
/// simbrief_hub may load after Xnounce. Main thread only.
#pragma once

#include <string>
#include <vector>

#include "app/flight_plan_service.h"
#include "core/simbrief.h"
#include "sim/dataref.h"

namespace xn {

class SimbriefSource : public FlightPlanSource {
 public:
  SimbriefSource();
  // `refs_` stores pointers to this object's DataRef members.
  SimbriefSource(const SimbriefSource&) = delete;
  SimbriefSource& operator=(const SimbriefSource&) = delete;

  /// Probes for simbrief_hub every 10 s until found, then re-reads the OFP
  /// whenever `sbh/seqno` or `sbh/stale` changes (or if the hub disappears).
  /// Returns true when `text()` changed.
  bool poll(double now) override;
  void reset() override;
  bool installed() const override { return installed_; }
  const OfpText& text() const override { return text_; }

  bool findAirport(const std::string& icao, double nearLat, double nearLon,
                   double& lat, double& lon) override;

 private:
  DataRef seqno_{"sbh/seqno"}, stale_{"sbh/stale"}, estOut_{"sbh/est_out"},
      airline_{"sbh/icao_airline"}, flightNo_{"sbh/flight_number"},
      origin_{"sbh/origin"}, dest_{"sbh/destination"}, pax_{"sbh/pax_count"},
      maxPax_{"sbh/max_passengers"}, acIcao_{"sbh/aircraft_icao"},
      fuelRamp_{"sbh/fuel_plan_ramp"}, freight_{"sbh/freight"},
      units_{"sbh/units"};
  std::vector<DataRef*> refs_;
  double nextResolve_ = -1;
  bool installed_ = false;
  int seenSeqno_ = -1;
  int seenStale_ = -1;
  OfpText text_;
};

}  // namespace xn
