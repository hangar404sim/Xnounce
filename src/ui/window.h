/// @file
/// X-Plane floating window host via ImgWindow (Panel Graphics on X-Plane
/// 12.4.4+, OpenGL earlier; pop-out and VR provided by ImgWindow).
#pragma once

#include <functional>

#include "ui/model.h"

namespace xn::ui {

/// Where the window gets its model; the provider returns null while the
/// plugin is not running.
void setModelProvider(std::function<UiModel*()> provider);

void showWindow(bool show);
void toggleWindow();
bool windowVisible();
/// Saves window geometry and visibility, then destroys the ImgWindow.
void destroyWindow();
/// Destroys the window and releases ImgWindow's shared font atlas while XPLM
/// is still valid (called from XPluginDisable), preventing static destructors
/// from calling into X-Plane (docs/ARCHITECTURE.md § 4).
void shutdownUi();

}  // namespace xn::ui
