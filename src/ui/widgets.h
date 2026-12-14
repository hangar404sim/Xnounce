/// @file
/// Reusable ImGui widgets scaled relative to the current font size and
/// available width.
#pragma once

#include <imgui.h>

#include <string>

namespace xn::ui {

void Chip(const char* text, ImU32 bg, ImU32 fg);
bool ToggleButton(const char* label, bool on, ImU32 onColor,
                  ImVec2 size = ImVec2(0, 0));
void KV(const char* label, const char* fmt, ...) IM_FMTARGS(2);
void KVColored(const char* label, ImU32 color, const char* fmt, ...)
    IM_FMTARGS(3);
/// Starts a two-column key/value table; call `EndKVTable()` only if this
/// returns true.
bool BeginKVTable(const char* id, float labelWidthEm = 9.0f);
void EndKVTable();
/// Section heading with an underline rule and optional inline note / help icon.
void Heading(const char* text, const char* help = nullptr,
             const char* note = nullptr);
/// Same-line disabled "(?)" indicator with a hover tooltip.
void HelpMarker(const char* text);
/// Hover tooltip for the preceding item, forced to page colors so it stays
/// readable even when invoked inside a card.
void Tooltip(const char* text);
/// Rounded progress bar. Zero `track`/`fill` uses theme defaults; zero `width`
/// fills available width.
void Progress(float frac, ImU32 track = 0, ImU32 fill = 0, float width = 0);

/// Starts a flat panel card. Non-zero `rule` draws a 3 px alert bar down the
/// left edge; `minHeight` aligns card heights across a row; zero `width` fills
/// available width. Always pair with `EndCard()` (even if this returns false).
bool BeginCard(const char* id, float minHeight = 0, ImU32 rule = 0,
               float width = 0);
/// Ends a card opened by `BeginCard()` and returns its unconstrained natural
/// content height.
float EndCard();
void CardTitle(const char* text);
/// Bold wrapped text at `scale` times base size; zero `color` uses the current
/// text color.
void BigText(const char* text, float scale = 1.5f, ImU32 color = 0);
/// Renders `from`, a progress track with an aircraft marker at `frac`, and
/// `to`.
void RouteBar(const char* from, const char* to, float frac);
/// Centers `text` horizontally when it fits on one line, otherwise wraps it;
/// zero `color` uses the current text color.
void TextCentered(const char* text, ImU32 color = 0);

/// Two-label toggle switch where `*rightOn == true` selects `right`. Returns
/// true on the frame it is toggled.
bool PillSwitch(const char* id, const char* left, const char* right,
                bool* rightOn);

/// Formats seconds since midnight as "HH:MMZ", or "--:--Z" when negative.
std::string zuluText(double sec);
/// Formats seconds since midnight as "HH:MM (H:MM AM/PM)", or "unknown" when
/// negative.
std::string localText(double sec);
/// Formats a duration in seconds as "M:SS", or "H:MM:SS" from 1 hour up
/// (negative clamps to 0).
std::string mmssText(double sec);
/// Renders `zuluSec` in monospace with `localSec` in its tooltip when >= 0;
/// zero `color` uses the current text color.
void TextZulu(double zuluSec, double localSec, ImU32 color = 0);

}  // namespace xn::ui
