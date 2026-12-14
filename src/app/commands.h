/// @file
/// The plugin's menu and commands, and the aircraft commands it watches.
///
/// Xnounce's own commands exist on every aircraft. Each is also registered
/// under its old `fxannounce/...` name, so key and joystick bindings made for
/// FXAnnounce keep working (docs/ARCHITECTURE.md § 5.1).
///
/// Aircraft commands, such as the cockpit's cabin call buttons, are only
/// observed: the handlers are registered ahead of the aircraft's own and
/// always let the press through (docs/ARCHITECTURE.md § 4, rule 4).
#pragma once

#include <XPLMMenus.h>
#include <XPLMUtilities.h>

#include <functional>
#include <string>
#include <vector>

#include "aircraft/module.h"

namespace xn {

/// Manages Xnounce's plugin menu, own commands, and observed aircraft commands.
/// Main thread only; only one instance may be enabled at a time.
class Commands {
 public:
  struct Actions {
    std::function<void()> toggleWindow, skip, advance, toggleMute,
        toggleOverwater, rescan, reenable;
    /// Invoked when an observed aircraft command begins (`xplm_CommandBegin`).
    std::function<void(const ObservedCommand&)> observed;
  };
  struct MenuState {
    bool muted = false, overwater = false, safeMode = false, active = false;
  };

  explicit Commands(Actions actions);
  Commands(const Commands&) = delete;
  Commands& operator=(const Commands&) = delete;

  /// Creates Xnounce's XPLM commands and plugin menu (call from XPluginEnable).
  void enable();
  /// Unregisters all handlers (including observed commands) and destroys the
  /// plugin menu (call from XPluginDisable).
  void disable();
  void updateMenu(const MenuState& state);

  /// Registers pass-through handlers for `commands`, replacing any previously
  /// observed set. Missing aircraft commands are logged.
  void observe(const std::vector<ObservedCommand>& commands);
  void stopObserving();

 private:
  struct Own {
    const char* name;
    const char* description;
    std::function<void()> Actions::* action;
    XPLMCommandRef ref = nullptr;
  };
  struct Watched {
    ObservedCommand command;
    XPLMCommandRef ref = nullptr;
  };

  void buildMenu();
  void destroyMenu();
  static int ownHandler(XPLMCommandRef cmd, XPLMCommandPhase phase,
                        void* refcon);
  static int watchedHandler(XPLMCommandRef cmd, XPLMCommandPhase phase,
                            void* refcon);
  static void menuHandler(void* menuRef, void* itemRef);

  Actions actions_;
  std::vector<Own> own_;
  bool enabled_ = false;
  std::vector<Watched> watched_;

  XPLMMenuID menu_ = nullptr;
  int menuItem_ = -1;
  int miWindow_ = -1, miMute_ = -1, miOverwater_ = -1, miRescan_ = -1,
      miReenable_ = -1;
};

}  // namespace xn
