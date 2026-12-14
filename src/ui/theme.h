/// @file
/// UI appearance: Dark (navy with Delta blue and red) and White (Emirates red)
/// palettes, B612 fonts, and ImGui style setup (docs/ARCHITECTURE.md § 7).
#pragma once

#include <imgui.h>

namespace xn::ui {

struct Fonts {
  ImFont* regular = nullptr;
  ImFont* bold = nullptr;
  ImFont* mono = nullptr;
};
Fonts& fonts();
/// Adds the three embedded B612 fonts to `atlas` (plugin or headless test).
void addFonts(ImFontAtlas* atlas);
/// Populates ImgWindow's shared font atlas on first window open (idempotent).
void loadFonts();

enum class Theme { Dark = 0, White = 1 };

struct Palette {
  ImU32 page, panel, field, fieldHover, border;
  ImU32 text, dim, hdr;
  ImU32 chrome;  ///< Selected sidebar item and pressed button highlight.
  ImU32 accent;  ///< Check marks, slider grabs, progress fills.
  ImU32 brand;   ///< Active tab overline and sidebar accent bar.
  ImU32 tab, tabHover, tabSelected;
  /// ECAM status colors (green normal, amber caution, red error); swapped to
  /// Okabe-Ito-derived hues in color-blind mode.
  ImU32 ok, warn, bad;
  ImU32 track, chipBg;
  /// Card-scoped semantic colors (currently aliased to the page palette so
  /// flat cards match the surrounding theme).
  ImU32 cardBg, cardText, cardDim, cardOk, cardWarn, cardBad, cardButton,
      cardButtonHover;
  bool dark;
};
const Palette& pal();
void setTheme(Theme t, bool colorBlind);

/// Applies the active theme and `fontScale` to the current ImGui context
/// (safe to call every frame).
void applyStyle(float fontScale);

inline ImVec4 vec(ImU32 c) { return ImGui::ColorConvertU32ToFloat4(c); }
ImU32 withAlpha(ImU32 c, float a);

/// Pushes a font sized relative to `FontSizeBase`. Pass null for `f` to change
/// only the size while keeping the current font.
void pushFont(ImFont* f, float scale = 1.0f);

}  // namespace xn::ui
