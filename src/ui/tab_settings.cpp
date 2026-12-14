/// @file
/// Settings tab: sidebar-navigated pages built from `SettingDef` descriptors.
/// Checkboxes and combos commit on click; sliders and text inputs mutate
/// values live (so volumes audition while dragging) and commit on deactivation.
#include <imgui.h>

#include <algorithm>
#include <cfloat>
#include <cstdio>
#include <cstring>
#include <iterator>
#include <string>

#include "core/announcement.h"
#include "core/strings.h"
#include "ui/tabs.h"
#include "ui/theme.h"
#include "ui/widgets.h"

namespace xn::ui {

namespace {

// Normalized float settings displayed as percentages in the UI.
bool isLevel(const char* key) {
  for (const char* k :
       {"master_volume", "pa_volume", "music_volume", "interphone_volume",
        "chime_volume", "exterior_gain", "floor", "door_leak", "pa_wear"})
    if (std::strcmp(key, k) == 0) return true;
  return false;
}

void labelCell(const char* label, const char* help) {
  ImGui::TableNextRow();
  ImGui::TableSetColumnIndex(0);
  ImGui::AlignTextToFramePadding();
  ImGui::TextWrapped("%s", label);
  if (help && *help) HelpMarker(help);
  ImGui::TableSetColumnIndex(1);
  ImGui::SetNextItemWidth(-FLT_MIN);
}

// Draws one setting row and returns true when the edit should be committed.
bool settingRow(const SettingDef& d, UiModel& m) {
  bool commit = false;
  ImGui::PushID(d.key);
  labelCell(d.label, d.help);
  const bool test = d.test >= 0 && d.type == SettingType::Float;
  const ImGuiStyle& style = ImGui::GetStyle();
  const float testW =
      ImGui::CalcTextSize("Test").x + style.FramePadding.x * 2.0f;
  if (test) ImGui::SetNextItemWidth(-(testW + style.ItemSpacing.x));
  switch (d.type) {
    case SettingType::Bool:
      commit = ImGui::Checkbox("##v", d.b);
      break;
    case SettingType::Int:
      if (!d.choiceLabels.empty()) {
        const int n = static_cast<int>(d.choiceLabels.size());
        const int v = std::clamp(*d.i, 0, n - 1);
        if (ImGui::BeginCombo("##v", d.choiceLabels[static_cast<size_t>(v)])) {
          for (int k = 0; k < n; ++k)
            if (ImGui::Selectable(d.choiceLabels[static_cast<size_t>(k)],
                                  k == v)) {
              *d.i = k;
              commit = true;
            }
          ImGui::EndCombo();
        }
      } else {
        ImGui::SliderInt("##v", d.i, static_cast<int>(d.min),
                         static_cast<int>(d.max));
        commit = ImGui::IsItemDeactivatedAfterEdit();
      }
      break;
    case SettingType::Float:
      if (isLevel(d.key)) {
        float pct = *d.f * 100.0f;
        if (ImGui::SliderFloat("##v", &pct, d.min * 100.0f, d.max * 100.0f,
                               "%.0f%%"))
          *d.f = pct / 100.0f;
      } else {
        ImGui::SliderFloat("##v", d.f, d.min, d.max, "%.2f");
      }
      commit = ImGui::IsItemDeactivatedAfterEdit();
      if (test) {
        ImGui::SameLine();
        ImGui::BeginDisabled(!m.active || !m.onTestSound);
        if (ImGui::Button("Test", ImVec2(testW, 0)) && m.onTestSound)
          m.onTestSound(d.test);
        ImGui::EndDisabled();
        Tooltip(m.active ? "Plays a few seconds of it as you would hear it "
                           "now, at this volume."
                         : "Load a supported aircraft to test the sound.");
      }
      break;
    case SettingType::String: {
      char buf[512];
      std::snprintf(buf, sizeof(buf), "%s", d.s->c_str());
      if (ImGui::InputText("##v", buf, sizeof(buf))) *d.s = buf;
      commit = ImGui::IsItemDeactivatedAfterEdit();
      break;
    }
  }
  ImGui::PopID();
  return commit;
}

bool beginRows(const char* id) {
  if (!ImGui::BeginTable(
          id, 2, ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_RowBg))
    return false;
  ImGui::TableSetupColumn("k", ImGuiTableColumnFlags_WidthStretch, 1.0f);
  ImGui::TableSetupColumn("v", ImGuiTableColumnFlags_WidthStretch, 1.1f);
  return true;
}

void thisFlight(UiModel& m) {
  Heading("This flight");
  if (!beginRows("##flight")) return;
  labelCell("This flight is overwater",
            "Allows [Overwater] announcements on this flight. Each new flight "
            "starts from the livery's airlinepack.cfg, "
            "or from 'Overwater by default' above. Also in the plugin menu and "
            "xnounce/overwater_toggle.");
  bool on = m.overwater;
  ImGui::BeginDisabled(!m.active || !m.onToggleOverwater);
  if (ImGui::Checkbox("##overwater", &on) && m.onToggleOverwater)
    m.onToggleOverwater();
  ImGui::EndDisabled();
  ImGui::EndTable();
}

void announcementList(UiModel& m, Settings& s) {
  Heading("Announcements to play",
          "Untick one to never play it; the sequence "
          "still continues. Hover a name for its "
          "Fenix file name.");
  if (!ImGui::BeginTable("##events", 2, ImGuiTableFlags_SizingStretchSame))
    return;
  for (int k = 0; k < kAnnTypeCount; ++k) {
    ImGui::TableNextColumn();
    const AnnType t = static_cast<AnnType>(k);
    const std::string fenix = annTypeName(t);
    bool on = s.eventEnabled(fenix);
    if (ImGui::Checkbox(annTypeLabel(t), &on)) {
      for (auto it = s.disabledEvents.begin(); it != s.disabledEvents.end();)
        it = iequals(*it, fenix) ? s.disabledEvents.erase(it) : std::next(it);
      if (!on) s.disabledEvents.insert(fenix);
      settingsChanged(m);
    }
    Tooltip(fenix.c_str());
  }
  ImGui::EndTable();
}

const char* pageName(const UiModel& m, SettingPage page) {
  if (page == SettingPage::Aircraft && !m.aircraftName.empty())
    return m.aircraftName.c_str();
  return settingPageName(page);
}

// Show shared settings, settings for the active aircraft, or all aircraft
// settings while dormant.
bool shown(const UiModel& m, const SettingDef& d, SettingPage page) {
  if (d.hidden || d.page != page) return false;
  return !*d.group || m.aircraftGroup.empty() || m.aircraftGroup == d.group;
}

void sidebar(const UiModel& m, UiState& st) {
  const Palette& p = pal();
  const float em = ImGui::GetFontSize();
  ImGui::PushStyleColor(ImGuiCol_Header, p.chrome);
  ImGui::PushStyleColor(ImGuiCol_HeaderHovered, p.fieldHover);
  ImGui::PushStyleColor(ImGuiCol_HeaderActive, p.chrome);
  for (int k = 0; k < kSettingPageCount; ++k) {
    const bool sel = st.settingsPage == k;
    ImGui::PushID(k);
    if (ImGui::Selectable("##pg", sel, 0, ImVec2(0, em * 1.7f)))
      st.settingsPage = k;
    const ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
    if (sel)
      ImGui::GetWindowDrawList()->AddRectFilled(a, ImVec2(a.x + 3.0f, b.y),
                                                p.brand);
    const char* name = pageName(m, static_cast<SettingPage>(k));
    const ImVec2 ts = ImGui::CalcTextSize(name);
    ImGui::GetWindowDrawList()->AddText(
        ImVec2(a.x + em * 0.7f, a.y + (b.y - a.y - ts.y) * 0.5f),
        sel && p.dark ? IM_COL32_WHITE : (sel ? p.text : p.hdr), name);
    ImGui::PopID();
  }
  ImGui::PopStyleColor(3);
}

void resetFooter(UiModel& m) {
  const float em = ImGui::GetFontSize();
  if (ImGui::Button("Reset to defaults", ImVec2(em * 10, 0)))
    ImGui::OpenPopup("Reset settings?");
  ImGui::SameLine();
  ImGui::AlignTextToFramePadding();
  ImGui::TextDisabled("Changes apply at once.");
  if (ImGui::BeginPopupModal("Reset settings?", nullptr,
                             ImGuiWindowFlags_AlwaysAutoResize)) {
    ImGui::TextUnformatted("Reset every setting to its default?");
    ImGui::TextDisabled("The window position, theme and text size are kept.");
    ImGui::Spacing();
    if (ImGui::Button("Reset", ImVec2(em * 7, 0))) {
      if (m.onResetSettings) m.onResetSettings();
      settingsChanged(m);
      ImGui::CloseCurrentPopup();
    }
    ImGui::SameLine();
    if (ImGui::Button("Cancel", ImVec2(em * 7, 0))) ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
  }
}

}  // namespace

void drawSettings(UiModel& m, UiState& st) {
  if (!m.settings || !m.settingDefs) {
    ImGui::TextDisabled("Settings unavailable.");
    return;
  }
  Settings& s = *m.settings;
  const float em = ImGui::GetFontSize();
  st.settingsPage = std::clamp(st.settingsPage, 0, kSettingPageCount - 1);
  const float footer =
      ImGui::GetFrameHeightWithSpacing() + ImGui::GetStyle().ItemSpacing.y;

  ImGui::PushStyleColor(ImGuiCol_ChildBg, pal().panel);
  ImGui::BeginChild("##side", ImVec2(em * 10.0f, -footer),
                    ImGuiChildFlags_AlwaysUseWindowPadding);
  // Pop ChildBg immediately: BeginChild has consumed it and nested items must
  // not inherit the sidebar background.
  ImGui::PopStyleColor();
  sidebar(m, st);
  ImGui::EndChild();
  ImGui::SameLine(0, em);

  ImGui::BeginChild("##page", ImVec2(0, -footer));
  const SettingPage page = static_cast<SettingPage>(st.settingsPage);
  Heading(pageName(m, page));
  // While dormant, split the Aircraft page into one titled table per module.
  const bool grouped = page == SettingPage::Aircraft && m.aircraftGroup.empty();
  const char* group = "";
  bool open = false;
  for (const SettingDef& d : *m.settingDefs) {
    if (!shown(m, d, page)) continue;
    if (!open || (grouped && std::strcmp(group, d.group) != 0)) {
      if (open) ImGui::EndTable();
      group = d.group;
      if (grouped && *d.groupName) Heading(d.groupName);
      char id[48];
      std::snprintf(id, sizeof(id), "##rows%s", grouped ? d.group : "");
      open = beginRows(id);
      if (!open) break;
    }
    if (settingRow(d, m)) settingsChanged(m);
  }
  if (open) ImGui::EndTable();
  if (page == SettingPage::Announcements) {
    thisFlight(m);
    announcementList(m, s);
  }
  if (page == SettingPage::Advanced) {
    ImGui::Spacing();
    ImGui::TextDisabled("Flight trace: %s", m.recorderPath.empty()
                                                ? "not recording"
                                                : m.recorderPath.c_str());
  }
  ImGui::EndChild();
  resetFooter(m);
}

}  // namespace xn::ui
