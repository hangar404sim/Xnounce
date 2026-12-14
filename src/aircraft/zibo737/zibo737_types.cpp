#include "aircraft/zibo737/zibo737_types.h"

#include "core/strings.h"

namespace xn::zibo737 {

Model modelFrom(std::string_view icao, std::string_view acfFile) {
  const std::string i = toUpper(trim(icao));
  if (i == "B736") return Model::B736;
  if (i == "B737") return Model::B737;
  if (i == "B738") return Model::B738;
  if (i == "B739")
    return icontains(acfFile, "9E") ? Model::B739ER : Model::B739;
  return Model::Unknown;
}

const char* modelName(Model m) {
  switch (m) {
    case Model::B736:
      return "737-600";
    case Model::B737:
      return "737-700";
    case Model::B738:
      return "737-800";
    case Model::B739:
      return "737-900";
    case Model::B739ER:
      return "737-900ER";
    case Model::Unknown:
      break;
  }
  return "";
}

const CockpitTerms& terms() {
  static const CockpitTerms t = [] {
    CockpitTerms c;
    c.fms = "FMC";
    c.cabinCallButtons = "the overhead ATTEND button";
    c.noSmokingSwitch = "NO SMOKING (CHIME)";
    c.payloadPlace = "the EFB";
    c.leversAtTakeoff = "thrust levers at takeoff thrust";
    c.takeoffPowerCue = "TO/GA engaged";
    c.touchdownCue = "the air/ground sensor";
    return c;
  }();
  return t;
}

AircraftType makeType(Model m, const Options&) {
  AircraftType t;
  t.terms = terms();
  // 737 audio panels have no interphone receiver (docs/VP_SPEC.md, D-33).
  t.cockpitTakesInterphone = false;
  switch (m) {
    case Model::B736:
      t.id = "b736";
      t.tags = {"B736"};
      t.typeFactor = 0.7f;
      break;
    case Model::B737:
      t.id = "b737";
      t.tags = {"B737"};
      t.typeFactor = 0.8f;
      break;
    case Model::B738:
    case Model::Unknown:
      t.id = "b738";
      t.tags = {"B738"};
      t.typeFactor = 1.0f;
      break;
    case Model::B739:
    case Model::B739ER:
      t.id = m == Model::B739 ? "b739" : "b739er";
      t.tags = {"B739"};
      t.typeFactor = m == Model::B739 ? 1.1f : 1.15f;
      break;
  }
  t.designators = t.tags;
  t.label = modelName(m == Model::Unknown ? Model::B738 : m);
  t.specific = t.tags.back();
  return t;
}

CabinGeometry cabinOf(Model m, const Options& o) {
  CabinGeometry g;
  g.cockpitDepthM = o.cockpitDepthM;
  g.cabinFrontM = o.cockpitDepthM;
  // The LevelUp -800's cabin sound space runs from 1.1 to 30.0 m aft of the
  // eye (737_80NG.snd). The other models differ by their fuselage length.
  switch (m) {
    case Model::B736:
      g.cabinLengthM = 20.5f;
      break;
    case Model::B737:
      g.cabinLengthM = 22.9f;
      break;
    case Model::B739:
    case Model::B739ER:
      g.cabinLengthM = 31.4f;
      break;
    case Model::B738:
    case Model::Unknown:
      g.cabinLengthM = 28.8f;
      break;
  }
  return g;
}

}  // namespace xn::zibo737
