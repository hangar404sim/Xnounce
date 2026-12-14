/// @file
/// Registers the B612 fonts in ImgWindow's shared atlas. Kept separate from
/// `fonts_b612.cpp` so the pure `xn_ui` library builds without ImgWindow or
/// XPLM (docs/ARCHITECTURE.md § 1).
#include <memory>

#include "ImgWindow.h"
#include "ui/theme.h"

namespace xn::ui {

void loadFonts() {
  if (ImgWindow::sFontAtlas) return;
  ImgWindow::sFontAtlas = std::make_shared<ImgFontAtlas>();
  addFonts(ImgWindow::sFontAtlas->getAtlas());
}

}  // namespace xn::ui
