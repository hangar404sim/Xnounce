// Unit tests for world-to-body camera transforms, cabin boundary geometry,
// ceiling speaker attenuation, and cabin PA hearing levels
// (docs/VP_SPEC.md § 4.2, § 4.5).
#include <doctest/doctest.h>

#include "aircraft/toliss/toliss_types.h"
#include "aircraft/zibo737/zibo737_types.h"
#include "audio/hearing.h"
#include "core/camera.h"

using namespace xn;

TEST_CASE("camera: world offsets into the aircraft's axes") {
  // Heading north: aft is south, +z in X-Plane's world.
  BodyPoint b = worldToBody(0, 0, 10, 0, 0, 0);
  CHECK(b.z == doctest::Approx(10));
  CHECK(b.x == doctest::Approx(0).epsilon(1e-9));
  // Heading east: aft points west (-x), the right wing south (+z).
  b = worldToBody(-10, 0, 0, 90, 0, 0);
  CHECK(b.z == doctest::Approx(10));
  b = worldToBody(0, 0, 3, 90, 0, 0);
  CHECK(b.x == doctest::Approx(3));
  // Nose up 10 degrees: a point 20 m aft along the fuselage sits lower.
  b = worldToBody(0, -20 * std::sin(10 * 3.14159265358979 / 180),
                  20 * std::cos(10 * 3.14159265358979 / 180), 0, 10, 0);
  CHECK(b.z == doctest::Approx(20));
  CHECK(b.y == doctest::Approx(0).epsilon(1e-9));
  // Rolled 30 degrees right: the right side is lower.
  b = worldToBody(std::cos(30 * 3.14159265358979 / 180),
                  -std::sin(30 * 3.14159265358979 / 180), 0, 0, 0, 30);
  CHECK(b.x == doctest::Approx(1));
  CHECK(b.y == doctest::Approx(0).epsilon(1e-9));
}

TEST_CASE("hearing: the X-Camera views of Run1(XN) are in the cabin") {
  // Real X-Camera coordinates (metres from aircraft reference point) on the
  // LevelUp 737-800, where acf_peZ (pilot eye) is -15.63 m: pilot view at
  // -15.65 m, wing seats from -6.97 m, aft cabin view at +10.56 m.
  const CabinGeometry g =
      zibo737::cabinOf(zibo737::Model::B738, zibo737::Options{});
  CHECK(g.cockpitDepthM == doctest::Approx(1.2f));
  const float eye = -15.63f;
  CHECK(-15.65f - eye < g.cockpitDepthM);  // Pilot view -> cockpit.
  CHECK(-6.97f - eye > g.cockpitDepthM);   // Wing seats -> cabin.
  CHECK(10.56f - eye > g.cockpitDepthM);   // Aft cabin view -> cabin.
  CHECK(10.56f - eye < g.cabinFrontM + g.cabinLengthM);
}

TEST_CASE("hearing: the ceiling speakers along the cabin") {
  const CabinGeometry g =
      zibo737::cabinOf(zibo737::Model::B738, zibo737::Options{});
  // Along passenger rows, speaker coverage averages ~1.0 with slight ripple.
  double sum = 0;
  int n = 0;
  float lo = 10, hi = 0;
  for (float z = g.cabinFrontM + 2; z < g.cabinFrontM + g.cabinLengthM - 2;
       z += 0.1f, ++n) {
    const float l = cabinSpeakerLevel(z, 0.5f, g, 2.0f);
    sum += l;
    lo = std::min(lo, l);
    hi = std::max(hi, l);
  }
  CHECK(sum / n == doctest::Approx(1.0).epsilon(0.06));
  CHECK(lo > 0.85f);
  CHECK(hi < 1.15f);
  CHECK(hi - lo > 0.02f);  // Audible ripple between under-speaker and mid-row.
  // Beyond the passenger rows toward the galleys, level tapers to the 0.5
  // floor.
  CHECK(cabinSpeakerLevel(g.cabinFrontM + g.cabinLengthM + 1, 0, g, 2.0f) <
        0.8f);
  CHECK(cabinSpeakerLevel(200, 0, g, 2.0f) == doctest::Approx(0.5f));
  // Empty/unknown CabinGeometry returns unity gain everywhere.
  CHECK(cabinSpeakerLevel(10, 0, CabinGeometry{}, 2.0f) == 1.0f);
  const CabinGeometry a321 =
      toliss::cabinOf(toliss::Family::A321, toliss::Options{});
  CHECK(a321.cabinLengthM > g.cabinLengthM);
}

TEST_CASE("hearing: in the cabin the clear voice follows the speakers") {
  Settings set;
  SimState s;
  s.cabin = zibo737::cabinOf(zibo737::Model::B738, zibo737::Options{});
  s.cameraInCabin = true;
  s.cameraKnown = true;
  s.cameraAftM = 15;
  const Hearing mid = cabinHearing(set, s);
  CHECK(mid.clear == doctest::Approx(1.0f).epsilon(0.12));
  CHECK(mid.muffled == 0.0f);
  // Aft galley (past last seat row).
  s.cameraAftM = s.cabin.cabinFrontM + s.cabin.cabinLengthM + 1.5f;
  CHECK(cabinHearing(set, s).clear < mid.clear);
  // Without 3D camera coordinates, cabin hearing falls back to unity level.
  s.cameraKnown = false;
  CHECK(cabinHearing(set, s).clear == 1.0f);
  // Cockpit with door closed receives only the muffled bleed at hearingFloor.
  s.cameraInCabin = false;
  s.cockpitDoor = 0;
  const Hearing cockpit = cabinHearing(set, s);
  CHECK(cockpit.clear == 0.0f);
  CHECK(cockpit.muffled == doctest::Approx(set.hearingFloor));
  // PA listen active (e.g., 737 PA mic selected): full clear PA level.
  s.paListen = true;
  s.paListenVol = 1;
  CHECK(cabinHearing(set, s).clear == 1.0f);
}
