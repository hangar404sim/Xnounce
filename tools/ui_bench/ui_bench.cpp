// xn_ui_bench: measures CPU frame-build time under heavy data, resize settle
// frame counts, and per-refresh log copy cost using ImGui's null backend and
// real B612 fonts (no OpenGL). Build with the release preset for meaningful
// timings:
//
//   cmake --build --preset release --target xn_ui_bench
//   build/release/xn_ui_bench
#include <imgui.h>
#include <imgui_impl_null.h>

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <deque>
#include <string>
#include <vector>

#include "aircraft/options.h"
#include "core/pack_library.h"
#include "sample_model.h"
#include "ui/panel.h"
#include "ui/theme.h"

namespace {

using Clock = std::chrono::steady_clock;

// FNV-1a-style hash of all vertex positions quantized to quarter-pixels, used
// to detect when ImGui's layout stops changing after a resize.
std::uint64_t layoutHash() {
  std::uint64_t h = 1469598103934665603ull;
  for (const ImDrawList* dl : ImGui::GetDrawData()->CmdLists)
    for (const ImDrawVert& v : dl->VtxBuffer) {
      const auto x = static_cast<std::int64_t>(v.pos.x * 4);
      const auto y = static_cast<std::int64_t>(v.pos.y * 4);
      h = (h ^ static_cast<std::uint64_t>(x)) * 1099511628211ull;
      h = (h ^ static_cast<std::uint64_t>(y)) * 1099511628211ull;
    }
  return h;
}

// Builds one ImGui frame and returns its CPU duration in microseconds.
double frame(xn::ui::UiModel& m, xn::ui::UiState& s, float w, float h) {
  const auto t0 = Clock::now();
  ImGui_ImplNullPlatform_NewFrame();
  ImGui_ImplNullRender_NewFrame();
  ImGuiIO& io = ImGui::GetIO();
  io.DisplaySize = ImVec2(w, h);
  io.DeltaTime = 1.0f / 60.0f;
  const xn::Settings* set = m.settings;
  xn::ui::setTheme(
      set && set->theme == 1 ? xn::ui::Theme::White : xn::ui::Theme::Dark,
      set && set->colorBlind);
  xn::ui::applyStyle(set ? set->fontScale : 1.0f);
  ImGui::NewFrame();
  ImGui::SetNextWindowPos(ImVec2(0, 0));
  ImGui::SetNextWindowSize(io.DisplaySize);
  ImGui::Begin("Xnounce", nullptr, ImGuiWindowFlags_NoDecoration);
  xn::ui::drawPanel(m, s);
  ImGui::End();
  ImGui::Render();
  ImGui_ImplNullRender_RenderDrawData(ImGui::GetDrawData());
  return std::chrono::duration<double, std::micro>(Clock::now() - t0).count();
}

struct Stats {
  double median, p95, max;
};

Stats stats(std::vector<double> v) {
  std::sort(v.begin(), v.end());
  return {v[v.size() / 2], v[v.size() * 95 / 100], v.back()};
}

}  // namespace

int main() {
  ImGui::CreateContext();
  ImGuiIO& io = ImGui::GetIO();
  io.IniFilename = nullptr;
  ImGui_ImplNullPlatform_Init();
  ImGui_ImplNullRender_Init();
  // Match ImgWindow's OpenGL renderer, which ignores VtxOffset.
  io.BackendFlags &= ~ImGuiBackendFlags_RendererHasVtxOffset;
  xn::ui::addFonts(io.Fonts);

  xn::Settings settings;
  settings.showLog = true;
  settings.showTimeline = true;
  xn::AircraftOptions aircraftOptions;
  std::vector<xn::SettingDef> defs = xn::coreSettingDefs(settings);
  for (xn::SettingDef& d : xn::aircraftSettingDefs(aircraftOptions))
    defs.push_back(d);
  xn::PackLibrary lib = xn::sample::bigLibrary();
  xn::ui::UiModel m;
  m.version = "bench";
  m.settings = &settings;
  m.settingDefs = &defs;
  m.library = &lib;
  m.explain = [](int, int) { return std::vector<std::string>{"x"}; };
  xn::sample::fillBench(m);

  std::printf(
      "frame build time, 900 x 720, 1000-file pack, 400 log lines, 200 "
      "timeline rows (microseconds)\n");
  std::printf("%-10s %8s %8s %8s %10s\n", "tab", "median", "p95", "max",
              "vertices");
  for (int tab : xn::ui::kTabIds) {
    xn::ui::UiState s;
    s.tab = tab;
    for (int f = 0; f < 10; ++f)
      frame(m, s, 900, 720);  // warm up font atlas and layout
    std::vector<double> t;
    for (int f = 0; f < 200; ++f) t.push_back(frame(m, s, 900, 720));
    int vtx = 0;
    for (const ImDrawList* dl : ImGui::GetDrawData()->CmdLists)
      vtx += dl->VtxBuffer.Size;
    const Stats st = stats(t);
    std::printf("%-10s %8.0f %8.0f %8.0f %10d\n", xn::ui::tabName(tab),
                st.median, st.p95, st.max, vtx);
  }

  std::printf(
      "\nframes until the layout stops moving after a resize from 760 to 1100 "
      "wide\n");
  for (int tab : xn::ui::kTabIds) {
    xn::ui::UiState s;
    s.tab = tab;
    for (int f = 0; f < 10; ++f) frame(m, s, 760, 720);
    std::uint64_t last = 0;
    int settled = -1;
    for (int f = 0; f < 12; ++f) {
      frame(m, s, 1100, 720);
      const std::uint64_t h = layoutHash();
      if (f > 0 && h == last) {
        settled = f;
        break;
      }
      last = h;
    }
    std::printf("%-10s %s%d\n", xn::ui::tabName(tab), settled < 0 ? "> " : "",
                settled < 0 ? 12 : settled);
  }

  {
    std::vector<double> t;
    for (int k = 0; k < 200; ++k) {
      const auto t0 = Clock::now();
      std::deque<xn::LogLine> copy = m.log;
      t.push_back(
          std::chrono::duration<double, std::micro>(Clock::now() - t0).count());
      if (copy.empty()) return 1;
    }
    const Stats st = stats(t);
    std::printf(
        "\ncopying the 400-line log into the model: median %.0f us, p95 %.0f "
        "us\n",
        st.median, st.p95);
  }

  ImGui_ImplNullRender_Shutdown();
  ImGui_ImplNullPlatform_Shutdown();
  ImGui::DestroyContext();
  return 0;
}
