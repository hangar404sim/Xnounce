/// @file
/// X-Plane's entry points. Each one forwards to `App` inside `guarded`, so no
/// exception ever reaches X-Plane (docs/ARCHITECTURE.md § 4, rule 1).
#include <XPLMDefs.h>

#include <cstring>

#include "app/app.h"
#include "core/guard.h"

PLUGIN_API int XPluginStart(char* outName, char* outSig, char* outDesc) {
  std::strncpy(outName, "Xnounce " XN_VERSION, 255);
  // Stable signature identifying Xnounce to X-Plane and peer plugins. The
  // legacy plugin is detected by its old signature, yosh.fxannounce, in
  // src/app/app.cpp (docs/ARCHITECTURE.md § 5.1).
  std::strncpy(outSig, "nacelle.xnounce", 255);
  std::strncpy(outDesc,
               "Automatic cabin announcements from Fenix-format Airline Packs. "
               "By Nacelle.",
               255);
  return xn::guarded("XPluginStart", 0, [] {
    xn::App::get().start();
    return 1;
  });
}

PLUGIN_API void XPluginStop(void) {
  xn::guarded("XPluginStop", [] { xn::App::get().stop(); });
}

PLUGIN_API int XPluginEnable(void) {
  return xn::guarded("XPluginEnable", 0, [] {
    xn::App::get().enable();
    return 1;
  });
}

PLUGIN_API void XPluginDisable(void) {
  xn::guarded("XPluginDisable", [] { xn::App::get().disable(); });
}

PLUGIN_API void XPluginReceiveMessage(XPLMPluginID, int msg, void* param) {
  xn::guarded("XPluginReceiveMessage",
              [&] { xn::App::get().onMessage(msg, param); });
}
