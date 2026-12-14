// Settings defaults, load repairs, and refuelling detection
// (docs/VP_SPEC.md § 4.2).
#include <doctest/doctest.h>

#include "core/refuel.h"
#include "core/settings.h"

using namespace xn;

TEST_CASE("settings: repairs on loading and the 1.0.0-rc.5 defaults") {
  Settings s;
  CHECK(!s.boostQuiet);  // Off by default so packs play at their own level
                         // (docs/VP_SPEC.md (D-31)).
  CHECK(s.paWear == doctest::Approx(0.7f));
  CHECK(!s.preboardMusic);
  CHECK(s.maxWaitMin == doctest::Approx(180));
  Settings r;
  loadSettings(
      Ini::parse("[timing]\nrefuel_rate_kgs = 40\nrefuel_max_kgs = 10\n"), r);
  CHECK(r.refuelMaxKgs >= r.refuelRateKgs);
}

TEST_CASE("refuel detection ignores instant ISCS loads") {
  Settings set;
  RefuelDetector d;
  SimState s;
  s.onGround = true;
  s.fuelKg = 5000;
  for (int k = 0; k <= 4; ++k) {
    s.t = k;
    if (k == 2) s.fuelKg = 12000;
    d.update(s, set);
  }
  CHECK(!d.refueling(s.t));
  double detected = -1;
  for (int k = 5; k <= 20; ++k) {
    s.t = k;
    s.fuelKg += 20;
    const double r = d.update(s, set);
    if (r > 0) detected = r;
  }
  CHECK(detected == doctest::Approx(20).epsilon(0.05));
  CHECK(d.refueling(s.t));
  CHECK(!d.refueling(s.t + 61));  // Detection holds for 60 s.
  s.onGround = false;
  RefuelDetector air;
  for (int k = 0; k <= 5; ++k) {
    s.t = k;
    s.fuelKg += 20;
    air.update(s, set);
  }
  CHECK(!air.refueling(s.t));
}
