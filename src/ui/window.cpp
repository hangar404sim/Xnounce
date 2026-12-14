#include "ui/window.h"

#include <XPLMDisplay.h>

#include <chrono>

#include "ImgWindow.h"
#include "core/guard.h"
#include "ui/panel.h"
#include "ui/theme.h"

namespace xn::ui {

namespace {

constexpr int kMinW = 520, kMinH = 380;

std::function<UiModel*()> gProvider;
UiState gState;

class XnWindow : public ImgWindow {
 public:
  XnWindow(int l, int t, int r, int b)
      : ImgWindow(l, t, r, b, xplm_WindowDecorationRoundRectangle,
                  xplm_WindowLayerFloatingWindows) {
    SetWindowTitle("Xnounce");
    SetWindowResizingLimits(kMinW, kMinH, 3000, 2400);
    // ImgWindow's constructor leaves its ImGui context current; disable
    // imgui.ini so ImGui doesn't write a file into X-Plane's directory.
    ImGui::GetIO().IniFilename = nullptr;
  }

  void storeGeometry(Settings& s) {
    // Pop-out OS windows and VR windows don't use X-Plane global boxels; skip
    // saving so we don't overwrite the in-sim geometry.
    if (!IsInsideSim()) return;
    GetWindowGeometry(s.winLeft, s.winTop, s.winRight, s.winBottom);
  }

 protected:
  void buildInterface() override {
    guarded("window.build", [&] {
      UiModel* m = gProvider ? gProvider() : nullptr;
      const Settings* s = m ? m->settings : nullptr;
      setTheme(s && s->theme == 1 ? Theme::White : Theme::Dark,
               s && s->colorBlind);
      applyStyle(s ? s->fontScale : 1.0f);
      if (!m) {
        ImGui::TextDisabled("Xnounce is not running.");
        return;
      }
      if (mFirstRender && s) gState.tab = s->tab;
      const auto t0 = std::chrono::steady_clock::now();
      drawPanel(*m, gState);
      const float ms = std::chrono::duration<float, std::milli>(
                           std::chrono::steady_clock::now() - t0)
                           .count();
      gState.frameMs =
          gState.frameMs > 0 ? gState.frameMs * 0.9f + ms * 0.1f : ms;
      if (m->settings) m->settings->tab = gState.tab;
    });
  }
};

XnWindow* gWindow = nullptr;

Settings* currentSettings() {
  UiModel* m = gProvider ? gProvider() : nullptr;
  return m ? m->settings : nullptr;
}

}  // namespace

void setModelProvider(std::function<UiModel*()> provider) {
  gProvider = std::move(provider);
}

void showWindow(bool show) {
  Settings* s = currentSettings();
  if (!gWindow) {
    if (!show) return;
    int l = s ? s->winLeft : 0, t = s ? s->winTop : 0, r = s ? s->winRight : 0,
        b = s ? s->winBottom : 0;
    int sl, st, sr, sb;
    XPLMGetScreenBoundsGlobal(&sl, &st, &sr, &sb);
    const bool onScreen = r - l >= kMinW && t - b >= kMinH && l >= sl &&
                          r <= sr && t <= st && b >= sb;
    // First open or saved geometry is off-screen (e.g. monitor layout changed):
    // center a 760 x 640 window in X-Plane global boxels (Y increases upward).
    if (!onScreen) {
      const int w = 760, h = 640;
      l = sl + ((sr - sl) - w) / 2;
      t = st - ((st - sb) - h) / 2;
      r = l + w;
      b = t - h;
    }
    loadFonts();
    gWindow = new XnWindow(l, t, r, b);
  }
  if (!show && s) gWindow->storeGeometry(*s);
  gWindow->SetVisible(show);
  if (s) s->windowVisible = show;
}

void toggleWindow() { showWindow(!windowVisible()); }

bool windowVisible() { return gWindow && gWindow->GetVisible(); }

void destroyWindow() {
  if (!gWindow) return;
  if (Settings* s = currentSettings()) {
    gWindow->storeGeometry(*s);
    s->windowVisible = gWindow->GetVisible();
  }
  delete gWindow;
  gWindow = nullptr;
  // Re-apply saved tab selection when a new ImgWindow context is created.
  gState.tabRestored = false;
}

void shutdownUi() {
  destroyWindow();
  ImgWindow::sFontAtlas.reset();
  ImgWindow::Shutdown();
  // Clear raw ImFont* pointers whose backing atlas was just destroyed.
  fonts() = Fonts{};
}

}  // namespace xn::ui
