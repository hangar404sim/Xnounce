// xn_shots: renders README window screenshots without X-Plane or a GPU.
// Builds each tab with ImGui's null platform backend and the real B612 fonts
// using sample_model.h, then CPU-rasterizes the draw lists at 2x scale in both
// themes to <out-dir>/window-<tab>-<theme>.png (default: docs/img).
//
//   cmake --preset dev -DXN_SHOTS=ON
//   cmake --build --preset dev --target xn_shots
//   build/dev/xn_shots docs/img
#include <imgui.h>
#include <imgui_impl_null.h>

#define STB_IMAGE_WRITE_IMPLEMENTATION
#include <stb_image_write.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <string>
#include <vector>

#include "aircraft/options.h"
#include "sample_model.h"
#include "ui/panel.h"
#include "ui/theme.h"

namespace {

// Untransformed 0..1 RGB framebuffer alpha-blended directly (no sRGB
// decoding/encoding), matching a GPU rendering to a non-sRGB target.
struct Canvas {
  int w = 0, h = 0;
  std::vector<float> rgb;
  Canvas(int width, int height, ImVec4 clear)
      : w(width), h(height), rgb(static_cast<size_t>(width) * height * 3) {
    for (size_t k = 0; k < rgb.size(); k += 3) {
      rgb[k] = clear.x;
      rgb[k + 1] = clear.y;
      rgb[k + 2] = clear.z;
    }
  }
  void blend(int x, int y, float r, float g, float b, float a) {
    float* p = &rgb[(static_cast<size_t>(y) * w + x) * 3];
    p[0] += (r - p[0]) * a;
    p[1] += (g - p[1]) * a;
    p[2] += (b - p[2]) * a;
  }
  bool save(const std::string& path) const {
    std::vector<unsigned char> out(rgb.size());
    for (size_t k = 0; k < rgb.size(); ++k)
      out[k] = static_cast<unsigned char>(
          std::lround(std::clamp(rgb[k], 0.0f, 1.0f) * 255.0f));
    return stbi_write_png(path.c_str(), w, h, 3, out.data(), w * 3) != 0;
  }
};

// Satisfies ImGui 1.92's texture lifecycle by storing each ImTextureData* as
// its own ImTextureID; pixels already live in ImTextureData for CPU sampling.
void updateTextures(ImDrawData* dd) {
  if (!dd->Textures) return;
  for (ImTextureData* tex : *dd->Textures) {
    if (tex->Status == ImTextureStatus_WantCreate) {
      tex->SetTexID(static_cast<ImTextureID>(reinterpret_cast<intptr_t>(tex)));
      tex->SetStatus(ImTextureStatus_OK);
    } else if (tex->Status == ImTextureStatus_WantUpdates) {
      tex->SetStatus(ImTextureStatus_OK);
    } else if (tex->Status == ImTextureStatus_WantDestroy) {
      tex->SetTexID(ImTextureID_Invalid);
      tex->SetStatus(ImTextureStatus_Destroyed);
    }
  }
}

// Nearest-neighbor sample in 0..1 RGBA. ImGui 1.92 rasterizes glyphs at their
// drawn pixel size, so textured quads are pixel-aligned.
void texel(const ImTextureData* t, float u, float v, float out[4]) {
  if (!t || !t->Pixels) {
    out[0] = out[1] = out[2] = out[3] = 1;
    return;
  }
  const int x = std::clamp(static_cast<int>(u * t->Width), 0, t->Width - 1);
  const int y = std::clamp(static_cast<int>(v * t->Height), 0, t->Height - 1);
  const unsigned char* p =
      t->Pixels + (static_cast<size_t>(y) * t->Width + x) * t->BytesPerPixel;
  if (t->Format == ImTextureFormat_Alpha8) {
    out[0] = out[1] = out[2] = 1;
    out[3] = p[0] / 255.0f;
  } else {
    for (int c = 0; c < 4; ++c) out[c] = p[c] / 255.0f;
  }
}

// Half-space rasterizer sampled at pixel centers with the top-left fill rule
// so adjacent triangles never double-blend shared edges.
void triangle(Canvas& c, const ImDrawVert& a, const ImDrawVert& b,
              const ImDrawVert& d, const ImVec4& clip,
              const ImTextureData* tex) {
  auto edge = [](const ImVec2& p, const ImVec2& q, float x, float y) {
    return (q.x - p.x) * (y - p.y) - (q.y - p.y) * (x - p.x);
  };
  const float area = edge(a.pos, b.pos, d.pos.x, d.pos.y);
  if (std::fabs(area) < 1e-6f) return;
  const ImDrawVert* v[3] = {&a, &b, &d};
  // Ensure positive signed area (clockwise in Y-down screen space).
  if (area < 0) std::swap(v[1], v[2]);
  const float sArea = std::fabs(area);
  auto topLeft = [](const ImVec2& p, const ImVec2& q) {
    const float dy = q.y - p.y, dx = q.x - p.x;
    return dy < 0 || (dy == 0 && dx > 0);
  };
  const bool tl0 = topLeft(v[1]->pos, v[2]->pos),
             tl1 = topLeft(v[2]->pos, v[0]->pos),
             tl2 = topLeft(v[0]->pos, v[1]->pos);
  const int x0 = std::max(
      {0, static_cast<int>(std::floor(clip.x)),
       static_cast<int>(std::floor(std::min({a.pos.x, b.pos.x, d.pos.x})))});
  const int y0 = std::max(
      {0, static_cast<int>(std::floor(clip.y)),
       static_cast<int>(std::floor(std::min({a.pos.y, b.pos.y, d.pos.y})))});
  const int x1 = std::min(
      {c.w, static_cast<int>(std::ceil(clip.z)),
       static_cast<int>(std::ceil(std::max({a.pos.x, b.pos.x, d.pos.x})))});
  const int y1 = std::min(
      {c.h, static_cast<int>(std::ceil(clip.w)),
       static_cast<int>(std::ceil(std::max({a.pos.y, b.pos.y, d.pos.y})))});
  float col[3][4];
  for (int k = 0; k < 3; ++k) {
    const ImU32 u = v[k]->col;
    col[k][0] = ((u >> IM_COL32_R_SHIFT) & 0xFF) / 255.0f;
    col[k][1] = ((u >> IM_COL32_G_SHIFT) & 0xFF) / 255.0f;
    col[k][2] = ((u >> IM_COL32_B_SHIFT) & 0xFF) / 255.0f;
    col[k][3] = ((u >> IM_COL32_A_SHIFT) & 0xFF) / 255.0f;
  }
  for (int y = y0; y < y1; ++y)
    for (int x = x0; x < x1; ++x) {
      const float px = x + 0.5f, py = y + 0.5f;
      float w0 = edge(v[1]->pos, v[2]->pos, px, py);
      float w1 = edge(v[2]->pos, v[0]->pos, px, py);
      float w2 = edge(v[0]->pos, v[1]->pos, px, py);
      if (w0 < 0 || w1 < 0 || w2 < 0) continue;
      if ((w0 == 0 && !tl0) || (w1 == 0 && !tl1) || (w2 == 0 && !tl2)) continue;
      w0 /= sArea;
      w1 /= sArea;
      w2 /= sArea;
      const float u = w0 * v[0]->uv.x + w1 * v[1]->uv.x + w2 * v[2]->uv.x;
      const float t = w0 * v[0]->uv.y + w1 * v[1]->uv.y + w2 * v[2]->uv.y;
      float tx[4];
      texel(tex, u, t, tx);
      float rgba[4];
      for (int k = 0; k < 4; ++k)
        rgba[k] = (w0 * col[0][k] + w1 * col[1][k] + w2 * col[2][k]) * tx[k];
      if (rgba[3] <= 0) continue;
      c.blend(x, y, rgba[0], rgba[1], rgba[2], std::min(1.0f, rgba[3]));
    }
}

void rasterize(Canvas& c, ImDrawData* dd) {
  updateTextures(dd);
  for (const ImDrawList* dl : dd->CmdLists)
    for (const ImDrawCmd& cmd : dl->CmdBuffer) {
      if (cmd.UserCallback) continue;
      const ImVec4 clip(
          cmd.ClipRect.x - dd->DisplayPos.x, cmd.ClipRect.y - dd->DisplayPos.y,
          cmd.ClipRect.z - dd->DisplayPos.x, cmd.ClipRect.w - dd->DisplayPos.y);
      const ImTextureData* tex = reinterpret_cast<const ImTextureData*>(
          static_cast<intptr_t>(cmd.GetTexID()));
      for (unsigned k = 0; k + 2 < cmd.ElemCount; k += 3) {
        const ImDrawIdx* idx = dl->IdxBuffer.Data + cmd.IdxOffset + k;
        const ImDrawVert* vtx = dl->VtxBuffer.Data + cmd.VtxOffset;
        triangle(c, vtx[idx[0]], vtx[idx[1]], vtx[idx[2]], clip, tex);
      }
    }
}

std::string lower(std::string s) {
  for (char& ch : s)
    ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
  return s;
}

// Renders `tab` in `theme` (0 = dark, 1 = white) at `w` x `h` logical points
// scaled by `scale` to `<dir>/window-<tab>-<theme>.png`.
bool shoot(int tab, int theme, float w, float h, float scale,
           const std::string& dir) {
  ImGui::CreateContext();
  ImGuiIO& io = ImGui::GetIO();
  io.IniFilename = nullptr;
  ImGui_ImplNullPlatform_Init();
  io.BackendFlags |= ImGuiBackendFlags_RendererHasVtxOffset |
                     ImGuiBackendFlags_RendererHasTextures;
  xn::ui::addFonts(io.Fonts);

  xn::Settings settings;
  settings.theme = theme;
  settings.showTimeline = true;
  settings.showLog = tab == xn::ui::TAB_LOG;
  settings.fontScale = scale;
  xn::AircraftOptions aircraftOptions;
  std::vector<xn::SettingDef> defs = xn::coreSettingDefs(settings);
  for (xn::SettingDef& d : xn::aircraftSettingDefs(aircraftOptions))
    defs.push_back(d);
  xn::PackLibrary lib = xn::sample::pictureLibrary();
  xn::ui::UiModel m;
  m.version = "1.0.0";
  m.settings = &settings;
  m.settingDefs = &defs;
  m.library = &lib;
  m.packsDir = "Resources/plugins/AirlinePacks";
  m.explain = [](int, int) {
    return std::vector<std::string>{
        "BoardingWelcome: DAL/BoardingWelcome[Afternoon].ogg (time of day)"};
  };
  xn::sample::fillBoarding737(m);
  // Non-null so Settings renders the Test buttons as in X-Plane.
  m.onTestSound = [](int) {};
  xn::ui::UiState s;
  s.tab = tab;
  // Capture SettingPage::Sound (1) to show volume sliders and Test buttons.
  if (tab == xn::ui::TAB_SETTINGS) s.settingsPage = 1;

  const ImVec2 size(w * scale, h * scale);
  // Let ImGui multi-frame auto-sizing and table layouts settle.
  for (int f = 0; f < 12; ++f) {
    ImGui_ImplNullPlatform_NewFrame();
    io.DisplaySize = size;
    io.DeltaTime = 1.0f / 60.0f;
    xn::ui::setTheme(theme == 1 ? xn::ui::Theme::White : xn::ui::Theme::Dark,
                     false);
    xn::ui::applyStyle(scale);
    ImGui::NewFrame();
    ImGui::SetNextWindowPos(ImVec2(0, 0));
    ImGui::SetNextWindowSize(size);
    ImGui::Begin("Xnounce", nullptr, ImGuiWindowFlags_NoDecoration);
    xn::ui::drawPanel(m, s);
    ImGui::End();
    ImGui::Render();
    updateTextures(ImGui::GetDrawData());
  }
  Canvas c(static_cast<int>(size.x), static_cast<int>(size.y),
           ImGui::GetStyle().Colors[ImGuiCol_WindowBg]);
  rasterize(c, ImGui::GetDrawData());
  const std::string path = dir + "/window-" + lower(xn::ui::tabName(tab)) +
                           (theme == 1 ? "-white" : "-dark") + ".png";
  const bool ok = c.save(path);
  std::printf("%s %s\n", ok ? "wrote" : "could not write", path.c_str());
  ImGui_ImplNullPlatform_Shutdown();
  ImGui::DestroyContext();
  return ok;
}

}  // namespace

int main(int argc, char** argv) {
  const std::string dir = argc > 1 ? argv[1] : "docs/img";
  std::error_code ec;
  std::filesystem::create_directories(dir, ec);
  bool ok = true;
  for (int theme : {0, 1})
    for (int tab : xn::ui::kTabIds)
      ok = shoot(tab, theme, 760, 560, 2.0f, dir) && ok;
  return ok ? 0 : 1;
}
